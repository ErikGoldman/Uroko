// The C++ side of `compare.py`: C++'s debug server over the registry that `example/src/main.rt` builds.
// It prints its port, then polls until it is killed.

#include "ashiato/debug_server.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <thread>

struct Position {
    int x = 0;
    int y = 0;
};

struct GameTime {
    int tick = 0;
};

struct Stats {
    float speed = 0.0f;
    bool active = false;
    std::uint8_t level = 0;
    std::uint32_t score = 0;
    std::int64_t debt = 0;
    std::uint64_t total = 0;
    double ratio = 0.0;
};

namespace ashiato {
template <>
struct is_singleton_component<GameTime> : std::true_type {};
}  // namespace ashiato

namespace {

ashiato::ComponentField field(ashiato::Registry& registry, const char* name, std::size_t offset, ashiato::PrimitiveType type) {
    return ashiato::ComponentField{name, offset, registry.primitive_type(type), 1};
}

}  // namespace

int main() {
    using ashiato::PrimitiveType;
    ashiato::Registry registry;

    const ashiato::Entity position = registry.register_component<Position>("Position");
    registry.set_component_fields(
        position,
        {field(registry, "x", offsetof(Position, x), PrimitiveType::I32),
         field(registry, "y", offsetof(Position, y), PrimitiveType::I32)});
    const ashiato::Entity game_time = registry.register_component<GameTime>("GameTime");
    registry.set_component_fields(game_time, {field(registry, "tick", offsetof(GameTime, tick), PrimitiveType::I32)});
    const ashiato::Entity stats = registry.register_component<Stats>("Stats");
    registry.set_component_fields(
        stats,
        {field(registry, "speed", offsetof(Stats, speed), PrimitiveType::F32),
         field(registry, "active", offsetof(Stats, active), PrimitiveType::Bool),
         field(registry, "level", offsetof(Stats, level), PrimitiveType::U8),
         field(registry, "score", offsetof(Stats, score), PrimitiveType::U32),
         field(registry, "debt", offsetof(Stats, debt), PrimitiveType::I64),
         field(registry, "total", offsetof(Stats, total), PrimitiveType::U64),
         field(registry, "ratio", offsetof(Stats, ratio), PrimitiveType::F64)});
    registry.write<GameTime>().tick = 42;

    std::string control_name = "Control";
    control_name += "\x01\b\f\x1f";
    const ashiato::Entity control = registry.register_tag(control_name);
    const ashiato::Entity marked = registry.register_tag("Marked");

    const ashiato::Entity ball = registry.create();
    registry.add<Position>(ball, Position{5, 6});
    registry.add_tag(ball, control);
    const ashiato::Entity other_ball = registry.create();
    const ashiato::Entity runner = registry.create();
    registry.add<Stats>(runner, Stats{1.5f, true, 7, 4000000000U, -9000000000LL, 18000000000000000000ULL, 0.25});
    registry.add_tag(runner, marked);
    const ashiato::Entity gone = registry.create();
    registry.destroy(gone);
    const ashiato::Entity reused = registry.create();
    registry.add<Position>(reused, Position{-1, 2147483647});
    registry.job<Position>(0).name("move").each([](ashiato::Entity, Position&) {});

    ashiato::DebugServerOptions options;
    options.enabled = true;
    options.max_request_bytes = 4096;
    ashiato::DebugServer server(registry, "client 1", options);
    if (!server.enabled()) {
        std::cerr << server.last_error() << "\n";
        return 1;
    }
    registry.add<ashiato::DebugName>(ball, ashiato::DebugName{"ball"});
    registry.add<ashiato::DebugName>(other_ball, ashiato::DebugName{"ball"});
    registry.add<ashiato::DebugName>(runner, ashiato::DebugName{"runner\x7f\xff"});
    registry.clear_all_dirty<Position>();

    std::cout << server.port() << std::endl;
    while (true) {
        server.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
