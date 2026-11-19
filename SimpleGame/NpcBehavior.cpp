#include "stdafx.h"
#include "NpcBehavior.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>
#include <vector>

namespace BehaviorTree
{
    enum class Status
    {
        Success,
        Failure,
        Running
    };
    template <class Context> using Node = std::function<Status(Context&)>;

    // Reactive composites reevaluate higher-priority conditions every tick, allowing interruption.
    template <class Context> Node<Context> Selector(std::vector<Node<Context>> children)
    {
        return [children = std::move(children)](Context& context)
        {
            for (const auto& child : children)
            {
                const auto result = child(context);
                if (result != Status::Failure)
                {
                    return result;
                }
            }
            return Status::Failure;
        };
    }

    template <class Context> Node<Context> Sequence(std::vector<Node<Context>> children)
    {
        return [children = std::move(children)](Context& context)
        {
            for (const auto& child : children)
            {
                const auto result = child(context);
                if (result != Status::Success)
                {
                    return result;
                }
            }
            return Status::Success;
        };
    }
} // namespace BehaviorTree

namespace
{
    struct Context
    {
        NpcBehavior::State& state;
        std::uint64_t id;
        float dt;
        bool emergency, attention, urgent;
    };

    using Status = BehaviorTree::Status;

    Status Settle(Context& c)
    {
        c.state.active = c.state.crowdMoving ? NpcBehavior::Decision::Separate : NpcBehavior::Decision::Idle;
        c.state.settleTime = (std::max)(0.0f, c.state.settleTime - c.dt);
        if (c.state.settleTime == 0)
        {
            c.state.crowdCooldown = 3;
            if (!c.state.crowdMoving)
            {
                c.state.waiting = false;
                c.state.remaining = static_cast<float>(4 + c.id % 4);
            }
        }
        return Status::Running;
    }

    Status WanderAndStop(Context& c)
    {
        if (c.state.remaining < 0)
        {
            c.state.waiting = c.id % 3 == 0;
            c.state.remaining = static_cast<float>(2 + c.id % 4);
        }
        c.state.remaining -= c.dt;
        if (c.state.remaining <= 0)
        {
            c.state.waiting = !c.state.waiting;
            ++c.state.cycle;
            c.state.remaining =
                static_cast<float>(c.state.waiting ? 3 + c.id % 3 : 4 + (c.id + c.state.cycle) % 4);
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
             BehaviorTree::Sequence<Context>({[](Context& c)
                                              {
                                                  return c.state.settleTime > 0 ? Status::Success
                                                                                : Status::Failure;
                                              },
                                              Settle}),
             WanderAndStop});
        return tree;
    }
} // namespace

NpcBehavior::Decision NpcBehavior::Tick(State& state, std::uint64_t id, float dt, bool emergency,
                                        bool attention, bool urgent)
{
    dt = std::isfinite(dt) ? (std::max)(0.0f, (std::min)(.5f, dt)) : 0;
    state.crowdCooldown = (std::max)(0.0f, state.crowdCooldown - dt);
    if ((emergency || attention || urgent) && state.settleTime > 0)
    {
        StopCrowd(state);
    }
    Context context{state, id, dt, emergency, attention, urgent};
    Tree()(context);
    return state.active;
}

void NpcBehavior::Arrive(State& state, std::uint64_t id)
{
    state.waiting = true;
    state.remaining = static_cast<float>(3 + id % 3);
    state.settleTime = 0;
    ++state.cycle;
    state.active = Decision::Idle;
}

void NpcBehavior::BeginCrowd(State& state, bool move, float seconds, float x, float y)
{
    const float length = std::hypot(x, y);
    state.crowdMoving = move && std::isfinite(length) && length > .001f;
    state.crowdX = state.crowdMoving ? x / length : 0;
    state.crowdY = state.crowdMoving ? y / length : 0;
    state.settleTime =
        state.crowdMoving && std::isfinite(seconds) ? (std::max)(2.0f, (std::min)(5.0f, seconds)) : 3.0f;
    state.waiting = true;
    state.remaining = 3;
    state.active = state.crowdMoving ? Decision::Separate : Decision::Idle;
    ++state.cycle;
}

void NpcBehavior::StopCrowd(State& state)
{
    state.settleTime = 0;
    state.crowdMoving = false;
    state.crowdX = state.crowdY = 0;
    state.crowdCooldown = 3;
    state.active = Decision::Idle;
}

bool NpcBehavior::MoveForCrowdRoll(std::uint32_t roll)
{
    return roll % 100 >= 20;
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
