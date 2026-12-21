# Uroko

A sparse-set entity component system written in [Rattle](https://github.com/anthropics/rattle) and formally
verified. Building it checks a machine proof that every crate is memory safe and does what its contracts say: a
component's column holds exactly the values that were written for its live members; a job changes only the
components it declared; and a snapshot restores exactly the registry that was captured. Tests can only sample
these properties; the proofs cover every input.

- **Entities and components:** typed components, tags and singletons in sparse sets with dense columns.
  Component types are registered at run time behind one interface, so a plugin can add types the library never
  saw.
- **Change tracking:** each value has a dirty flag, and each component records its removals.
- **Lifecycle events:** you watch a component, then drain the queue of add and remove events. Handlers act on them
  with the whole registry.
- **Jobs:** each job's access is derived from the types of its view. A scheduler groups jobs that don't conflict
  into stages, and jobs are entities of the registry.
- **Snapshots:** full and delta snapshots, with quantizing codecs that can send values as differences from a
  baseline.
- **Debugging:** a debug server that a Dear ImGui debugger browses and edits over HTTP.

## Usage

[`rattle/example/src/main.rt`](rattle/example/src/main.rt) is a complete program. Run it with
`cd rattle && bazel run //example`. These are its main steps:

```rust
// Component types are registered before the first tick. A key reads and writes its column at one type.
let mut world = Registry::new();
let position: Key<Vec2> = world.register("Position").unwrap();
let velocity: Key<Vec2> = world.register("Velocity").unwrap();
let health: Key<u32> = world.register("Health").unwrap();
let frozen = world.register_tag("Frozen").unwrap();
let dead = world.register_tag("Dead").unwrap();

let ball = world.create();
let _ = world.add(&position, ball, Vec2 { x: 0, y: 10 });
let _ = world.add(&velocity, ball, Vec2 { x: 2, y: 1 });
let _ = world.add(&health, ball, 3);

// A job's access is derived from its keys, so the schedule knows which jobs may run together.
let mut jobs = Jobs::new();
if jobs.add_pair(&mut world, "integrate", Job::new((position.clone(), velocity.clone())), integrate).is_err() {
    panic!("position and velocity are different components");
}

// Lifecycle hooks are a queue of events that handlers drain after each stage, with the whole registry.
world.watch(health.id());
let mut handlers = Handlers::new();
let _ = handlers.add(health.id(), Mourner { dead });

for _tick in 0..3 {
    let _ = jobs.run_jobs(&mut world, &mut handlers);
}
```

A job's body is lent only the columns that its keys name, as `Write` views:

```rust
fn integrate(mut positions: Write<Vec2>, velocities: Write<Vec2>) {
    for place in 0..positions.len() {
        let index = positions.index_at(place);
        if let Some(found) = velocities.position_of(index) {
            let velocity = *velocities.value_at(found);
            let position = positions.write_at(place);
            position.x = position.x.saturating_add(velocity.x);
            position.y = position.y.saturating_add(velocity.y);
        }
    }
}
```

To send a snapshot, give a serializer for each component that holds values, write the snapshot to bits, and
restore it into a registry that has the same components:

```rust
let serializers = (
    Typed { key: position.clone(), codec: Vec2Codec },
    (Typed { key: velocity.clone(), codec: Vec2Codec }, (Typed { key: health.clone(), codec: Raw32 }, ())),
);
let mut bits = BitBuffer::new();
write_body(&capture(&world, &serializers, 1).unwrap(), &mut bits).unwrap();

let mut schema = Registry::new();
let _ = schema.register_like("Position", &position).unwrap();
// ... and the other components ...
let copy = restore(schema, read_body(&mut bits).unwrap(), &serializers).unwrap();
```

For later updates, `capture_delta` writes only what changed since a baseline, and `apply_delta` brings the copy up
to date. Clear the sender's dirty flags right after each snapshot and at no other time, since a delta holds
everything that changed since they were last cleared.

## Architecture

The crates are in [`rattle/`](rattle). Each depends only on the ones it lists:

| Layer | Crate | What it holds | Depends on |
|---|---|---|---|
| Storage | `storage` | Entity handles (index and version) and their store, and sparse sets with dense columns, dirty flags and removals | — |
| | `erased` | Columns of any type behind one interface, so component types can be registered at run time | — |
| | `groups` | Owned groups, which keep the entities that several sets share at the front of each | `storage` |
| World | `registry` | The `Registry`: entities, typed components, tags and singletons, and keys that read a column at its type, plus `Read` and `Write` views, the event queue, the job records, and restoring and merging rows | `storage`, `erased` |
| Jobs | `schedule` | Sorts jobs into stages in which no two conflict, and splits a stage's entities between threads | — |
| | `jobs` | `Jobs`: typed jobs, whose access comes from their keys, structural jobs, which get the whole registry and run alone, and the handlers that drain events after each stage | `registry`, `schedule`, `storage` |
| | `parallel` | Splits work on a slice between threads | — |
| Serialization | `bit_buffer` | Bit-level reading and writing | — |
| | `codec` | The `Codec` trait (quantize, then serialize, optionally against a baseline) and its laws, plus `Raw32` and `Raw64` | `bit_buffer` |
| | `persist` | The snapshot format: frame, name table, and body (entities, free list, each component's rows and removals) | `bit_buffer`, `codec`, `storage` |
| | `snapshot` | `capture`, `capture_delta`, `restore` and `apply_delta` between a registry and a body | `persist`, `registry`, `codec` |
| Tools | `debug_server` | HTTP polled without threads, answering the debugger's GraphQL queries; an `Inspect` impl shows and sets a component's fields | `registry`, `snapshot` |

Some design choices:

- **The registry doesn't know component types.** Columns are type-erased, and a `Key<T>` is the proof that a
  column holds `T`. So reading through a key is checked once, when the key is made, and then copies nothing.
- **Hooks are events, not callbacks.** A callback inside `add` couldn't be given `&mut Registry`. Instead
  `add` and `remove` queue an event, and `dispatch` gives each event to the handlers once the change is
  finished.
- **Access is part of a job's type.** `Jobs::add` takes a `Job` of keys and a body that accepts exactly those
  views. The schedule reads the access from the keys, so a job can't touch what it didn't declare, and the
  proof needs no runtime checks.
- **Serializers are nested pairs, not trait objects.** `(a, (b, ()))` keeps each codec's type, and with it
  each codec's own proofs.
- **Jobs run one at a time.** The schedule computes the stages that could run in parallel, but `run_jobs`
  runs them serially for now.

## What is formally proved

Every library crate is proved when it builds. A crate builds only if its proofs check. Every crate is proved to
have no undefined behaviour: no out-of-bounds access, use after free or data race. Every crate except `persist` and
`parallel` is `#![total]`, so each of its functions is also proved to end and never to panic, unless its
`panics_only_if` clause says when it may. Each crate also proves its own contracts:

| Crate | Proved |
|---|---|
| `bit_buffer` | Reads give back the bits that were written. |
| `codec` | Reading gives back each value as its quantizer rounds it, for any codec whose author proves the codec laws, whatever baseline each side has. |
| `persist` | Reading gives back exactly what was written. It succeeds only on well-formed input: a frame of the expected kind, distinct non-empty names, and a body whose parts would be written as they are read. Writing refuses exactly the bodies that wouldn't read back. |
| `snapshot` | A capture is exactly the registry: its entity slots, its components in index order, and each component's member rows, dirty flags, encoded values and removals. Restoring rebuilds that registry exactly, or refuses, for reasons it names: an unknown or repeated name, a bad flag, or a destroyed component or job. A delta holds exactly the dirty rows and removals since the baseline, and applying it merges them as adds and removes would. |
| `storage` | Handles live and die as they should, and the index freed last is reused first. A column maps each entity index to its value. |
| `erased` | A typed handle reads and writes its column at the type it was made with, without copies. |
| `groups` | The entities that a group's sets share are exactly the front of each set, in one order. |
| `registry` | Every member of a component is alive, names are unique, and a key reads its component at one type. Each operation changes only what its contract says, including which events it records. Jobs and the holder of singletons can't be destroyed. |
| `schedule` | Conflicting jobs run in order, in different stages. |
| `jobs` | A typed job changes only the components that its keys name, and two jobs that don't conflict give the same registry in either order. `run_jobs` reports what it did: a dispatch, then each stage of a valid schedule, with a dispatch after each stage that had a structural job. Each dispatch gives every event, in rounds until none are left, to each handler for its component. |
| `parallel` | Each item gets exactly one call of the work, whatever the number of threads. |
| `debug_server` | A string that it writes reads back as the same bytes. A request is cut off when it would pass the size limit, and its body lies within what was read. Each entity, component, tag and singleton that it lists is alive and is what it is listed as. |

[`rattle/README.md`](rattle/README.md) gives each crate's contracts in full. The contracts themselves are in each
crate's `src/`, and the definitions they use are in its `specs/`.

**What the proofs rely on, and what they leave out:**

- **The trusted base:** the Rattle compiler's front end, its standard library's foreign calls and the operating
  system. Rattle's backend carries the proofs down to the executable. A proved program can still abort when it
  runs out of stack or heap.
- **Not proved, only tested:**
  - the usage example, the benchmarks and the differential test driver;
  - what the operating system's sockets do for the debug server;
  - the ImGui debugger in C++.
- **Termination:** functions marked `#[partial]` may panic or fail to end. Event handlers that keep causing events
  are one case: nothing bounds them.
- **Correct contracts:** a proof shows that the code meets its contract, not that the contract is what you
  wanted. Read the contracts that you rely on.

To check that a contract has teeth, plant a bug in a copy of the tree and confirm that the build refuses it. The
contracts above were checked that way.

## Benchmarks

> **Placeholder.** These numbers have not been measured yet. They will come from runs on an idle machine, with the
> same workloads written for each library, at release optimization levels.

ns per entity, 65,536 entities:

| Benchmark | Uroko | [EnTT](https://github.com/skypjack/entt) | [Flecs](https://github.com/SanderMertens/flecs) | [Bevy ECS](https://github.com/bevyengine/bevy/tree/main/crates/bevy_ecs) | [hecs](https://github.com/Ralith/hecs) |
|---|---|---|---|---|---|
| Create and destroy entities | — | — | — | — | — |
| Add and remove a component | — | — | — | — | — |
| Iterate one component | — | — | — | — | — |
| Iterate two components | — | — | — | — | — |
| Iterate eight components | — | — | — | — | — |
| Iterate two sparse components | — | — | — | — | — |
| Run a job over one component | — | — | — | — | — |
| Full snapshot, encoded | — | — | — | — | — |
| Delta snapshot of dirty values | — | — | — | — | — |

Uroko's cases are in [`rattle/bench`](rattle/bench). Build them and run one by its exact name:

```sh
cd rattle
bazel build //bench:basic_operations_benchmark
bazel-bin/bench/basic_operations_benchmark BM_IterateTwoComponents/65536
```

## Building

You need x86-64 Linux with AVX2, Bazelisk installed as `bazel`, and the Rattle compiler.
[`rattle/README.md`](rattle/README.md) says where to get the compiler and how to point the build at it. Then
check every proof and run every test:

```sh
cd rattle
bazel test //...
```

The first build also proves Rattle's standard library, which takes a while.

## Testing

Proofs cover what the contracts state. Tests check the rest:

- **Unit tests** in each crate.
- **A differential test** (`rattle/difftest`). It runs seeded random sequences of registry operations, snapshots
  and deltas, and compares the result with a C++ reference implementation.
- **Byte-for-byte checks of snapshots** against snapshots that the reference wrote.
- **A comparison of the debug server's answers** with the reference's (`rattle/debug_server/cpp`).

## The debugger

`tools/debugger` is a Dear ImGui debugger in C++. It talks to `debug_server` over HTTP:
- it lists entities, components, singletons and jobs;
- it shows which jobs match an entity;
- it edits component values.

It doesn't link the library. To build it and run its tests:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

It needs OpenGL and X11 development headers. CMake fetches GLFW, Dear ImGui, nlohmann/json and Catch2.

To serve a registry, register `DebugName` (an optional name for any entity) and start a server with an inspector
for each component to show. Then poll the server once per tick:

```rust
let names = DebugName::register(&mut world).unwrap();
let mut server = DebugServer::start(names, "my game", Options::new(), inspectors).unwrap();
loop {
    server.poll(&mut world);
    // ... the tick ...
}
```

## License

See [LICENSE.md](LICENSE.md).
