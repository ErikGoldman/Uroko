// Prints the full snapshot that `a_cpp_snapshot_reads_and_writes_back_to_the_same_bytes` holds, as hex.
// The C++ library was deleted after commit d5cca47, which has the fixes that `main` lacks, so build against it, from
// the repository's root:
//     git worktree add ../ashiato-cpp d5cca47 && cmake -S ../ashiato-cpp -B ../ashiato-cpp/build && cmake --build ../ashiato-cpp/build --target ashiato
//     c++ -std=c++17 -I../ashiato-cpp/include rattle/persist/cpp/full_snapshot.cpp ../ashiato-cpp/build/libashiato.a -lpthread
#include <ashiato/ashiato.hpp>
#include <cstdint>
#include <cstdio>
#include <sstream>

struct Flag {};

int main() {
    ashiato::ComponentSerializationRegistry serialization;
    ashiato::Registry registry;
    serialization.register_component<std::uint32_t>(registry, "height");
    registry.register_component<Flag>("flag");
    const ashiato::Entity first = registry.create();
    const ashiato::Entity second = registry.create();
    registry.add<std::uint32_t>(first, 5U);
    registry.add<std::uint32_t>(second, 7U);
    registry.add<Flag>(first);
    registry.destroy(second);
    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    ashiato::write_persistent_snapshot(stream, registry.create_snapshot(), serialization);
    for (unsigned char byte : stream.str()) {
        std::printf("%02x", byte);
    }
    std::printf("\n");
}
