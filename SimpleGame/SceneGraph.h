#pragma once

#include "Actor.h"
#include <map>
#include <type_traits>
#include <utility>

class SceneGraph
{
public:
    template <class T, class... Args> T& Spawn(ActorId parent, Args&&... args)
    {
        static_assert(std::is_base_of<Actor, T>::value, "Scene nodes must derive from Actor");
        auto actor = std::make_unique<T>(std::forward<Args>(args)...);
        T& result = *actor;
        actor->id = nextId++;
        index.emplace(actor->id, actor.get());
        pending.push_back({parent, std::move(actor)});
        return result;
    }

    template <class T = Actor> T* Find(ActorId id)
    {
        auto it = index.find(id);
        return it != index.end() && it->second->IsActive() ? dynamic_cast<T*>(it->second) : nullptr;
    }

    template <class T = Actor> const T* Find(ActorId id) const
    {
        auto it = index.find(id);
        return it != index.end() && it->second->IsActive() ? dynamic_cast<const T*>(it->second) : nullptr;
    }

    template <class T> std::vector<T*> Query()
    {
        std::vector<T*> result;
        for (const auto& entry : index)
        {
            if (entry.second->IsActive())
            {
                if (auto actor = dynamic_cast<T*>(entry.second))
                {
                    result.push_back(actor);
                }
            }
        }
        return result;
    }

    template <class T> std::vector<const T*> Query() const
    {
        std::vector<const T*> result;
        for (const auto& entry : index)
        {
            if (entry.second->IsActive())
            {
                if (auto actor = dynamic_cast<const T*>(entry.second))
                {
                    result.push_back(actor);
                }
            }
        }
        return result;
    }

    void Destroy(ActorId id);
    void SetEnabled(ActorId id, bool enabled);
    bool Reparent(ActorId id, ActorId newParent, bool keepWorldPosition = true);
    void Commit();
    void Clear();
    void Update(float dt, ActorContext& context);
    void Draw(RenderContext& context, RenderLayer layer) const;
    Point ToLocal(ActorId parent, Point worldPosition) const;

    size_t Count() const
    {
        return index.size();
    }

private:
    struct Pending
    {
        ActorId parent;
        std::unique_ptr<Actor> actor;
    };

    struct ReparentRequest
    {
        ActorId id, parent;
        bool keepWorld;
    };

    Actor* Raw(ActorId id) const;
    void Unregister(Actor& actor);
    void Prune(std::vector<std::unique_ptr<Actor>>& actors);
    bool MoveParent(const ReparentRequest& request);
    std::map<ActorId, Actor*> index;
    std::vector<std::unique_ptr<Actor>> roots;
    std::vector<Pending> pending;
    std::vector<ReparentRequest> reparentRequests;
    ActorId nextId = 1;
    bool updating = false;
};
