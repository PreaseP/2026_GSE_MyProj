#include "stdafx.h"
#include "Actor.h"
#include <utility>

Actor::Actor(std::string actorName, UpdatePhase updatePhase, RenderLayer renderLayer)
    : name(std::move(actorName))
    , phase(updatePhase)
    , layer(renderLayer)
{
}

Point Actor::WorldPosition() const
{
    const Point base = parent ? parent->WorldPosition() : Point();
    return {base.x + position.x, base.y + position.y, base.z + position.z};
}

void Actor::SetLocalPosition(Point value)
{
    if (position.x != value.x || position.y != value.y || position.z != value.z)
    {
        position = value;
        MarkChanged();
    }
}

void Actor::SetWorldPosition(Point value)
{
    const Point base = parent ? parent->WorldPosition() : Point();
    SetLocalPosition({value.x - base.x, value.y - base.y, value.z - base.z});
}

void Actor::MarkChanged()
{
    ++revision;
    if (parent)
    {
        parent->MarkChanged();
    }
}

void Actor::SetEnabled(bool value)
{
    if (enabled != value)
    {
        enabled = value;
        MarkChanged();
    }
}

void Actor::SetVisible(bool value)
{
    if (visible != value)
    {
        visible = value;
        MarkChanged();
    }
}

bool Actor::IsActive() const
{
    return attached && enabled && !pendingDestroy && (!parent || parent->IsActive());
}

bool Actor::IsVisible() const
{
    return IsActive() && visible && (!parent || parent->IsVisible());
}

void Actor::Destroy()
{
    if (!pendingDestroy)
    {
        pendingDestroy = true;
        MarkChanged();
    }
}

void Actor::RenderChildren(RenderContext& context, RenderLayer pass) const
{
    for (const auto& child : children)
    {
        child->RenderTree(context, pass);
    }
}

void Actor::RenderTree(RenderContext& context, RenderLayer pass) const
{
    if (!IsVisible())
    {
        return;
    }
    if (layer == pass)
    {
        OnDraw(context);
    }
    if (layer != pass || DrawChildrenAutomatically())
    {
        RenderChildren(context, pass);
    }
}
