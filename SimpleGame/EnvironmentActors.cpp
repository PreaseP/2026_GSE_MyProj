#include "stdafx.h"
#include "EnvironmentActors.h"
#include "PrototypeWorld.h"
#include "ActorDrawing.h"
#include <algorithm>
#include <utility>

namespace
{
    const Color Cyan(.10f, .88f, .95f), Pink(.95f, .16f, .53f), Gold(.98f, .65f, .24f);

    void Floor(GeometryActor& actor, double x, double y, double w, double d, double z, Color color)
    {
        actor.AddQuad({x, y, z}, {x + w, y, z}, {x + w, y + d, z}, {x, y + d, z}, color);
    }
} // namespace

GeometryActor::GeometryActor(std::string name)
    : Actor(std::move(name))
{
}

void GeometryActor::AddBox(double x, double y, double z, double w, double d, double h, Color color)
{
    geometry.push_back({true, {x, y, z}, {w, d, h}, {}, {}, color});
    MarkChanged();
}

void GeometryActor::AddQuad(Point a, Point b, Point c, Point d, Color color)
{
    geometry.push_back({false, a, b, c, d, color});
    MarkChanged();
}

void GeometryActor::OnDraw(RenderContext& context) const
{
    const Point p = WorldPosition();
    const auto translate = [&](Point v)
    {
        return Point(v.x + p.x, v.y + p.y, v.z + p.z);
    };
    for (const auto& item : geometry)
    {
        if (item.box)
        {
            const Point a = translate(item.a);
            context.renderer.Box(a.x, a.y, a.z, item.b.x, item.b.y, item.b.z, item.color);
        }
        else
        {
            context.renderer.Quad(translate(item.a), translate(item.b), translate(item.c), translate(item.d),
                                  item.color);
        }
    }
}

bool BuildingActor::Overlaps(double x, double y, double radius) const
{
    if (!IsActive())
    {
        return false;
    }
    const Point p = WorldPosition();
    const double closestX = (std::max)(p.x - 4, (std::min)(x, p.x + width + 4));
    const double closestY = (std::max)(p.y - 4, (std::min)(y, p.y + depth + 4));
    return (x - closestX) * (x - closestX) + (y - closestY) * (y - closestY) < radius * radius;
}

CachedGroupActor::CachedGroupActor(Renderer::MeshKey cacheKey)
    : Actor("StaticGeometry")
    , key(cacheKey)
{
}

void CachedGroupActor::OnDraw(RenderContext& context) const
{
    auto revisionKey = key;
    std::get<3>(revisionKey) = Revision();
    context.renderer.DrawCachedMesh(revisionKey, WorldPosition(),
                                    [&]()
                                    {
                                        RenderChildren(context, RenderLayer::World);
                                    });
}

DecorationActor::DecorationActor(DecorationType decorationType, double phase)
    : Actor("Decoration")
    , type(decorationType)
    , offset(phase)
{
    if (type == DecorationType::DeliveryDrone)
    {
        SetLocalPosition({offset, 22, 32});
    }
    if (type == DecorationType::PlazaLight)
    {
        SetLocalPosition({135, 135, 47});
    }
}

void DecorationActor::OnUpdate(float dt, ActorContext&)
{
    time += dt;
    if (type == DecorationType::DeliveryDrone)
    {
        SetLocalPosition({std::fmod(time * 33 + offset, 384.0), 22, 32});
    }
    if (type == DecorationType::PlazaLight)
    {
        SetLocalPosition({135, 135, 47 + std::sin(time * 2) * 3});
    }
}

void DecorationActor::OnDraw(RenderContext& context) const
{
    const Point p = WorldPosition();
    auto& r = context.renderer;
    if (type == DecorationType::DeliveryDrone)
    {
        r.DrawModel("delivery_drone", p,
                    [&]()
                    {
                        r.Box(p.x, p.y, p.z, 13, 9, 5, Color(.40f, .46f, .58f));
                        r.Box(p.x + 4, p.y + 2, p.z + 6, 5, 5, 2, Gold.Glow(2));
                    });
    }
    else if (type == DecorationType::PlazaLight)
    {
        r.DrawModel("plaza_light", p,
                    [&]()
                    {
                        r.Box(p.x, p.y, p.z, 17, 17, 5, Cyan.Glow(4));
                    });
    }
    else if (context.world.ShowChunkBorders())
    {
        r.DrawModel("chunk_boundary", p,
                    [&]()
                    {
                        ActorDrawing::Floor(r, p.x, p.y, 384, 1, p.z + 1, Gold);
                        ActorDrawing::Floor(r, p.x, p.y, 1, 384, p.z + 1, Gold);
                    });
    }
}

