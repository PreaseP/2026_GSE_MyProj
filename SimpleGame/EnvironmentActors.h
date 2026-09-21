#pragma once
#include "Actor.h"

class GeometryActor : public Actor
{
public:
    explicit GeometryActor(std::string name = "Geometry");
    void AddBox(double x, double y, double z, double w, double d, double h, Color color);
    void AddQuad(Point a, Point b, Point c, Point d, Color color);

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
};

class BuildingActor : public GeometryActor
{
public:
    BuildingActor(double width, double depth, double height, Color color, Color neon);
    bool Overlaps(double x, double y, double radius) const;

    double Width() const
    {
        return width;
    }

    double Depth() const
    {
        return depth;
    }

private:
    double width, depth;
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
    ChunkBoundary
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

void AddTerrainGeometry(GeometryActor& actor, bool plaza);
void AddStreetLightGeometry(GeometryActor& actor);
