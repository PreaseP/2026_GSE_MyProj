#pragma once
#include "Actor.h"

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
