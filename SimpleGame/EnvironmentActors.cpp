#include "stdafx.h"
#include "EnvironmentActors.h"
#include "PrototypeWorld.h"
#include "ActorDrawing.h"
#include <algorithm>
#include <utility>
#include <cmath>

namespace
{
    const Color Cyan(.10f, .88f, .95f), Pink(.95f, .16f, .53f), Gold(.98f, .65f, .24f);

    void Floor(GeometryActor& actor, double x, double y, double w, double d, double z, Color color)
    {
        actor.AddQuad({x, y, z}, {x + w, y, z}, {x + w, y + d, z}, {x, y + d, z}, color);
    }

    Point FacePoint(bool side, double plane, double u, double z)
    {
        return side ? Point(plane, u, z) : Point(u, plane, z);
    }

    void FaceRect(GeometryActor& actor, bool side, double plane, double u, double z, double w, double h,
                  Color color)
    {
        actor.AddQuad(FacePoint(side, plane, u, z), FacePoint(side, plane, u + w, z),
                      FacePoint(side, plane, u + w, z + h), FacePoint(side, plane, u, z + h), color);
    }

    void Billboard(GeometryActor& actor, double plane, double u, double z, double w, double h, Color neon,
                   std::uint64_t style)
    {
        // Procedural ad artwork stays in the static mesh; no per-sign texture or draw call.
        FaceRect(actor, false, plane, u - 2, z - 2, w + 4, h + 4, Color(.025f, .04f, .06f));
        for (int strip = 0; strip < 8; ++strip)
        {
            const float shade = .14f + strip * .025f;
            FaceRect(actor, false, plane + .1, u, z + strip * h / 8, w, h / 8,
                     Color(.04f, shade * .8f, shade).Glow(.35f));
        }
        FaceRect(actor, false, plane + .2, u, z, 1.5, h, neon.Glow(2.5f));
        FaceRect(actor, false, plane + .2, u + w - 1.5, z, 1.5, h, neon.Glow(2.5f));
        const Color portrait(.25f, .56f, .66f);
        const double artHeight = h - 14, cx = u + w * .5, head = z + artHeight * .65;
        actor.AddQuad({u + w * .15, plane + .3, z + artHeight * .15},
                      {u + w * .85, plane + .3, z + artHeight * .15},
                      {cx + w * .13, plane + .3, z + artHeight * .46},
                      {cx - w * .13, plane + .3, z + artHeight * .46}, portrait.Glow(.7f));
        FaceRect(actor, false, plane + .3, cx - w * .09, z + artHeight * .42, w * .18, artHeight * .13,
                 portrait);
        actor.AddQuad({cx - w * .17, plane + .3, head - artHeight * .09},
                      {cx + w * .17, plane + .3, head - artHeight * .09},
                      {cx + w * .21, plane + .3, head + artHeight * .09},
                      {cx - w * .21, plane + .3, head + artHeight * .09}, portrait.Glow(.7f));
        FaceRect(actor, false, plane + .4, cx - w * .21, head + artHeight * .08, w * .42, artHeight * .07,
                 Color(.055f, .12f, .18f));
        FaceRect(actor, false, plane + .4, cx - w * .18, head, w * .36, artHeight * .025, neon.Glow(2.2f));
        // Small NOVA/ION headers, built from 5x7 pixels rather than HUD text.
        static const unsigned char nova[][7] = {{17, 25, 25, 21, 19, 19, 17},
                                                {14, 17, 17, 17, 17, 17, 14},
                                                {17, 17, 17, 17, 17, 10, 4},
                                                {14, 17, 17, 31, 17, 17, 17}};
        static const unsigned char ion[][7] = {
            {31, 4, 4, 4, 4, 4, 31}, {14, 17, 17, 17, 17, 17, 14}, {17, 25, 25, 21, 19, 19, 17}};
        const bool shortName = (style & 1) != 0;
        const int letters = shortName ? 3 : 4;
        const double pixel = (std::min)(1.2, w / (letters * 6 + 3));
        for (int letter = 0; letter < letters; ++letter)
        {
            for (int row = 0; row < 7; ++row)
            {
                const auto bits = shortName ? ion[letter][row] : nova[letter][row];
                for (int column = 0; column < 5; ++column)
                {
                    if (bits & (1 << (4 - column)))
                    {
                        FaceRect(actor, false, plane + .4, u + 3 + (letter * 6 + column) * pixel,
                                 z + h - 3 - (row + 1) * pixel, pixel * .8, pixel * .8,
                                 Color(.72f, .91f, .96f).Glow(1.4f));
                    }
                }
            }
        }
        for (int line = 0; line < 4; ++line)
        {
            FaceRect(actor, false, plane + .5, u + 3, z + 3 + line * 2.5, w * .55, .6, neon.Glow(.6f));
        }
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
    if (!modelRole.empty() &&
        context.renderer.FitAsset(context.renderer.AssetRole(modelRole, modelVariant),
                                  {p.x + modelOffset.x, p.y + modelOffset.y, p.z + modelOffset.z}, modelSize,
                                  modelReverse))
    {
        return;
    }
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

void GeometryActor::UseAsset(std::string role, Point size, Point offset, size_t variant, bool reverse)
{
    modelRole = std::move(role);
    modelSize = size;
    modelOffset = offset;
    modelVariant = variant;
    modelReverse = reverse;
    MarkChanged();
}

void BuildingActor::OnDraw(RenderContext& context) const
{
    const Point p = WorldPosition();
    if (!buildingRole.empty() &&
        context.renderer.StackedBuilding(context.renderer.AssetRole(buildingRole, buildingVariant), p,
                                         {width, depth, requestedHeight}, buildingReverse))
    {
        return;
    }
    // Tag all facade, sign and roof primitives with the same whole-building bounds.
    context.renderer.DrawOccluder({p.x - 4, p.y - 4, p.z},
                                  {p.x + width + 4, p.y + depth + 6, p.z + height + 36},
                                  [&]()
                                  {
                                      GeometryActor::OnDraw(context);
                                  });
}

void BuildingActor::UseBuildingAsset(std::string role, size_t variant, bool reverse)
{
    buildingRole = std::move(role);
    buildingVariant = variant;
    buildingReverse = reverse;
    MarkChanged();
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
        r.DrawModel("plaza_signal_cyber_v2", p,
                    [&]()
                    {
                        r.Box(p.x, p.y, p.z, 17, 1.5, 8, Cyan.Glow(2.2f));
                        r.Box(p.x, p.y + 15.5, p.z, 17, 1.5, 8, Cyan.Glow(2.2f));
                        r.Box(p.x, p.y, p.z, 1.5, 17, 8, Cyan.Glow(2.2f));
                        r.Box(p.x + 15.5, p.y, p.z, 1.5, 17, 8, Cyan.Glow(2.2f));
                        r.Box(p.x + 6, p.y + 6, p.z + 3, 5, 5, 5, Pink.Glow(2));
                    });
    }
    else if (type == DecorationType::Rain)
    {
        // A single bounded weather layer for the whole view, never one emitter per chunk.
        const double scale = context.world.Scale();
        for (int drop = 0; drop < 128; ++drop)
        {
            const unsigned pattern = static_cast<unsigned>(drop + 1) * 2654435761u;
            const double sx = (static_cast<double>(pattern % 997) / 997 - .5) * r.Width();
            const double phase = std::fmod(
                time * (.65 + drop % 5 * .07) + static_cast<double>((pattern >> 10) % 991) / 991, 1.0);
            const double sy = (phase - .5) * (r.Height() + 80);
            const double z = 36 + drop % 7 * 19;
            const double x = context.world.CameraX() + sy / scale + sx / (2 * scale) + z;
            const double y = context.world.CameraY() + sy / scale - sx / (2 * scale) + z;
            const double length = 7 + drop % 4 * 3;
            r.Quad({x, y, z}, {x + .5, y, z}, {x - 1.5, y - 1, z - length}, {x - 2, y - 1, z - length},
                   Color(.14f, .23f, .29f));
        }
    }
    else if (type == DecorationType::ChunkBoundary && context.world.ShowChunkBorders())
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
    actor.AddBox(0, 0, 0, 2.5, 2.5, 58, Color(.10f, .15f, .21f));
    actor.AddBox(-1, -1, 12, 4.5, 4.5, 11, Color(.17f, .22f, .27f));
    actor.AddBox(-8, 0, 58, 12, 3, 2, Color(.13f, .18f, .24f));
    actor.AddBox(-8, 0, 57, 9, 3, 1, Color(.61f, .89f, .96f).Glow(2.5f));
    actor.AddBox(.6, -.2, 28, 1, 1, 19, Cyan.Glow(1.1f));
    Floor(actor, -14, -9, 25, 18, -.35, Color(.075f, .16f, .20f));
}

void AddSkybridgeGeometry(GeometryActor& actor, double fromX, double toX, double y, Color neon)
{
    const double length = toX - fromX;
    actor.AddBox(fromX, y, 58, length, 12, 3, Color(.10f, .17f, .22f));
    actor.AddBox(fromX, y, 61, length, 1, 12, Color(.08f, .18f, .24f));
    actor.AddBox(fromX, y + 11, 61, length, 1, 12, Color(.08f, .18f, .24f));
    actor.AddBox(fromX, y + 11.1, 64, length, .7, 1, neon.Glow(1.8f));
    actor.AddBox(fromX, y, 74, length, 12, 2, Color(.13f, .20f, .25f));
    for (double x = fromX + 4; x < toX; x += 12)
    {
        actor.AddBox(x, y + 11.2, 61, 1, .5, 13, Color(.18f, .26f, .31f));
    }
    // Service conduits hang above the interior alley, away from the street grid.
    actor.AddBox(fromX, y + 4, 48, length, 2, 2, Color(.22f, .23f, .25f));
    actor.AddBox(fromX, y + 7, 45, length, 1.5, 1.5, Color(.12f, .21f, .24f));
}

void AddTerrainGeometry(GeometryActor& actor, bool plaza, std::uint64_t style)
{
    const Color accent = style % 2 ? Cyan : Pink;
    Floor(actor, 0, 0, 384, 384, -2, Color(.035f, .055f, .075f));
    Floor(actor, 66, 66, 310, 310, -1, Color(.075f, .095f, .12f));
    Floor(actor, 62, 0, 2, 384, -.5, Cyan * .28f);
    Floor(actor, 0, 62, 384, 2, -.5, Pink * .25f);
    Floor(actor, 68, 68, 1, 308, -.5, Color(.16f, .19f, .22f));
    Floor(actor, 68, 68, 308, 1, -.5, Color(.16f, .19f, .22f));
    for (int s = 0; s < 384; s += 48)
    {
        Floor(actor, 30, s + 6, 2, 17, -.5, Color(.26f, .30f, .32f));
        Floor(actor, s + 6, 30, 17, 2, -.5, Color(.26f, .30f, .32f));
        // Broken neon streaks suggest reflected signs on wet asphalt, with no extra render pass.
        const double shift = static_cast<double>((style >> (s / 48 * 7)) % 17);
        Floor(actor, 7, s + 8 + shift, 17, 12, -.45, Color(.055f, .10f, .13f));
        Floor(actor, s + 8 + shift, 7, 12, 17, -.45, Color(.07f, .075f, .12f));
        for (int line = 0; line < 3; ++line)
        {
            Floor(actor, 10 + line * 3, s + 10 + shift, 1.2, 7 + line * 3, -.3,
                  (Cyan * (.19f - line * .035f)).Glow(.12f));
            Floor(actor, s + 10 + shift, 10 + line * 3, 7 + line * 3, 1.2, -.3,
                  (Pink * (.19f - line * .035f)).Glow(.12f));
        }
    }
    for (int s = 0; s < 6; ++s)
    {
        Floor(actor, 5 + s * 9, 46, 5, 13, 0, Color(.42f, .48f, .53f));
        Floor(actor, 46, 5 + s * 9, 13, 5, 0, Color(.42f, .48f, .53f));
    }
    if (plaza)
    {
        Floor(actor, 96, 96, 92, 92, 0, Color(.055f, .11f, .15f));
        for (int s = 0; s < 4; ++s)
        {
            Floor(actor, 99 + s * 27, 98, 1, 88, .5, Cyan * .4f);
        }
        actor.AddBox(131, 131, 0, 25, 25, 7, Color(.11f, .16f, .21f));
        actor.AddBox(138, 138, 7, 11, 11, 35, Color(.08f, .18f, .23f));
        actor.AddBox(137, 137, 18, 13, 13, 2, accent.Glow(2));
        actor.AddBox(137, 137, 36, 13, 13, 2, Cyan.Glow(2));
    }
}

BuildingActor::BuildingActor(double w, double d, double h, Color color, Color neon, std::uint64_t style,
                             bool billboard)
    : GeometryActor("Building")
    , width(w)
    , depth(d)
    , height((std::max)(48.0, std::round(h / 48) * 48))
    , requestedHeight(h)
{
    h = height; // Asset failure still uses repeated floors, never one stretched facade.
    AddBox(-4, -4, 0, w + 8, d + 8, 5, Color(.12f, .15f, .18f));
    AddBox(0, 0, 5, w, d, 30, color * .85f);
    AddBox(6, 6, 35, w - 12, d - 12, h - 30, color);
    AddBox(4, 4, 35, w - 8, d - 8, 2, Color(.16f, .20f, .24f));
    // Most windows are dark; scattered cold windows and occasional warm rooms break the grid.
    for (int floor = 1; floor * 48 < h; ++floor)
    {
        const double z = floor * 48 + 16;
        AddBox(4, 4, floor * 48 - 1, w - 8, d - 8, 2, Color(.16f, .20f, .24f));
        for (int side = 0; side < 2; ++side)
        {
            const double length = side ? d : w, plane = (side ? w : d) - 6 + .15;
            for (int column = 0; 12 + column * 18 < length - 15; ++column)
            {
                const unsigned pattern =
                    static_cast<unsigned>(style >> 12) + floor * 37u + column * 19u + side * 53u;
                const Color window = pattern % 7 < 2     ? Color(.35f, .65f, .77f).Glow(.85f)
                                     : pattern % 11 == 0 ? Gold.Glow(.6f)
                                                         : Color(.075f, .13f, .18f);
                FaceRect(*this, side != 0, plane, 12 + column * 18, z, 9, 8, window);
            }
        }
    }

    // Vertical facade ribs, utility pipes and a restrained luminous crown.
    AddBox(w - 7, 8, 38, 1.5, 1.5, h - 34, neon.Glow(1.2f));
    AddBox(8, d - 7, 38, 1.5, 1.5, h - 34, Color(.18f, .30f, .36f));
    AddBox(w - 5.5, d * .6, 8, 1.5, 1.5, h - 8, Color(.24f, .27f, .30f));
    AddBox(4, 4, h + 5, w - 8, d - 8, 3, Color(.13f, .20f, .25f));
    AddBox(5, d - 5, h + 8, w - 10, 1, 1.5, neon.Glow(2.2f));
    AddBox(w - 5, 5, h + 8, 1, d - 10, 1.5, Cyan.Glow(1.8f));
    AddBox(14, 14, h + 8, w * .38, d * .4, 13, color * .8f);
    AddBox(w - 24, 15, h + 8, 9, 19, 7, Color(.17f, .21f, .25f));
    for (int vent = 0; vent < 4; ++vent)
    {
        AddBox(w - 23, 17 + vent * 4, h + 15, 7, 1, .7, Color(.28f, .34f, .38f));
    }
    AddBox(w - 17, d - 20, h + 8, 2, 2, 27, Color(.21f, .28f, .32f));
    AddBox(w - 18, d - 21, h + 34, 4, 4, 2, Pink.Glow(2));

    // Street-level shutters, shop canopy and a stacked vertical sign.
    FaceRect(*this, false, d + .2, 8, 7, 18, 23, Color(.025f, .045f, .06f));
    FaceRect(*this, false, d + .2, 33, 10, w - 42, 16, Color(.08f, .18f, .22f));
    for (int shutter = 0; shutter < 4; ++shutter)
    {
        FaceRect(*this, false, d + .3, 33, 12 + shutter * 3, w - 42, .7, Color(.23f, .31f, .35f));
    }
    AddBox(-1, d - 2, 31, w + 2, 7, 2, Color(.09f, .14f, .18f));
    AddBox(-1, d + 5, 31, w + 2, 1, 1, neon.Glow(2));
    if (h >= 96)
    {
        FaceRect(*this, true, w - 5.6, d - 27, 43, 14, 51, Color(.03f, .055f, .08f));
        for (int glyph = 0; glyph < 5; ++glyph)
        {
            FaceRect(*this, true, w - 5.5, d - 24, 47 + glyph * 9, 8, 1.5, neon.Glow(2.2f));
            FaceRect(*this, true, w - 5.5, d - 21, 47 + glyph * 9, 1.5, 5, neon.Glow(2.2f));
        }
    }
    if (billboard && h >= 96)
    {
        Billboard(*this, d - 5.6, 12, 42, w * .57, (std::min)(100.0, h - 60), neon, style);
    }
}
