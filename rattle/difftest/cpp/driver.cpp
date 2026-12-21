// The C++ side of the differential test: the same steps as `src/main.rt`, printed the same way.
// The C++ library was deleted after commit d5cca47, which has the fixes that `main` lacks, so build against it, from
// the repository's root:
//     git worktree add ../ashiato-cpp d5cca47 && cmake -S ../ashiato-cpp -B ../ashiato-cpp/build && cmake --build ../ashiato-cpp/build --target ashiato
//     c++ -std=c++17 -I../ashiato-cpp/include rattle/difftest/cpp/driver.cpp ../ashiato-cpp/build/libashiato.a -lpthread
#include <ashiato/ashiato.hpp>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <optional>
#include <string>
#include <vector>

namespace {

struct Frozen {};

struct Temp {};

struct Clock {
    std::uint32_t value = 0;
};

}  // namespace

template <>
struct ashiato::is_singleton_component<Clock> : std::true_type {};

namespace {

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

void print_world(const ashiato::Registry& registry, ashiato::Entity frozen, ashiato::Entity temp,
                 const std::vector<ashiato::Entity>& made) {
    std::printf("clock=%u clock_dirty=%s\n", registry.get<Clock>().value, registry.is_dirty<Clock>() ? "true" : "false");
    const std::uint32_t base = made.empty() ? 0U : ashiato::Registry::entity_index(made.front());
    for (std::size_t place = 0; place < made.size(); ++place) {
        const ashiato::Entity entity = made[place];
        const bool alive = registry.alive(entity);
        const bool has_height = alive && registry.contains<std::uint32_t>(entity);
        const std::string value = has_height ? std::to_string(registry.get<std::uint32_t>(entity)) : "-";
        const bool height_dirty = has_height && registry.is_dirty<std::uint32_t>(entity);
        const bool tagged = alive && registry.has(entity, frozen);
        const bool tag_dirty = tagged && registry.is_dirty(entity, frozen);
        const bool has_score = alive && registry.contains<std::uint64_t>(entity);
        const std::string points = has_score ? std::to_string(registry.get<std::uint64_t>(entity)) : "-";
        const bool score_dirty = has_score && registry.is_dirty<std::uint64_t>(entity);
        const bool in_temp = alive && registry.alive(temp) && registry.has(entity, temp);
        std::printf("%zu index=%lld version=%u alive=%s height=%s height_dirty=%s frozen=%s frozen_dirty=%s score=%s "
                    "score_dirty=%s temp=%s\n",
                    place, static_cast<long long>(ashiato::Registry::entity_index(entity)) - static_cast<long long>(base),
                    version_of(entity), alive ? "true" : "false",
                    value.c_str(), height_dirty ? "true" : "false", tagged ? "true" : "false",
                    tag_dirty ? "true" : "false", points.c_str(), score_dirty ? "true" : "false",
                    in_temp ? "true" : "false");
    }
}

// What the driver does with what it steps through, as the Rattle driver's `Mode`.
enum class Mode { Plain, Delta, Chain };

Mode mode_named(int argc, char** argv) {
    if (argc == 4 && std::string(argv[3]) == "delta") {
        return Mode::Delta;
    }
    if (argc == 4 && std::string(argv[3]) == "chain") {
        return Mode::Chain;
    }
    return Mode::Plain;
}

std::optional<std::size_t> full_at(Mode mode, std::size_t count) {
    switch (mode) {
        case Mode::Delta: return count / 2U;
        case Mode::Chain: return count / 3U;
        default: return std::nullopt;
    }
}

std::optional<std::size_t> first_delta_at(Mode mode, std::size_t count) {
    return mode == Mode::Chain ? std::optional<std::size_t>(2U * count / 3U) : std::nullopt;
}

void clear_dirty(ashiato::Registry& registry, ashiato::Entity temp) {
    registry.clear_all_dirty<std::uint32_t>();
    registry.clear_all_dirty<Frozen>();
    registry.clear_all_dirty<std::uint64_t>();
    registry.clear_dirty<Clock>();
    if (registry.alive(temp)) {
        registry.clear_all_dirty(temp);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3 && argc != 4) {
        std::fprintf(stderr, "usage: driver SEED STEPS [delta | chain]\n");
        return 2;
    }
    const Mode mode = mode_named(argc, argv);
    const std::uint64_t seed = std::strtoull(argv[1], nullptr, 10);
    const std::size_t count = static_cast<std::size_t>(std::strtoull(argv[2], nullptr, 10));
    ashiato::Registry registry;
    registry.register_component<std::uint32_t>("Height");
    const ashiato::Entity frozen = registry.register_component<Frozen>("Frozen");
    registry.register_component<std::uint64_t>("Score");
    registry.register_component<Clock>("Clock");
    const ashiato::Entity temp = registry.register_component<Temp>("Temp");
    Steps steps{seed | 1U};
    std::vector<ashiato::Entity> made;
    std::optional<ashiato::Registry::Snapshot> full;
    std::vector<ashiato::Registry::DeltaSnapshot> deltas;
    for (std::size_t step = 0; step < count; ++step) {
        if (full_at(mode, count) == step) {
            full = registry.create_snapshot();
            clear_dirty(registry, temp);
        }
        if (first_delta_at(mode, count) == step) {
            deltas.push_back(registry.create_delta_snapshot(*full));
            clear_dirty(registry, temp);
        }
        const std::uint64_t op = steps.next() % 14U;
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
            case 7: registry.write<Clock>().value = value; break;
            case 8: registry.add<std::uint64_t>(entity, steps.next()); break;
            case 9: registry.remove<std::uint64_t>(entity); break;
            case 10:
                if (registry.contains<std::uint64_t>(entity)) {
                    registry.write<std::uint64_t>(entity) = steps.next();
                }
                break;
            case 11:
                if (registry.alive(temp)) {
                    registry.add_tag(entity, temp);
                }
                break;
            case 12:
                // As in the Rattle driver, only plain runs destroy a component.
                if (steps.next() % 8U == 0U && mode == Mode::Plain && registry.alive(temp)) {
                    registry.destroy(temp);
                }
                break;
            default:
                // A delta has only what changed since the last clear, so once there is a full snapshot nothing
                // clears but taking a snapshot, as a real sender does.
                if (steps.next() % 16U == 0U && !full) {
                    clear_dirty(registry, temp);
                }
                break;
        }
    }
    if (!full) {
        print_world(registry, frozen, temp, made);
        return 0;
    }
    deltas.push_back(deltas.empty() ? registry.create_delta_snapshot(*full) : registry.create_delta_snapshot(deltas.back()));
    ashiato::Registry receiver;
    receiver.register_component<std::uint32_t>("Height");
    const ashiato::Entity receiver_frozen = receiver.register_component<Frozen>("Frozen");
    receiver.register_component<std::uint64_t>("Score");
    receiver.register_component<Clock>("Clock");
    const ashiato::Entity receiver_temp = receiver.register_component<Temp>("Temp");
    receiver.restore_snapshot(*full);
    try {
        for (const ashiato::Registry::DeltaSnapshot& delta : deltas) {
            receiver.restore_delta_snapshot(delta);
        }
    } catch (const std::exception& error) {
        std::fprintf(stderr, "apply: %s\n", error.what());
        return 3;
    }
    print_world(receiver, receiver_frozen, receiver_temp, made);
}
