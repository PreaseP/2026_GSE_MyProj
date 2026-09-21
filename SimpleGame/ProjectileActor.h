#pragma once
#include "Actor.h"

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
