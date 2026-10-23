#pragma once
#include <cstdint>

namespace NpcBehavior
{
    enum class Decision
    {
        Wander,
        Idle,
        Interact,
        Task,
        Separate
    };

    struct State
    {
        bool waiting = false;
        float remaining = -1;
        float settleTime = 0; // Bounded adjustment only when entering a stop after wandering.
        std::uint32_t cycle = 0;
        Decision active = Decision::Wander;
    };

    Decision Tick(State& state, std::uint64_t id, float dt, bool emergency, bool attention, bool urgent,
                  bool crowded = false);
    void Arrive(State& state, std::uint64_t id);
    const char* Name(Decision decision);
} // namespace NpcBehavior
