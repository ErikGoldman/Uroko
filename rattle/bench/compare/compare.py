#!/usr/bin/env python3
"""Times the same workloads in Uroko, EnTT, Flecs, Bevy ECS and hecs, and prints the README's table.

    compare.py OUT CORE ROUNDS

Each program runs alone on the processor core CORE. The programs take turns, ROUNDS times, and the best time of each case
counts. To see how much the machine disturbs them, the median is printed as well.

The programs are in OUT. To build them, from the repository's root:

    git clone --depth 1 -b v4.0.0 https://github.com/skypjack/entt.git OUT/src/entt
    git clone --depth 1 -b v4.2.0 https://github.com/SanderMertens/flecs.git OUT/src/flecs
    cd rattle/bench/compare
    flags="-O3 -DNDEBUG -march=x86-64-v3"
    g++ -std=c++20 $flags -I OUT/src/entt/single_include entt.cpp -o OUT/entt
    gcc $flags -c OUT/src/flecs/distr/flecs.c -o OUT/flecs.o
    g++ -std=c++20 $flags -I OUT/src/flecs/distr flecs.cpp OUT/flecs.o -lpthread -o OUT/flecs
    RUSTFLAGS="-C target-cpu=x86-64-v3" cargo build --release --manifest-path rust/Cargo.toml --target-dir OUT/target
    cp OUT/target/release/bevy OUT/target/release/hecs OUT
    cd ../.. && bazel build //bench:basic_operations_benchmark && cp bazel-bin/bench/basic_operations_benchmark OUT/uroko
"""
import statistics
import subprocess
import sys

ENTITIES = 65536
SPARSE = (ENTITIES + 9) // 10
LIBRARIES = ["uroko", "entt", "flecs", "bevy", "hecs"]

# The case's name in the other programs, its row, Uroko's case, and how many entities one iteration of that goes over.
CASES = [
    ("create_destroy", "Create and destroy an entity", "BM_AddRemoveEntities/65536", ENTITIES),
    ("add_remove", "Add and remove a component", "BM_AddRemoveComponents/65536", ENTITIES),
    ("iterate_1", "Read one component", "BM_IterateSingleComponentView/65536", ENTITIES),
    ("iterate_2", "Read two components", "BM_IterateTwoComponentsView/65536", ENTITIES),
    ("iterate_8", "Read eight components", "BM_IterateEightComponentsView/65536", ENTITIES),
    ("iterate_sparse", "Read two, where a tenth have both", "BM_IterateSparseTwoComponentView/65536/10", SPARSE),
    # It goes over them four times.
    ("write_1", "Write one component", "BM_RunJobsSingleThread/65536", 4 * ENTITIES),
]


def printed(command, core):
    return subprocess.run(["taskset", "-c", core] + command, capture_output=True, text=True, check=True).stdout


def times_of_uroko(out, core):
    for case, _, name, entities in CASES:
        yield case, float(printed([f"{out}/uroko", name], core).split()[1]) / entities


def times_of(library, out, core):
    if library == "uroko":
        return dict(times_of_uroko(out, core))
    lines = printed([f"{out}/{library}"], core).splitlines()
    return {case: float(time) for case, time in (line.split() for line in lines)}


def print_table(title, pick, times):
    print(f"\n{title}, ns for each entity\n\n| | {' | '.join(LIBRARIES)} |\n|---|{'---|' * len(LIBRARIES)}")
    for case, row, _, _ in CASES:
        cells = (f"{pick([turn[case] for turn in times[library]]):.2f}" for library in LIBRARIES)
        print(f"| {row} | {' | '.join(cells)} |")


def main():
    out, core, rounds = sys.argv[1], sys.argv[2], int(sys.argv[3])
    times = {library: [] for library in LIBRARIES}
    for _ in range(rounds):
        for library in LIBRARIES:
            times[library].append(times_of(library, out, core))
    print_table("Best", min, times)
    print_table("Median", statistics.median, times)


if __name__ == "__main__":
    main()
