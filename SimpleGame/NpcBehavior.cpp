#include "stdafx.h"
#include "NpcBehavior.h"
#include "BehaviorTree.h"
#include <algorithm>
#include <cmath>

namespace
{
    struct Context
    {
        NpcBehavior::State& state;
        std::uint64_t id;
        float dt;
        bool emergency, attention, urgent, crowded;
    };

    using Status = BehaviorTree::Status;

    Status Settle(Context& c)
    {
        if (c.crowded && c.state.settleTime > 0)
        {
            c.state.settleTime = (std::max)(0.0f, c.state.settleTime - c.dt);
            c.state.active = NpcBehavior::Decision::Separate;
        }
        else
        {
            c.state.settleTime = 0;
            c.state.active = NpcBehavior::Decision::Idle;
        }
        return Status::Running;
    }

    Status WanderAndStop(Context& c)
    {
        if (c.state.remaining < 0)
        {
            c.state.waiting = c.id % 3 == 0;
            c.state.remaining = static_cast<float>(2 + c.id % 4);
            c.state.settleTime = c.state.waiting ? 2.0f : 0;
        }
        if (c.state.waiting && c.state.settleTime > 0)
        {
            return Settle(c);
        }
        c.state.remaining -= c.dt;
        if (c.state.remaining <= 0)
        {
            c.state.waiting = !c.state.waiting;
            ++c.state.cycle;
            c.state.remaining =
                static_cast<float>(c.state.waiting ? 3 + c.id % 3 : 4 + (c.id + c.state.cycle) % 4);
            c.state.settleTime = c.state.waiting ? 2.0f : 0;
            if (c.state.waiting)
            {
                return Settle(c);
            }
        }
        c.state.active = c.state.waiting ? NpcBehavior::Decision::Idle : NpcBehavior::Decision::Wander;
        return Status::Running;
    }

    const BehaviorTree::Node<Context>& Tree()
    {
        static const auto tree = BehaviorTree::Selector<Context>(
            {BehaviorTree::Sequence<Context>({[](Context& c)
                                              {
                                                  return c.emergency ? Status::Success : Status::Failure;
                                              },
                                              [](Context& c)
                                              {
                                                  c.state.active = NpcBehavior::Decision::Task;
                                                  return Status::Running;
                                              }}),
             BehaviorTree::Sequence<Context>({[](Context& c)
                                              {
                                                  return c.attention ? Status::Success : Status::Failure;
                                              },
                                              [](Context& c)
                                              {
                                                  c.state.active = NpcBehavior::Decision::Interact;
                                                  return Status::Running;
                                              }}),
             BehaviorTree::Sequence<Context>({[](Context& c)
                                              {
                                                  return c.urgent ? Status::Success : Status::Failure;
                                              },
                                              [](Context& c)
                                              {
                                                  c.state.active = NpcBehavior::Decision::Task;
                                                  return Status::Running;
                                              }}),
             WanderAndStop});
        return tree;
    }
} // namespace

NpcBehavior::Decision NpcBehavior::Tick(State& state, std::uint64_t id, float dt, bool emergency,
                                        bool attention, bool urgent, bool crowded)
{
    Context context{state,     id,        std::isfinite(dt) ? (std::max)(0.0f, (std::min)(.5f, dt)) : 0,
                    emergency, attention, urgent,
                    crowded};
    Tree()(context);
    return state.active;
}

void NpcBehavior::Arrive(State& state, std::uint64_t id)
{
    state.waiting = true;
    state.remaining = static_cast<float>(3 + id % 3);
    state.settleTime = 2;
    ++state.cycle;
    state.active = Decision::Idle;
}

const char* NpcBehavior::Name(Decision decision)
{
    switch (decision)
    {
        case Decision::Idle:
            return "idle";
        case Decision::Interact:
            return "interact";
        case Decision::Task:
            return "task";
        case Decision::Separate:
            return "separate";
        default:
            return "wander";
    }
}