void AddStreetLightGeometry(GeometryActor& actor)
{
    actor.AddBox(0, 0, 0, 3, 3, 44, Color(.24f, .30f, .39f));
    actor.AddBox(-4, -4, 44, 11, 11, 3, Cyan.Glow(3));
}

void AddTerrainGeometry(GeometryActor& actor, bool plaza)
{
    Floor(actor, 0, 0, 384, 384, -2, Color(.065f, .085f, .13f));
    Floor(actor, 66, 66, 310, 310, -1, Color(.115f, .145f, .20f));
    Floor(actor, 62, 0, 2, 384, -.5, Cyan * .35f);
    Floor(actor, 0, 62, 384, 2, -.5, Pink * .30f);
    for (int s = 0; s < 384; s += 48)
    {
        Floor(actor, 30, s + 6, 2, 17, -.5, Color(.31f, .37f, .40f));
        Floor(actor, s + 6, 30, 17, 2, -.5, Color(.31f, .37f, .40f));
    }
    for (int s = 0; s < 6; ++s)
    {
        Floor(actor, 5 + s * 9, 46, 5, 13, 0, Color(.42f, .48f, .53f));
        Floor(actor, 46, 5 + s * 9, 13, 5, 0, Color(.42f, .48f, .53f));
    }
    if (plaza)
    {
        Floor(actor, 96, 96, 92, 92, 0, Color(.09f, .19f, .24f));
        for (int s = 0; s < 4; ++s)
        {
            Floor(actor, 99 + s * 27, 98, 1, 88, .5, Cyan * .4f);
        }
        actor.AddBox(131, 131, 0, 25, 25, 7, Color(.19f, .26f, .35f));
        actor.AddBox(137, 137, 7, 13, 13, 36, Cyan.Glow(2));
    }
}

BuildingActor::BuildingActor(double w, double d, double h, Color color, Color neon)
    : GeometryActor("Building")
    , width(w)
    , depth(d)
{
    struct Shape
    {
        double x, y, w, d, h;
        Color color, neon;
    };

    const Shape b = {0, 0, w, d, h, color, neon};

    AddBox(b.x - 4, b.y - 4, 0, b.w + 8, b.d + 8, 5, Color(.18f, .23f, .30f));
    AddBox(b.x, b.y, 5, b.w, b.d, b.h, b.color);
    // Slight offsets avoid coplanar window/facade depth fighting.
    for (double z = 19; z < b.h; z += 19)
    {
        for (double x = 10; x < b.w - 10; x += 17)
        {
            AddQuad({b.x + x, b.y + b.d + .1, z}, {b.x + x + 7, b.y + b.d + .1, z},
                    {b.x + x + 7, b.y + b.d + .1, z + 6}, {b.x + x, b.y + b.d + .1, z + 6},
                    b.neon.Glow(1.8f));
        }

        for (double y = 10; y < b.d - 10; y += 19)
        {
            AddQuad({b.x + b.w + .1, b.y + y, z}, {b.x + b.w + .1, b.y + y + 8, z},
                    {b.x + b.w + .1, b.y + y + 8, z + 5}, {b.x + b.w + .1, b.y + y, z + 5},
                    Color(.47f, .56f, .70f));
        }
    }

    AddBox(b.x - 1, b.y - 1, b.h + 5, b.w + 2, b.d + 2, 3, b.neon.Glow(3.0f));
    AddBox(b.x + 13, b.y + 14, b.h + 8, 23, 26, 12, b.color * .8f);
    AddBox(b.x + b.w - 16, b.y + 13, b.h + 8, 2, 2, 22, Color(.35f, .41f, .55f));
    AddBox(b.x + b.w - 17, b.y + 12, b.h + 29, 4, 4, 3, Pink.Glow(2.0f));
    // A luminous vertical storefront sign and a dark door.
    AddQuad({b.x + 8, b.y + b.d + .2, 12}, {b.x + 26, b.y + b.d + .2, 12}, {b.x + 26, b.y + b.d + .2, 32},
            {b.x + 8, b.y + b.d + .2, 32}, Color(.035f, .055f, .10f));
    AddQuad({b.x + b.w - 17, b.y + b.d + .2, 27}, {b.x + b.w - 7, b.y + b.d + .2, 27},
            {b.x + b.w - 7, b.y + b.d + .2, 49}, {b.x + b.w - 17, b.y + b.d + .2, 49}, b.neon.Glow(3.5f));
}
