#pragma once
#include "Actor.h"

class GeometryActor : public Actor
{
public:
    explicit GeometryActor(std::string name = "Geometry");
    void AddBox(double x, double y, double z, double w, double d, double h, Color color);
    void AddQuad(Point a, Point b, Point c, Point d, Color color);
    void UseAsset(std::string role, Point size, Point offset = {}, size_t variant = 0, bool reverse = false);

protected:
    void OnDraw(RenderContext& context) const override;

private:
    struct Primitive
    {
        bool box;
        Point a, b, c, d;
        Color color;
    };

    std::vector<Primitive> geometry;
    std::string modelRole;
    Point modelSize, modelOffset;
    size_t modelVariant = 0;
    bool modelReverse = false;
};

class BuildingActor : public GeometryActor
{
public:
    BuildingActor(double width, double depth, double height, Color color, Color neon, std::uint64_t style = 0,
                  bool billboard = false);
    bool Overlaps(double x, double y, double radius) const;
    void UseBuildingAsset(std::string role, size_t variant, bool reverse = false);

    double Width() const
    {
        return width;
    }

    double Depth() const
    {
        return depth;
    }

    double Height() const
    {
        // Procedural fallback height. GLB reveal bounds use the actual stacked module height.
        return height;
    }

protected:
    void OnDraw(RenderContext& context) const override;

private:
    double width, depth, height, requestedHeight;
    std::string buildingRole;
    size_t buildingVariant = 0;
    bool buildingReverse = false;
};

class CachedGroupActor : public Actor
{
public:
    explicit CachedGroupActor(Renderer::MeshKey key);

protected:
    void OnDraw(RenderContext& context) const override;

    bool DrawChildrenAutomatically() const override
    {
        return false;
    }

private:
    Renderer::MeshKey key;
};

enum class DecorationType
{
    DeliveryDrone,
    PlazaLight,
    ChunkBoundary,
    Rain
};

class DecorationActor : public Actor
{
public:
    DecorationActor(DecorationType type, double offset = 0);

protected:
    void OnUpdate(float dt, ActorContext& context) override;
    void OnDraw(RenderContext& context) const override;

private:
    DecorationType type;
    double offset;
    float time = 0;
};

void AddTerrainGeometry(GeometryActor& actor, bool plaza, std::uint64_t style = 0);
void AddStreetLightGeometry(GeometryActor& actor);
void AddSkybridgeGeometry(GeometryActor& actor, double fromX, double toX, double y, Color neon);
