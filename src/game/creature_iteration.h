#pragma once

#include "memory_fast.h"

#include <cstddef>
#include <iterator>
#include <memory>
#include <ranges>
#include <utility>
#include <vector>

class Creature;
class game;
class monster;
class npc;

namespace creature_iteration {

template <typename T> class non_dead_range: public std::ranges::view_interface<non_dead_range<T>> {
public:
    std::shared_ptr<std::vector<weak_ptr_fast<T>>> items;
    non_dead_range(): items(std::make_shared<std::vector<weak_ptr_fast<T>>>()) {}

    class iterator {
    private:
        std::shared_ptr<std::vector<weak_ptr_fast<T>>> data_ref;
        typename std::vector<weak_ptr_fast<T>>::iterator iter;

        auto valid() -> bool;

    public:
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using pointer = T*;
        using reference = T&;
        using iterator_category = std::forward_iterator_tag;
        using iterator_concept = std::forward_iterator_tag;

        shared_ptr_fast<T> current;

        iterator() = default;

        iterator(std::shared_ptr<std::vector<weak_ptr_fast<T>>> ref,
                 typename std::vector<weak_ptr_fast<T>>::iterator t)
            : data_ref(std::move(ref)),
              iter(t) {
            if (data_ref) {
                while (iter != data_ref->end() && !valid()) { ++iter; }
            }
        }

        iterator(const iterator&) = default;
        iterator& operator=(const iterator&) = default;

        auto operator==(const iterator& rhs) const -> bool { return iter == rhs.iter; }

        auto operator++() -> iterator& {
            if (!data_ref) { return *this; }

            do { ++iter; } while (iter != data_ref->end() && !valid());
            return *this;
        }

        auto operator++(int) -> iterator {
            auto tmp = *this;
            ++(*this);
            return tmp;
        }

        auto operator*() const -> reference { return *current; }
    };

    auto begin() -> iterator {
        if (!items) { return end(); }
        return iterator(items, items->begin());
    }

    auto end() -> iterator {
        if (!items) { return iterator(); }
        return iterator(items, items->end());
    }
};

class monster_range: public non_dead_range<monster> {
public:
    monster_range(game& game_ref);
};

class npc_range: public non_dead_range<npc> {
public:
    npc_range(game& game_ref);
};

template <> auto non_dead_range<monster>::iterator::valid() -> bool;
template <> auto non_dead_range<npc>::iterator::valid() -> bool;
template <> auto non_dead_range<Creature>::iterator::valid() -> bool;

/// Visit living monsters from a weak snapshot of the active game.
/// Creatures added after the snapshot are excluded, and expired entries are skipped.
auto all_monsters() -> monster_range;

/// Visit living NPCs with the same snapshot and lifetime rules as all_monsters().
auto all_npcs() -> npc_range;

} // namespace creature_iteration
