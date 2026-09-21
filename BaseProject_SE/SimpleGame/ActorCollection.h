#pragma once
#include "SceneGraph.h"
#include <algorithm>
#include <stdexcept>
#include <type_traits>
#include <utility>

// A typed view of scene-owned actors, not a second owner. IDs survive allocation
// changes; removal and ancestor destruction cannot leave dangling pointers here.
template <class T> class ActorCollection
{
    static_assert(std::is_base_of<Actor, T>::value, "ActorCollection requires an Actor type");

  public:
    class Iterator
    {
      public:
        Iterator(const ActorCollection* collection, size_t index) : collection(collection), index(index)
        {
            Skip();
        }

        T& operator*() const
        {
            return *static_cast<T*>(collection->scene.Find(collection->ids[index]));
        }

        T* operator->() const
        {
            return &**this;
        }

        Iterator& operator++()
        {
            ++index;
            Skip();
            return *this;
        }

        bool operator!=(const Iterator& other) const
        {
            return collection != other.collection || index != other.index;
        }

        bool operator==(const Iterator& other) const
        {
            return !(*this != other);
        }

      private:
        friend class ActorCollection;
        const ActorCollection* collection;
        size_t index;

        void Skip()
        {
            while (index < collection->ids.size())
            {
                const Actor* actor = collection->scene.Find(collection->ids[index]);
                if (actor && actor->IsActive())
                {
                    break;
                }
                ++index;
            }
        }
    };

    ActorCollection(SceneGraph& scene, ActorId parent, const std::string& name, ActorLayer layer)
        : scene(scene), parent(parent), name(name), layer(layer)
    {
    }

    std::function<void(const T&)> draw;
    std::function<void(T&)> added;

    T& push_back(T value)
    {
        std::unique_ptr<T> actor(new T(value));
        actor->name = name;
        actor->layer = layer;
        if (draw)
        {
            const auto callback = draw;
            actor->draw = [callback](const Actor& node)
            {
                callback(static_cast<const T&>(node));
            };
        }
        T& result = static_cast<T&>(scene.Add(std::move(actor), parent));
        ids.push_back(result.Id());
        if (added)
        {
            added(result);
        }
        return result;
    }

    Iterator begin() const
    {
        return Iterator(this, 0);
    }

    Iterator end() const
    {
        return Iterator(this, ids.size());
    }

    size_t size() const
    {
        size_t count = 0;
        for (const T& actor : *this)
        {
            (void)actor;
            ++count;
        }
        return count;
    }

    T& operator[](size_t index) const
    {
        for (T& actor : *this)
        {
            if (index-- == 0)
            {
                return actor;
            }
        }
        throw std::out_of_range("Actor index");
    }

    void erase(Iterator entry)
    {
        scene.Destroy(ids.at(entry.index));
        ids.erase(ids.begin() + entry.index);
    }

    template <class Predicate> void RemoveIf(Predicate predicate)
    {
        ids.erase(std::remove_if(ids.begin(), ids.end(),
                                 [&](ActorId id)
                                 {
                                     const T* actor = static_cast<T*>(scene.Find(id));
                                     if (!actor)
                                     {
                                         return true;
                                     }
                                     if (predicate(*actor))
                                     {
                                         scene.Destroy(id);
                                         return true;
                                     }
                                     return false;
                                 }),
                  ids.end());
    }

    void clear()
    {
        for (ActorId id : ids)
        {
            scene.Destroy(id);
        }
        ids.clear();
    }

  private:
    SceneGraph& scene;
    ActorId parent;
    std::string name;
    ActorLayer layer;
    std::vector<ActorId> ids;
};
