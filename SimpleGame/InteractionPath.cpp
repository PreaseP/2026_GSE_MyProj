#include "stdafx.h"
#include "InteractionPath.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

void InteractionPath::Reset()
{
    state = State::Idle;
    nodes.clear();
    frontier = {};
    path.clear();
}

void InteractionPath::Begin(Position start, Position target, const Clear& clear)
{
    nodes.clear();
    frontier = {};
    goal = target;
    state = State::Searching;
    if (!std::isfinite(start.x) || !std::isfinite(start.y) || !std::isfinite(target.x) ||
        !std::isfinite(target.y) || WorldSociety::Distance(start, target) > 2400)
    {
        state = State::Failed;
        return;
    }
    origin = {std::floor((std::min)(start.x, target.x) / Step) * Step - 320,
              std::floor((std::min)(start.y, target.y) / Step) * Step - 320};
    columns = static_cast<int>(std::ceil(((std::max)(start.x, target.x) + 320 - origin.x) / Step)) + 1;
    rows = static_cast<int>(std::ceil(((std::max)(start.y, target.y) + 320 - origin.y) / Step)) + 1;
    nodes.resize(static_cast<size_t>(columns) * rows);
    const int sx = static_cast<int>(std::round((start.x - origin.x) / Step));
    const int sy = static_cast<int>(std::round((start.y - origin.y) / Step));
    for (int y = sy - 1; y <= sy + 1; ++y)
    {
        for (int x = sx - 1; x <= sx + 1; ++x)
        {
            const int index = y * columns + x;
            const Position p = Cell(index);
            if (clear(start, p, 8))
            {
                nodes[index].cost = WorldSociety::Distance(start, p);
                frontier.push({nodes[index].cost + Estimate(p), index});
            }
        }
    }
}

InteractionPath::Position InteractionPath::Cell(int index) const
{
    return {origin.x + index % columns * Step, origin.y + index / columns * Step};
}

double InteractionPath::Estimate(Position p) const
{
    return (std::max)(0.0, WorldSociety::Distance(p, goal) - Approach);
}

void InteractionPath::Advance(const Clear& clear)
{
    if (state != State::Searching)
    {
        return;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(1);
    unsigned expanded = 0;
    while (!frontier.empty() && expanded < 192 && std::chrono::steady_clock::now() < deadline)
    {
        const Entry entry = frontier.top();
        frontier.pop();
        auto& node = nodes[entry.index];
        if (node.closed)
        {
            continue;
        }
        node.closed = true;
        ++expanded;
        const Position p = Cell(entry.index);
        if (WorldSociety::Distance(p, goal) <= Approach && clear(p, goal, 2))
        {
            std::vector<Position> result;
            for (int index = entry.index; index >= 0; index = nodes[index].parent)
            {
                result.push_back(Cell(index));
            }
            std::reverse(result.begin(), result.end());
            path = std::move(result);
            state = State::Ready;
            return;
        }
        const int x = entry.index % columns, y = entry.index / columns;
        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                const int nx = x + dx, ny = y + dy;
                if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= columns || ny >= rows)
                {
                    continue;
                }
                const int next = ny * columns + nx;
                if (nodes[next].closed)
                {
                    continue;
                }
                const Position to = Cell(next);
                const double cost = node.cost + WorldSociety::Distance(p, to);
                if (cost < nodes[next].cost && clear(p, to, 8))
                {
                    nodes[next].cost = cost;
                    nodes[next].parent = entry.index;
                    frontier.push({cost + Estimate(to), next});
                }
            }
        }
    }
    if (frontier.empty())
    {
        state = State::Failed;
    }
}

InteractionPath::State InteractionPath::Status() const
{
    return state;
}

const std::vector<InteractionPath::Position>& InteractionPath::Points() const
{
    return path;
}

InteractionPath::Position InteractionPath::Target() const
{
    return goal;
}
