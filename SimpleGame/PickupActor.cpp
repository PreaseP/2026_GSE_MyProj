#include "stdafx.h"
#include "PickupActor.h"
#include "PrototypeWorld.h"
#include "PlayerActor.h"
#include "ActorDrawing.h"
#include <algorithm>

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
