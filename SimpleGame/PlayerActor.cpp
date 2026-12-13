#include "stdafx.h"
#include "PlayerActor.h"
#include "PrototypeWorld.h"
#include "CombatActors.h"
#include "ActorDrawing.h"
#include <algorithm>

PlayerActor::PlayerActor()
    : Actor("Player", UpdatePhase::Player)
{
    SetLocalPosition({32, 32, 0});
}

void PlayerActor::SetInput(float x, float y, bool sprint)
{
    horizontal = x;
    vertical = y;
    running = sprint;
    moved = false;
}

void PlayerActor::OnUpdate(float dt, ActorContext& context)
{
    stats.Update(dt);
    if (stats.IsDown())
    {
        context.halt = true;
        return;
    }
    double dx = horizontal + vertical, dy = -horizontal + vertical;
    const double length = std::sqrt(dx * dx + dy * dy);
    if (length > 0)
    {
        const Point start = WorldPosition();
        Point position = start;
        const double travel = (running ? 205 : WalkSpeed) * dt * (std::min)(1.0, length);
        context.world.MoveActor(position.x, position.y, dx / length * travel, dy / length * travel, 8);
        moved = position.x != start.x || position.y != start.y;
        SetWorldPosition(position);
    }
    if (!context.world.Indoors())
    {
        const auto position = WorldPosition();
        context.world.Society().Player().position = {position.x, position.y};
    }
}

AutoWeaponActor::AutoWeaponActor(ActorId ownerId)
    : Actor("AutoWeapon", UpdatePhase::Weapon)
    , owner(ownerId)
{
}

void AutoWeaponActor::OnUpdate(float dt, ActorContext& context)
{
    if (context.world.Indoors() && !context.world.MayorFightActive())
    {
        return;
    }
    auto player = context.scene.Find<PlayerActor>(owner);
    if (!player || player->Stats().IsDown())
    {
        return;
    }
    const auto& stats = player->Stats();
    cooldown = (std::max)(0.0f, (std::min)(cooldown, stats.Cooldown()) - dt);
    if (cooldown > 0)
    {
        return;
    }
    if (context.world.Indoors())
    {
        if (context.world.FireAtMayor(stats.Range(), stats.Damage()))
        {
            cooldown = stats.Cooldown();
        }
        return;
    }
    if (context.world.Society().Fire(stats.Range(), stats.Damage(),
                                     [&](WorldSociety::Position a, WorldSociety::Position b)
                                     {
                                         return context.world.CanTravel(a.x, a.y, b.x, b.y, 2);
                                     }))
    {
        cooldown = stats.Cooldown();
        context.world.Society().Player().cooldown = cooldown;
        return;
    }
    if (context.world.Society().LockedTarget())
    {
        // A valid manual target waits for range/line of sight; never fire at a different enemy.
        return;
    }
    const Point origin = WorldPosition();
    const EnemyActor* target = nullptr;
    double nearest = stats.Range();
    for (const auto* enemy : context.scene.Query<EnemyActor>())
    {
        const Point position = enemy->WorldPosition();
        if (context.world.Society().TownAt({position.x, position.y}) >= 0)
        {
            continue; // Legacy enemies have no explicit town lock-on or retaliation record.
        }
        const double distance = ActorDrawing::Distance(origin, position);
        if (distance <= nearest && context.world.CanTravel(origin.x, origin.y, position.x, position.y, 2))
        {
            nearest = distance;
            target = enemy;
        }
    }
    if (target)
    {
        const Point p = target->WorldPosition();
        const Point direction(nearest > .001 ? (p.x - origin.x) / nearest : 1,
                              nearest > .001 ? (p.y - origin.y) / nearest : 0, 0);
        context.scene.Spawn<ProjectileActor>(context.world.CombatRoot(),
                                             context.scene.ToLocal(context.world.CombatRoot(), origin),
                                             direction, stats.Range(), stats.Damage());
        cooldown = stats.Cooldown();
    }
}

CompanionDroneActor::CompanionDroneActor(ActorId ownerId)
    : Actor("CompanionDrone")
    , owner(ownerId)
{
    SetLocalPosition({-22, -22, 0});
}

void CompanionDroneActor::ResetFollow()
{
    initialized = false;
    SetLocalPosition({-24, -18, 0});
}

void CompanionDroneActor::OnUpdate(float dt, ActorContext& context)
{
    auto player = context.scene.Find<PlayerActor>(owner);
    if (!player)
    {
        Destroy();
        return;
    }
    time += dt;
    if (!initialized)
    {
        followedPosition = trailEnd = WorldPosition();
        initialized = true;
    }
    const Point p = player->WorldPosition();
    const double follow = 1 - std::exp(-7 * dt);
    followedPosition.x += (p.x - 24 - followedPosition.x) * follow;
    followedPosition.y += (p.y - 18 - followedPosition.y) * follow;
    followedPosition.z = p.z;
    const double lag = 1 - std::exp(-10 * dt);
    trailEnd.x += (followedPosition.x - trailEnd.x) * lag;
    trailEnd.y += (followedPosition.y - trailEnd.y) * lag;
    SetWorldPosition(followedPosition);
}

