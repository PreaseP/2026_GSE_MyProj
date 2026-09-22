#include "stdafx.h"
#include "ProjectileActor.h"
#include "EnemyActor.h"
#include "PrototypeWorld.h"
#include "ActorDrawing.h"
#include <algorithm>

ProjectileActor::ProjectileActor(Point position, Point velocityDirection, float range, float power)
    : Actor("Projectile", UpdatePhase::Projectile)
    , direction(velocityDirection)
    , remaining(range)
    , damage(power)
{
    SetLocalPosition(position);
}

void ProjectileActor::OnUpdate(float dt, ActorContext& context)
{
    Point p = WorldPosition();
    double travel = (std::min)(static_cast<double>(remaining), 440.0 * dt);
    const auto enemies = context.scene.Query<EnemyActor>();
    while (travel > 0 && remaining > 0)
    {
        const double step = (std::min)(4.0, travel);
        p.x += direction.x * step;
        p.y += direction.y * step;
        remaining -= static_cast<float>(step);
        travel -= step;
        if (!context.world.IsWalkable(p.x, p.y, 2))
        {
            remaining = 0;
            break;
        }
        for (auto enemy : enemies)
        {
            if (enemy->IsActive() && ActorDrawing::Distance(p, enemy->WorldPosition()) < 12)
            {
                enemy->TakeDamage(damage, context);
                remaining = 0;
                break;
            }
        }
    }
    SetWorldPosition(p);
    if (remaining <= 0)
    {
        Destroy();
    }
}

void ProjectileActor::OnDraw(RenderContext& context) const
{
    const Point p = WorldPosition();
    auto& renderer = context.renderer;
    renderer.DrawModel("projectile", p,
                       [&]()
                       {
                           renderer.Box(p.x - 2, p.y - 2, p.z + 18, 4, 4, 4, Color(.25f, .9f, 1).Glow(2));
                       });
    const Point tail(p.x - direction.x * 7, p.y - direction.y * 7, p.z);
    renderer.DrawModel("projectile_tail", tail,
                       [&]()
                       {
                           renderer.Box(tail.x - 1, tail.y - 1, tail.z + 19, 2, 2, 2,
                                        Color(.25f, .6f, .85f).Glow(.7f));
                       });
}
