#include "measure.hpp"

#include <entt/entt.hpp>
#include <vector>

namespace {

std::vector<entt::entity> created(entt::registry& registry) {
    std::vector<entt::entity> entities(entity_count);
    for (auto& entity : entities) {
        entity = registry.create();
    }
    return entities;
}

template <typename... Cs>
void add_all(entt::registry& registry, entt::entity entity, std::int64_t value) {
    (registry.emplace<Cs>(entity, value++), ...);
}

template <typename... Cs>
void iterate(const char* name, std::int64_t items, entt::registry& registry) {
    measure(name, items, [&] {
        std::int64_t total = 0;
        registry.view<const Cs...>().each([&](const Cs&... components) { total += (components.value + ...); });
        keep(total);
    });
}

template <typename... Cs>
void iterate_full(const char* name) {
    entt::registry registry;
    std::int64_t value = 0;
    for (const auto entity : created(registry)) {
        add_all<Cs...>(registry, entity, value++);
    }
    iterate<Cs...>(name, entity_count, registry);
}

}  // namespace

int main() {
    {
        entt::registry registry;
        std::vector<entt::entity> entities(entity_count);
        measure("create_destroy", entity_count, [&] {
            for (auto& entity : entities) {
                entity = registry.create();
            }
            for (const auto entity : entities) {
                registry.destroy(entity);
            }
        });
    }
    {
        entt::registry registry;
        const auto entities = created(registry);
        measure("add_remove", entity_count, [&] {
            std::int64_t value = 0;
            for (const auto entity : entities) {
                registry.emplace<C0>(entity, value++);
            }
            for (const auto entity : entities) {
                registry.remove<C0>(entity);
            }
        });
    }
    iterate_full<C0>("iterate_1");
    iterate_full<C0, C1>("iterate_2");
    iterate_full<C0, C1, C2, C3, C4, C5, C6, C7>("iterate_8");
    {
        entt::registry registry;
        std::int64_t place = 0;
        for (const auto entity : created(registry)) {
            registry.emplace<C0>(entity, place);
            if (place % sparse_stride == 0) {
                registry.emplace<C1>(entity, place + 1);
            }
            ++place;
        }
        iterate<C0, C1>("iterate_sparse", sparse_count, registry);
    }
    {
        entt::registry registry;
        for (const auto entity : created(registry)) {
            registry.emplace<C0>(entity, 0);
        }
        measure("write_1", entity_count, [&] {
            registry.view<C0>().each([](C0& component) { ++component.value; });
            keep(registry);
        });
    }
}
