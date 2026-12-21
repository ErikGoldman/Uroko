// Prints the delta snapshot that `a_cpp_delta_reads_and_writes_back_to_the_same_bytes` holds, as hex.
// The C++ library was deleted after commit d5cca47, which has the fixes that `main` lacks, so build against it, from
// the repository's root:
//     git worktree add ../ashiato-cpp d5cca47 && cmake -S ../ashiato-cpp -B ../ashiato-cpp/build && cmake --build ../ashiato-cpp/build --target ashiato
//     c++ -std=c++17 -I../ashiato-cpp/include rattle/persist/cpp/delta_snapshot.cpp ../ashiato-cpp/build/libashiato.a -lpthread
#include <ashiato/ashiato.hpp>
#include <cstdint>
#include <cstdio>
#include <sstream>

struct Height {
    std::uint32_t value;
};

struct Flag {};

// The C++ twin of Rattle's `codec_example::Steps` with a size of 10: whole steps, and one bit for a value whose step
// is the baseline's.
struct Steps {
    using Quantized = std::uint32_t;

    static void quantize(const Height& height, Quantized& out) {
        out = height.value / 10U;
    }

    static Height dequantize(const Quantized& count) {
        return Height{count * 10U};
    }

    static void serialize(const Quantized* baseline, const Quantized& count, ashiato::BitBuffer& out,
                          ashiato::ComponentSerializationContext&) {
        if (baseline != nullptr) {
            const bool same = *baseline == count;
            out.write_bool(same);
            if (same) {
                return;
            }
        }
        out.write_unsigned_bits(count, 32U);
    }

    static bool deserialize(ashiato::BitBuffer& in, const Quantized* baseline, Quantized& out,
                            ashiato::ComponentSerializationContext&) {
        if (baseline != nullptr && in.read_bool()) {
            out = *baseline;
            return true;
        }
        out = static_cast<Quantized>(in.read_unsigned_bits(32U));
        return true;
    }
};

int main() {
    ashiato::ComponentSerializationRegistry serialization;
    ashiato::Registry registry;
    serialization.register_component<Height, Steps>(registry, "height");
    registry.register_component<Flag>("flag");
    const ashiato::Entity first = registry.create();
    const ashiato::Entity second = registry.create();
    registry.add<Height>(first, Height{50U});
    registry.add<Height>(second, Height{70U});
    registry.add<Flag>(first);
    registry.clear_all_dirty<Height>();
    registry.clear_all_dirty<Flag>();
    const ashiato::Registry::Snapshot full = registry.create_snapshot();

    registry.write<Height>(first).value = 55U;
    registry.write<Height>(second).value = 90U;
    registry.remove<Flag>(first);
    registry.create();

    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    ashiato::write_persistent_delta_snapshot(stream, registry.create_delta_snapshot(full), full, serialization);
    for (unsigned char byte : stream.str()) {
        std::printf("%02x", byte);
    }
    std::printf("\n");
}
