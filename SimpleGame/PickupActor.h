#pragma once
#include "Actor.h"
#include "GameEvents.h"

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
