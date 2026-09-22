#include "stdafx.h"
#include "EnemyActor.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "ActorDrawing.h"
#include <algorithm>

EnemyActor::EnemyActor(Point position, int enemyKind)
    : Actor("Enemy", UpdatePhase::Enemy)
    , kind(enemyKind)
    , health(enemyKind == 2 ? 44.0f : (enemyKind == 1 ? 30.0f : 24.0f))
    , maxHealth(health)
{
    SetLocalPosition(position);
}

void EnemyActor::TakeDamage(float damage, ActorContext& context)
{
    if (!IsActive() || health <= 0)
    {
        return;
    }
    health -= damage;
    hitFlash = .15f;
    if (health <= 0)
    {
        context.world.Emit({GameEventType::EnemyKilled, WorldPosition()});
        Destroy();
    }
}

void EnemyActor::OnUpdate(float dt, ActorContext& context)
{
    auto player = context.world.Player();
    if (!player)
    {
        return;
    }
    Point p = WorldPosition();
    const Point playerPosition = player->WorldPosition();
    const double playerDistance = ActorDrawing::Distance(p, playerPosition);
    if (playerDistance > 460)
    {
        Destroy();
        return;
    }
    hitFlash = (std::max)(0.0f, hitFlash - dt);
    const Point target = context.world.Navigation().NextTarget(p, context.world);
    const double distance = ActorDrawing::Distance(p, target);
    if (distance > .1 && playerDistance > 16)
    {
        const double speed = kind == 0 ? 64 : (kind == 1 ? 52 : 39);
        const double step = (std::min)((std::min)(distance, playerDistance - 16), speed * dt);
        context.world.MoveActor(p.x, p.y, (target.x - p.x) / distance * step,
                                (target.y - p.y) / distance * step);
        SetWorldPosition(p);
    }
    if (ActorDrawing::Distance(p, playerPosition) < 19 &&
        context.world.CanTravel(p.x, p.y, playerPosition.x, playerPosition.y, 2) &&
        player->Stats().TakeDamage(kind == 2 ? 14.0f : 8.0f))
    {
        context.world.Emit({GameEventType::PlayerHit, playerPosition});
        context.halt = player->Stats().IsDown();
    }
}

void EnemyActor::OnDraw(RenderContext& context) const
{
    auto& r = context.renderer;
    const Point position = WorldPosition();

    r.DrawModel(
        "enemy_" + std::to_string(kind) + (hitFlash > 0 ? "_hit" : "_normal"), position,
        [&]()
        {
            const Color body =
                hitFlash > 0 ? Color(1, 1, 1)
                             : (kind == 0 ? Color(.75f, .23f, .25f)
                                          : (kind == 1 ? Color(.63f, .30f, .67f) : Color(.60f, .39f, .18f)));
            const Color eye = Color(1, .12f, .08f).Glow(1.5f);
            r.Box(position.x - 8, position.y - 8, position.z + 7, 16, 16, kind == 2 ? 22 : 12, body);

            if (kind == 0)
            {
                r.Box(position.x - 17, position.y - 3, position.z + 13, 34, 6, 3, body);
            }
            else if (kind == 1)
            {
                for (int side = -1; side <= 1; side += 2)
                {
                    r.Box(position.x + side * 11 - 2, position.y - 10, position.z + 1, 4, 20, 8, body);
                }
            }
            else
            {
                r.Box(position.x - 12, position.y - 12, position.z + 2, 24, 24, 6, body * .6f);
            }

            r.Box(position.x - 4, position.y + 8, position.z + 14, 8, 1, 3, eye);
        });
    r.Quad({position.x - 12, position.y, position.z + 38}, {position.x + 12, position.y, position.z + 38},
           {position.x + 12, position.y, position.z + 41}, {position.x - 12, position.y, position.z + 41},
           Color(.15f, .08f, .12f));
    const double fill = 24 * (std::max)(0.0f, health) / maxHealth;
    r.Quad({position.x - 12, position.y + .1, position.z + 38},
           {position.x - 12 + fill, position.y + .1, position.z + 38},
           {position.x - 12 + fill, position.y + .1, position.z + 41},
           {position.x - 12, position.y + .1, position.z + 41}, Color(.95f, .23f, .25f));
}
