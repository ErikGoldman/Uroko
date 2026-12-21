// The C++ side of the differential test: the same steps as `src/main.rt`, printed the same way.
// Build: c++ -std=c++17 -Iinclude rattle/difftest/cpp/driver.cpp build/libashiato.a -lpthread
#include <ashiato/ashiato.hpp>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

struct Frozen {};

// The same generator as the Rattle driver's, so a seed gives both the same steps.
struct Steps {
    std::uint64_t state;

    std::uint64_t next() {
        state ^= state << 13U;
        state ^= state >> 7U;
        state ^= state << 17U;
        return state;
    }

    std::size_t pick(std::size_t count) {
        return static_cast<std::size_t>(next() % count);
    }
};

std::uint32_t version_of(ashiato::Entity entity) {
    return static_cast<std::uint32_t>(entity.value >> 32U);
}

void print_world(const ashiato::Registry& registry, ashiato::Entity frozen, const std::vector<ashiato::Entity>& made) {
    const std::uint32_t base = made.empty() ? 0U : ashiato::Registry::entity_index(made.front());
    for (std::size_t place = 0; place < made.size(); ++place) {
        const ashiato::Entity entity = made[place];
        const bool alive = registry.alive(entity);
        const bool has_height = alive && registry.contains<std::uint32_t>(entity);
        const std::string value = has_height ? std::to_string(registry.get<std::uint32_t>(entity)) : "-";
        const bool height_dirty = has_height && registry.is_dirty<std::uint32_t>(entity);
        const bool tagged = alive && registry.has(entity, frozen);
        const bool tag_dirty = tagged && registry.is_dirty(entity, frozen);
        std::printf("%zu index=%u version=%u alive=%s height=%s height_dirty=%s frozen=%s frozen_dirty=%s\n", place,
                    ashiato::Registry::entity_index(entity) - base, version_of(entity), alive ? "true" : "false",
                    value.c_str(), height_dirty ? "true" : "false", tagged ? "true" : "false",
                    tag_dirty ? "true" : "false");
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: driver SEED STEPS\n");
        return 2;
    }
    const std::uint64_t seed = std::strtoull(argv[1], nullptr, 10);
    const std::size_t count = static_cast<std::size_t>(std::strtoull(argv[2], nullptr, 10));
    ashiato::Registry registry;
    registry.register_component<std::uint32_t>("Height");
    const ashiato::Entity frozen = registry.register_component<Frozen>("Frozen");
    Steps steps{seed | 1U};
    std::vector<ashiato::Entity> made;
    for (std::size_t step = 0; step < count; ++step) {
        const std::uint64_t op = steps.next() % 8U;
        if (op == 0U || made.empty()) {
            made.push_back(registry.create());
            continue;
        }
        const ashiato::Entity entity = made[steps.pick(made.size())];
        const auto value = static_cast<std::uint32_t>(steps.next() % 1000U);
        if (!registry.alive(entity)) {
            continue;
        }
        switch (op) {
            case 1: registry.destroy(entity); break;
            case 2: registry.add<std::uint32_t>(entity, value); break;
            case 3: registry.remove<std::uint32_t>(entity); break;
            case 4: registry.add<Frozen>(entity); break;
            case 5: registry.remove<Frozen>(entity); break;
            case 6:
                if (registry.contains<std::uint32_t>(entity)) {
                    registry.write<std::uint32_t>(entity) = value;
                }
                break;
            default:
                if (steps.next() % 16U == 0U) {
                    registry.clear_all_dirty<std::uint32_t>();
                    registry.clear_all_dirty<Frozen>();
                }
                break;
        }
    }
    print_world(registry, frozen, made);
}
