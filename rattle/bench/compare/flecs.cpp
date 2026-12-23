#include "measure.hpp"

#include <flecs.h>
#include <vector>

namespace {

std::vector<flecs::entity> created(flecs::world& world) {
    std::vector<flecs::entity> entities(entity_count);
    for (auto& entity : entities) {
        entity = world.entity();
    }
    return entities;
}

template <typename... Cs>
void add_all(flecs::entity entity, std::int64_t value) {
    (entity.set<Cs>(Cs{value++}), ...);
}

template <typename... Cs>
void iterate(const char* name, std::int64_t items, flecs::world& world) {
    const auto query = world.query<const Cs...>();
    measure(name, items, [&] {
        std::int64_t total = 0;
        query.each([&](const Cs&... components) { total += (components.value + ...); });
        keep(total);
    });
}

template <typename... Cs>
void iterate_full(const char* name) {
    flecs::world world;
    std::int64_t value = 0;
    for (const auto entity : created(world)) {
        add_all<Cs...>(entity, value++);
    }
    iterate<Cs...>(name, entity_count, world);
}

}  // namespace

int main() {
    {
        flecs::world world;
        std::vector<flecs::entity> entities(entity_count);
        measure("create_destroy", entity_count, [&] {
            for (auto& entity : entities) {
                entity = world.entity();
            }
            for (const auto entity : entities) {
                entity.destruct();
            }
        });
    }
    {
        flecs::world world;
        const auto entities = created(world);
        measure("add_remove", entity_count, [&] {
            std::int64_t value = 0;
            for (const auto entity : entities) {
                entity.set<C0>(C0{value++});
            }
            for (const auto entity : entities) {
                entity.remove<C0>();
            }
        });
    }
    iterate_full<C0>("iterate_1");
    iterate_full<C0, C1>("iterate_2");
    iterate_full<C0, C1, C2, C3, C4, C5, C6, C7>("iterate_8");
    {
        flecs::world world;
        std::int64_t place = 0;
        for (const auto entity : created(world)) {
            entity.set<C0>(C0{place});
            if (place % sparse_stride == 0) {
                entity.set<C1>(C1{place + 1});
            }
            ++place;
        }
        iterate<C0, C1>("iterate_sparse", sparse_count, world);
    }
    {
        flecs::world world;
        for (const auto entity : created(world)) {
            entity.set<C0>(C0{0});
        }
        const auto query = world.query<C0>();
        measure("write_1", entity_count, [&] {
            query.each([](C0& component) { ++component.value; });
            keep(world);
        });
    }
}
