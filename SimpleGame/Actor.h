#pragma once

#include "Renderer.h"
#include <memory>
#include <string>
#include <vector>

class PrototypeWorld;
class SceneGraph;
class KoreanText;
using ActorId = std::uint64_t;

enum class UpdatePhase
{
    Player,
    Decoration,
    Enemy,
    Weapon,
    Projectile,
    Pickup,
    Count
};
enum class RenderLayer
{
    World,
    Overlay
};

struct ActorContext
{
    PrototypeWorld& world;
    SceneGraph& scene;
    bool halt = false;
};

struct RenderContext
{
    Renderer& renderer;
    const PrototypeWorld& world;
    KoreanText* text = nullptr;
    bool help = true;
    bool paused = false;
};

class Actor
{
public:
    explicit Actor(std::string name = "Actor", UpdatePhase phase = UpdatePhase::Decoration,
                   RenderLayer layer = RenderLayer::World);
    virtual ~Actor() = default;
    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;

    ActorId Id() const
    {
        return id;
    }

    const std::string& Name() const
    {
        return name;
    }

    const Actor* Parent() const
    {
        return parent;
    }

    Point LocalPosition() const
    {
        return position;
    }

    Point WorldPosition() const;
    void SetLocalPosition(Point value);
    void SetWorldPosition(Point value);
    void SetEnabled(bool value);
    void SetVisible(bool value);
    bool IsActive() const;
    bool IsVisible() const;
    void Destroy();

    std::uint64_t Revision() const
    {
        return revision;
    }

    void RenderTree(RenderContext& context, RenderLayer layer) const;

protected:
    virtual void OnUpdate(float dt, ActorContext& context)
    {
    }

    virtual void OnDraw(RenderContext& context) const
    {
    }

    virtual bool DrawChildrenAutomatically() const
    {
        return true;
    }

    void RenderChildren(RenderContext& context, RenderLayer layer) const;
    void MarkChanged();

private:
    friend class SceneGraph;
    ActorId id = 0;
    std::string name;
    UpdatePhase phase;
    RenderLayer layer;
    Point position;
    Actor* parent = nullptr;
    std::vector<std::unique_ptr<Actor>> children;
    bool enabled = true, visible = true, pendingDestroy = false, attached = false;
    std::uint64_t revision = 1;
};
