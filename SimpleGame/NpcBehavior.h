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
        float settleTime = 0; // Remaining time of one weighted crowd decision.
        bool crowdMoving = false;
        float crowdX = 0, crowdY = 0, crowdCooldown = 0;
        std::uint32_t cycle = 0;
        Decision active = Decision::Wander;
    };

    Decision Tick(State& state, std::uint64_t id, float dt, bool emergency, bool attention, bool urgent);
    void BeginCrowd(State& state, bool move, float seconds, float x = 0, float y = 0);
    void StopCrowd(State& state);
    bool MoveForCrowdRoll(std::uint32_t roll);
    void Arrive(State& state, std::uint64_t id);
    const char* Name(Decision decision);
} // namespace NpcBehavior
