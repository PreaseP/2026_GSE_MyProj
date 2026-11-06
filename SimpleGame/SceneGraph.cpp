#include "stdafx.h"
#include "SceneGraph.h"
#include <algorithm>

Actor* SceneGraph::Raw(ActorId id) const
{
    auto it = index.find(id);
    return it == index.end() ? nullptr : it->second;
}

Point SceneGraph::ToLocal(ActorId parent, Point worldPosition) const
{
    const Actor* node = Raw(parent);
    const Point origin = node ? node->WorldPosition() : Point();
    return {worldPosition.x - origin.x, worldPosition.y - origin.y, worldPosition.z - origin.z};
}

void SceneGraph::Destroy(ActorId id)
{
    if (auto actor = Raw(id))
    {
        actor->Destroy();
    }
}

void SceneGraph::SetEnabled(ActorId id, bool enabled)
{
    if (auto actor = Raw(id))
    {
        actor->SetEnabled(enabled);
    }
}

bool SceneGraph::Reparent(ActorId id, ActorId newParent, bool keepWorldPosition)
{
    const Actor* actor = Raw(id);
    const Actor* parent = Raw(newParent);
    if (!actor || !actor->attached || (newParent && (!parent || !parent->attached)))
    {
        return false;
    }
    for (auto node = parent; node; node = node->parent)
    {
        if (node == actor)
        {
            return false;
        }
    }
    reparentRequests.push_back({id, newParent, keepWorldPosition});
    return true;
}

bool SceneGraph::MoveParent(const ReparentRequest& request)
{
    Actor* actor = Raw(request.id);
    Actor* parent = Raw(request.parent);
    if (!actor || actor->pendingDestroy || (request.parent && (!parent || !parent->IsActive())))
    {
        return false;
    }
    for (auto node = parent; node; node = node->parent)
    {
        if (node == actor)
        {
            return false;
        }
    }
    const Point world = actor->WorldPosition();
    auto& source = actor->parent ? actor->parent->children : roots;
    auto found = std::find_if(source.begin(), source.end(),
                              [&](const std::unique_ptr<Actor>& item)
                              {
                                  return item.get() == actor;
                              });
    if (found == source.end())
    {
        return false;
    }
    if (actor->parent)
    {
        actor->parent->MarkChanged();
    }
    auto owned = std::move(*found);
    source.erase(found);
    actor->parent = parent;
    (parent ? parent->children : roots).push_back(std::move(owned));
    if (request.keepWorld)
    {
        actor->SetWorldPosition(world);
    }
    actor->MarkChanged();
    return true;
}

void SceneGraph::Unregister(Actor& actor)
{
    for (auto& child : actor.children)
    {
        Unregister(*child);
    }
    index.erase(actor.id);
}

void SceneGraph::Prune(std::vector<std::unique_ptr<Actor>>& actors)
{
    for (auto it = actors.begin(); it != actors.end();)
    {
        if ((*it)->pendingDestroy)
        {
            if ((*it)->parent)
            {
                (*it)->parent->MarkChanged();
            }
            Unregister(**it);
            it = actors.erase(it);
        }
        else
        {
            Prune((*it)->children);
            ++it;
        }
    }
}

void SceneGraph::Commit()
{
    // Callers cannot invalidate an in-flight update snapshot.
    if (updating)
    {
        return;
    }
    for (auto& item : pending)
    {
        Actor* parent = Raw(item.parent);
        bool parentDying = false;
        for (auto node = parent; node; node = node->parent)
        {
            parentDying = parentDying || node->pendingDestroy;
        }
        if (item.actor->pendingDestroy || (item.parent && (!parent || !parent->attached || parentDying)))
        {
            index.erase(item.actor->id);
            continue;
        }
        item.actor->parent = parent;
        item.actor->attached = true;
        if (parent)
        {
            parent->MarkChanged();
        }
        (parent ? parent->children : roots).push_back(std::move(item.actor));
    }
    pending.clear();
    for (const auto& request : reparentRequests)
    {
        MoveParent(request);
    }
    reparentRequests.clear();
    Prune(roots);
}

void SceneGraph::Clear()
{
    if (updating)
    {
        return;
    }
    pending.clear();
    reparentRequests.clear();
    roots.clear();
    index.clear();
    // IDs never restart: stale handles cannot resolve to actors in a new level.
}

void SceneGraph::Update(float dt, ActorContext& context)
{
    Commit();
    for (int phase = 0; phase < static_cast<int>(UpdatePhase::Count) && !context.halt; ++phase)
    {
        std::vector<ActorId> snapshot;
        for (const auto& entry : index)
        {
            if (entry.second->IsActive() && static_cast<int>(entry.second->phase) == phase)
            {
                snapshot.push_back(entry.first);
            }
        }
        updating = true;
        for (ActorId id : snapshot)
        {
            if (context.halt)
            {
                break;
            }
            if (auto actor = Find(id))
            {
                actor->OnUpdate(dt, context);
            }
        }
        updating = false;
        Commit();
    }
}

void SceneGraph::Draw(RenderContext& context, RenderLayer layer) const
{
    for (const auto& root : roots)
    {
        root->RenderTree(context, layer);
    }
}
