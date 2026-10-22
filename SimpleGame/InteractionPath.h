#pragma once
#include "WorldSociety.h"
#include <functional>
#include <queue>
#include <vector>

// Incremental CPU path search. Grid edges are checked against the world's collision query.
class InteractionPath
{
public:
    using Position = WorldSociety::Position;
    using Clear = std::function<bool(Position, Position, double)>;
    enum class State
    {
        Idle,
        Searching,
        Ready,
        Failed
    };
    void Reset();
    void Begin(Position start, Position target, const Clear& clear);
    void Advance(const Clear& clear);
    State Status() const;
    const std::vector<Position>& Points() const;
    Position Target() const;

private:
    struct Node
    {
        double cost = 1e30;
        int parent = -1;
        bool closed = false;
    };

    struct Entry
    {
        double score;
        int index;

        bool operator<(const Entry& other) const
        {
            return score > other.score;
        }
    };

    Position Cell(int index) const;
    double Estimate(Position position) const;
    static constexpr double Step = 20, Approach = 54;
    int columns = 0, rows = 0;
    Position origin, goal;
    State state = State::Idle;
    std::vector<Node> nodes;
    std::priority_queue<Entry> frontier;
    std::vector<Position> path;
};