RangeIndicatorActor::RangeIndicatorActor(ActorId ownerId)
    : Actor("RangeIndicators")
    , owner(ownerId)
{
}

void RangeIndicatorActor::OnDraw(RenderContext& context) const
{
    const auto player = context.world.Scene().Find<PlayerActor>(owner);
    if (!player)
    {
        return;
    }
    const auto& stats = player->Stats();
    const Point p = WorldPosition();
    if (showRange && (!context.world.Indoors() || context.world.MayorFightActive()))
    {
        ActorDrawing::Ring(context.renderer, p, stats.Range(), Color(.17f, .48f, .58f));
        if (!context.world.Indoors())
        {
            ActorDrawing::Ring(context.renderer, p, stats.PickupRange(), Color(.36f, .65f, .35f));
        }
    }
    if (stats.invulnerability > 0 || stats.IsDown())
    {
        ActorDrawing::Ring(context.renderer, p, 17, Color(.95f, .18f, .16f).Glow(1));
    }
}

void PlayerActor::OnDraw(RenderContext& context) const
{
    auto& r = context.renderer;
    const Point p = WorldPosition();
    const char* clip = moved && !stats.IsDown() ? (running ? "Run" : "Walk") : "Idle";
    if (r.DrawCharacter(context.world.Society().Player().id, static_cast<int>(WorldSociety::Job::Player), p,
                        context.world.VisualTime(), context.world.Society().Player().incarnation, clip))
    {
        return;
    }
    r.DrawModel("player", p,
                [&]()
                {
                    const double x = p.x, y = p.y, z = p.z;
                    ActorDrawing::Floor(r, x - 10, y - 10, 20, 20, z + .2, Color(.03f, .045f, .065f));
                    r.Box(x - 6, y - 5, z + 1, 5, 10, 8, Color(.20f, .24f, .31f));
                    r.Box(x + 1, y - 5, z + 1, 5, 10, 8, Color(.20f, .24f, .31f));
                    r.Box(x - 7, y - 6, z + 8, 14, 12, 17, Color(.59f, .66f, .75f));
                    r.Box(x - 5, y - 5, z + 25, 10, 10, 9, Color(.89f, .72f, .59f));
                    r.Box(x - 5, y + 5.1, z + 29, 10, 1, 3, Color(.10f, .88f, .95f).Glow(1.2f));
                    r.Box(x - 4, y - 9, z + 11, 8, 3, 12, Color(.15f, .22f, .31f));
                });
}

void CompanionDroneActor::OnDraw(RenderContext& context) const
{
    auto& r = context.renderer;
    const Point p = WorldPosition();
    const double wake = context.world.DroneWake();
    const double hover = p.z + 1 + wake * (35 + std::sin(time * 3) * 3);
    const Color cyan(.10f, .88f, .95f);
    const double dx = trailEnd.x - p.x, dy = trailEnd.y - p.y;
    const double length = std::hypot(dx, dy);
    if (initialized && length > 2 && length < 42)
    {
        const double nx = -dy / length, ny = dx / length;
        for (int side : {-1, 1})
        {
            const double x = p.x + side * 8, z = hover + 3;
            r.Quad({x - nx * 1.6, p.y - ny * 1.6, z}, {x + nx * 1.6, p.y + ny * 1.6, z},
                   {x + dx + nx * .25, p.y + dy + ny * .25, z - 2},
                   {x + dx - nx * .25, p.y + dy - ny * .25, z - 2}, (cyan * .65f).Glow(1.3f));
        }
    }
    r.DrawModel("companion_shadow", p,
                [&]()
                {
                    ActorDrawing::Floor(r, p.x - 7, p.y - 7, 14, 14, p.z + .3, Color(.025f, .05f, .075f));
                });
    r.DrawModel("companion_drone", {p.x, p.y, hover},
                [&]()
                {
                    r.Box(p.x - 7, p.y - 5, hover, 14, 10, 6, Color(.72f, .80f, .88f));
                    r.Box(p.x - 3, p.y + 5, hover + 1, 6, 1, 3, cyan.Glow(2));
                    for (int side = -1; side <= 1; side += 2)
                    {
                        r.Box(p.x + side * 11 - 3, p.y - 4, hover + 2, 6, 8, 2, cyan * .7f);
                    }
                });
}
