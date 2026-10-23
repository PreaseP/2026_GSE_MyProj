#pragma once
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
