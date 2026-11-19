#pragma once
#include "Actor.h"
#include "GameEvents.h"

class EnemyActor : public Actor
{
public:
    EnemyActor(Point position, int kind);
    void TakeDamage(float damage, ActorContext& context);

protected:
    void OnUpdate(float dt, ActorContext& context) override;
    void OnDraw(RenderContext& context) const override;

private:
    int kind;
    float health, maxHealth, hitFlash = 0;
};

class ProjectileActor : public Actor
{
public:
    ProjectileActor(Point position, Point direction, float range, float damage);

protected:
    void OnUpdate(float dt, ActorContext& context) override;
    void OnDraw(RenderContext& context) const override;

private:
    Point direction;
    float remaining, damage;
};

class PickupActor : public Actor
{
public:
    PickupActor(Point position, DropType type);

protected:
    void OnUpdate(float dt, ActorContext& context) override;
    void OnDraw(RenderContext& context) const override;

private:
    DropType type;
    float age = 0;
    bool attracted = false;
};
