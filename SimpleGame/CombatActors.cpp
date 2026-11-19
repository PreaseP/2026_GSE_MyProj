#include "stdafx.h"
#include "CombatActors.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "ActorDrawing.h"
#include <algorithm>
#include <cmath>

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

PickupActor::PickupActor(Point position, DropType itemType)
    : Actor("Pickup", UpdatePhase::Pickup)
    , type(itemType)
{
    SetLocalPosition(position);
}

void PickupActor::OnUpdate(float dt, ActorContext& context)
{
    auto player = context.world.Player();
    if (!player)
    {
        return;
    }
    age += dt;
    Point p = WorldPosition();
    const Point target = player->WorldPosition();
    const double distance = ActorDrawing::Distance(p, target);
    if (age >= 90 || distance > 700)
    {
        Destroy();
        return;
    }
    attracted = attracted || distance <= player->Stats().PickupRange();
    if (!attracted)
    {
        return;
    }
    if (distance > 10)
    {
        const double step = (std::min)(distance, (player->Stats().magnetTimer > 0 ? 420.0 : 240.0) * dt);
        p.x += (target.x - p.x) / distance * step;
        p.y += (target.y - p.y) / distance * step;
        SetWorldPosition(p);
    }
    else
    {
        const bool leveled = player->Stats().Collect(type);
        context.world.Emit({GameEventType::ItemCollected, p, type});
        if (leveled)
        {
            context.world.Emit({GameEventType::PlayerLeveledUp, p});
        }
        Destroy();
    }
}

void PickupActor::OnDraw(RenderContext& context) const
{
    auto& r = context.renderer;
    const Point position = WorldPosition();

    const double z = position.z + 8 + std::sin(age * 3 + position.x) * 2;
    r.DrawModel("pickup_" + std::to_string(static_cast<int>(type)), {position.x, position.y, z},
                [&]()
                {
                    const Color color =
                        type == DropType::Soul
                            ? Color(.55f, .30f, 1)
                            : (type == DropType::Upgrade ? Color(1, .68f, .17f)
                                                         : (type == DropType::Heal ? Color(.25f, .95f, .45f)
                                                                                   : Color(.25f, .70f, 1)));
                    // Distinct silhouettes as well as colors for each pickup category.
                    if (type == DropType::Heal)
                    {
                        r.Box(position.x - 6, position.y - 2, z, 12, 4, 3, color.Glow(.5f));
                        r.Box(position.x - 2, position.y - 6, z, 4, 12, 3, color.Glow(.5f));
                    }
                    else if (type == DropType::Magnet)
                    {
                        r.Box(position.x - 6, position.y - 5, z, 3, 10, 4, color.Glow(1));
                        r.Box(position.x + 3, position.y - 5, z, 3, 10, 4, color.Glow(1));
                        r.Box(position.x - 6, position.y + 3, z, 12, 3, 4, color.Glow(1));
                    }
                    else
                    {
                        r.Box(position.x - 4, position.y - 4, z, 8, 8, type == DropType::Soul ? 12 : 4,
                              color.Glow(.8f));
                    }
                });
}
