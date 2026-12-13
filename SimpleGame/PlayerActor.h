#pragma once
#include "Actor.h"
#include "PlayerStats.h"

class PlayerActor : public Actor
{
public:
    PlayerActor();
    static constexpr double WalkSpeed = 125;
    void SetInput(float horizontal, float vertical, bool running);

    PlayerStats& Stats()
    {
        return stats;
    }

    const PlayerStats& Stats() const
    {
        return stats;
    }

protected:
    void OnUpdate(float dt, ActorContext& context) override;
    void OnDraw(RenderContext& context) const override;

private:
    PlayerStats stats;
    float horizontal = 0, vertical = 0;
    bool running = false, moved = false;
};

class AutoWeaponActor : public Actor
{
public:
    explicit AutoWeaponActor(ActorId owner);

protected:
    void OnUpdate(float dt, ActorContext& context) override;

private:
    ActorId owner;
    friend class SaveGame;
    float cooldown = 0;
};

class CompanionDroneActor : public Actor
{
public:
    explicit CompanionDroneActor(ActorId owner);
    void ResetFollow();

protected:
    void OnUpdate(float dt, ActorContext& context) override;
    void OnDraw(RenderContext& context) const override;

private:
    ActorId owner;
    Point followedPosition, trailEnd;
    bool initialized = false;
    float time = 0;
};

class RangeIndicatorActor : public Actor
{
public:
    explicit RangeIndicatorActor(ActorId owner);

    void ToggleRange()
    {
        showRange = !showRange;
    }

protected:
    void OnDraw(RenderContext& context) const override;

private:
    ActorId owner;
    bool showRange = true;
};
