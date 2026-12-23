# Uroko

A sparse-set entity component system written in [Rattle](https://github.com/anthropics/rattle) and formally
verified.

- **Proved, not just tested.** Building the library checks a machine proof that every crate but the C bridge is
  memory safe and meets its contracts for every input. For example: a component's column holds exactly the values
  written for its live members, a job changes only the components it declared unless you give it the whole registry,
  and a restored registry is a copy of the one that was captured.
- **First-class deltas.** Every component tracks which values changed and which entities lost it. `capture_delta`
  writes only those changes since a baseline, and `apply_delta` brings a copy up to date, which suits replication
  and netcode. A delta is proved to hold exactly the changes, and applying one to a copy that lags behind is proved
  to bring it up to date.
- **Snapshots for rewind and saving.** A snapshot of the whole world is one call, and so is restoring it into a
  registry with the same components. That gives rewind, replays, save games and state sent between processes
  without any serialization code of your own beyond a codec per component.
- **Automatic multithreading.** Add your jobs and `run_jobs` runs the ones that don't conflict at once, on your
  engine's thread pool. You never write a lock or declare what a job touches, because:
  - *A job's access can't be wrong.* It is derived from the keys that the job's views are made from, and the views
    are all of the world that the job's body is given.
  - *Conflicting jobs never overlap.* The schedule is proved to put two jobs that write the same component in
    different stages, in the order that they were added.
  - *Jobs that do overlap share nothing.* Each component is lent to at most one job of a stage, which the compiler's
    borrow and `Send` checks enforce, and a stage is proved to change no component that its jobs didn't declare.
  - *No job is skipped.* `run_jobs` is proved to return a receipt for each job, which is made where the job's
    body is called.
- **Quantizing codecs with baselines.** A codec may round values, for example positions to centimetres, and send
  them as differences from a baseline. The codec laws prove that each value arrives as it was rounded, whatever
  baseline each side holds.
- **Components registered at run time, still typed.** Columns are type-erased, so a plugin can add component
  types that the library never saw. A typed key reads its column at its type without copies.
- **Lifecycle hooks as events.** Adds and removes on a watched component queue events. Handlers drain them after
  each stage, with the whole registry in hand instead of a half-finished change.
- **A live debugger.** A built-in debug server lets a Dear ImGui debugger browse a running world's entities,
  components and jobs over HTTP, and edit their values.

## Usage

[`rattle/example/src/main.rt`](rattle/example/src/main.rt) is a complete program, proved like the library. Run it
with `cd rattle && bazel run //example`. These are its main steps:

```rust
// Component types are registered before the first tick. A key reads and writes its column at one type.
let mut world = Registry::new();
let Ok(position) = world.register::<Vec2>("Position") else { panic!("Position is taken") };
let Ok(velocity) = world.register::<Vec2>("Velocity") else { panic!("Velocity is taken") };
let Ok(health) = world.register::<u32>("Health") else { panic!("Health is taken") };
// Lifecycle hooks are a queue of events: a watched component's adds and removes wait for the handlers.
world.watch(health.id());
let frozen = world.register_tag("Frozen").unwrap();
let dead = world.register_tag("Dead").unwrap();

let ball = world.create();
let _ = world.add(&position, ball, Vec2 { x: 0, y: 10 });
let _ = world.add(&velocity, ball, Vec2 { x: 2, y: 1 });
let _ = world.add(&health, ball, 3);

// A job's access is derived from its request, so the schedule knows which jobs may run together. This one moves
// each entity that has both components and isn't frozen, and is lent only the components that it names.
let mut jobs = Jobs::new();
let moving = (write(&position), (read(&velocity), (without(frozen), ())));
let _ = jobs.each(&mut world, "integrate", moving, |_, Entry((position, (velocity, ((), ()))))| {
    position.x = position.x.saturating_add(velocity.x);
    position.y = position.y.saturating_add(velocity.y);
});

// Handlers drain the events when the jobs start and after each stage, with the whole registry.
let mut handlers = Handlers::new();
let _ = handlers.add(health.id(), Mourner { dead });

// Jobs run on the calling thread. To use more, start from `Jobs::sharing_from` and give `run_jobs` a pool: the
// engine's own threads, if it implements `Pool`, or else `Workers`.
for _tick in 0..3 {
    let _ = jobs.run_jobs(&mut world, &mut handlers, &CallingThread);
}
```

A request is a list of terms, written as nested pairs: `read` and `write` a component, `optional(...)` for one that
an entity may lack, `with` and `without` a tag, `singleton` for a singleton's value, and `lookup(...)` for a whole
column, to reach other entities. Its body is called for each entity that the request keeps, with an item of the same
shape, as C++'s `view<const Velocity, Position>().each(...)` is. `world.view(&request)` gives the same walk outside a
job.

To send a snapshot, give a serializer for each component that holds values, write the snapshot to bits, and
restore it into a registry that has the same components:

```rust
let serializers = (
    Typed { key: position.clone(), codec: Vec2Codec },
    (Typed { key: velocity.clone(), codec: Vec2Codec }, (Typed { key: health.clone(), codec: Raw32 }, ())),
);
let mut bits = BitBuffer::new();
write_body(&capture(&world, &serializers, &Selection::every(), 1).unwrap(), &mut bits).unwrap();

let mut schema = Registry::new();
let _ = schema.register_like("Position", &position).unwrap();
// ... and the other components ...
let copy = restore(schema, read_body(&mut bits).unwrap(), &serializers).unwrap();
```

To keep a copy up to date over a network, subscribe a `DirtySnapshotTracker` to a `DirtyFrames` on the server and give what it
writes to a `SnapshotReceiver` on the client. `frames.broadcast(&mut world)`, once a frame, writes a full snapshot every so
many frames and deltas between, and clears the dirty flags. `receiver.receive(body)` takes each body as it arrives, and
`receiver.current()` is the copy:

- A frame that is late or arrives twice is refused as `Stale`, and a delta after a lost one as `Missed`. Neither changes the copy.
- After a lost frame the client waits for the next full snapshot, or for the lost frame if it is only late.
- A tracker counts its frames from 1, so a new tracker needs a new receiver.

`capture_delta` and `apply_delta` are what these are made of. If you use them yourself, clear the sender's dirty flags right
after each snapshot and at no other time, since a delta holds everything that changed since they were last cleared.

A delta has only the values that are marked as dirty, and a value is marked when it is lent as `&mut`. So a component that can
change through a shared reference, such as one with an `AtomicU32` or a `Mutex` in it, can change without being sent. Don't send
such components, or write to them only through `&mut`.

### Proving your own code

The example is proved the same way the library is, and it shows what that takes:

- **A codec proves its laws.** `Vec2Codec` states what it writes (`specs/Lib.antt`: the two coordinates' 32 bits
  each), and `proofs/Codec.antt` proves that it writes exactly that and reads it back. Writing `y` first, reading
  31 bits, or reading `x` twice is each refused by the build.
- **A loop states what it keeps.** `proofs/Invariants.antt` says that writing a position never changes which
  entities the view has, which is what keeps `integrate`'s indexing in bounds.
- **What the contracts don't promise is checked at run time.** With a structural job or waiting events, `run_jobs`
  doesn't promise which components exist afterwards, since a job or a handler may unregister one. So the example
  checks `owns` before it uses a key again. In the restored copy, the sender's keys hold because both sides registered
  the same components in the same order, which the example also checks.
- **The tactic does the rest.** The registrations' `let … else` hands the tactic the facts it needs, so
  `watch`, `add`, the jobs and the snapshot calls need no written proofs.

## Architecture

The crates are in [`rattle/`](rattle). Each depends only on the ones it lists:

| Layer | Crate | What it holds | Depends on |
|---|---|---|---|
| Storage | `storage` | Entity handles (index and version) and their store, and sparse sets with dense columns, dirty flags and removals | — |
| | `erased` | Columns of any type behind one interface, so component types can be registered at run time | — |
| | `groups` | Owned groups, which keep the entities that several sets share at the front of each | `storage` |
| World | `registry` | The `Registry`: entities, typed components, tags and singletons, and keys that read a column at its type, plus `Read` and `Write` views, the event queue, the job records, and restoring and merging rows | `storage`, `erased` |
| Jobs | `schedule` | Sorts jobs into stages in which no two conflict, and splits a stage's entities between threads | — |
| | `jobs` | `Jobs`: typed jobs, whose access comes from their keys, structural jobs, which get the whole registry and run alone, and the handlers that drain events after each stage | `parallel`, `registry`, `schedule`, `storage` |
| | `parallel` | `Pool`, the trait by which an engine lends its threads, and `Workers`, a pool for programs without one | — |
| | `c_pool` | `CPool`, a `Pool` that an engine in C or C++ implements as a struct of function pointers (`uroko_pool.h`) | `parallel` |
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
- **Access is part of a job's type.** `Jobs::each` takes a request (reads, writes, lookups, tags) and a body that is
  lent exactly what it asks for. The schedule reads the access from the keys, so a job can't touch what it didn't declare.
- **Serializers are nested pairs, not trait objects.** `(a, (b, ()))` keeps each codec's type, and with it
  each codec's own proofs.
- **Views are taken before any job runs.** `run_jobs` walks the components once on the calling thread and gives
  each job of the stage its views. Only the views and the bodies go to other threads, so running needs no lock, and
  component types have to be `Send`.
- **The threads are the engine's.** `run_jobs` takes a `Pool`, whose one required method, `spawn`, is given a task to
  run on some thread. `run_jobs` starts no threads, and returns from a stage only when all its tasks have run. The
  calling thread runs one of them. If the pool's own threads call `run_jobs`, implement `run_one` as well, so that
  they can run waiting tasks instead of waiting for each other.
- **The engine can be in Rattle or C++.** An engine in C++ fills in the `UrokoPool` of
  [`uroko_pool.h`](rattle/c_pool/uroko_pool.h) and links your game's Rattle code as a library.
  [`c_pool/example`](rattle/c_pool/example) is a small one with its own threads. Components and jobs are still written
  in Rattle: there is no C++ API to the registry. The library builds for x86-64 Linux only.
- **Threads are opt-in.** `Jobs::new` runs every job on the calling thread, whatever pool `run_jobs` is given.
  `Jobs::sharing_from(n)` runs a stage on the pool if its jobs are lent at least `n` values, so with 0 it always does.
  Waking threads takes longer than a small stage's work: for the simplest jobs, a pool of 7 threads paid off between
  131,072 and 262,144 values on WSL2. Jobs that do more with each value gain sooner, so measure yours.
- **A job is split between threads only if it writes what it walks.** `each_split` cuts the written component's values
  into runs, one per thread, as C++'s `max_threads` does; its other terms may only read. A structural job and the event
  handlers get the whole registry and run alone.

## What is formally proved

Every library crate but `c_pool` is proved when it builds. A crate builds only if its proofs check. Each is proved to
have no undefined behaviour: no out-of-bounds access, use after free or data race. All but `parallel`
are `#![total]`, so each of their functions is also proved to end and never to panic, unless its
`panics_only_if` clause says when it may. Each crate also proves its own contracts:

| Crate | Proved |
|---|---|
| `bit_buffer` | Reads give back the bits that were written. |
| `codec` | Reading gives back each value as its quantizer rounds it, for any codec whose author proves the codec laws, whatever baseline each side has. |
| `persist` | Reading gives back exactly what was written. It succeeds only on well-formed input: a frame of the expected kind, distinct non-empty names, and a body whose parts would be written as they are read. Writing refuses exactly the bodies that wouldn't read back. |
| `snapshot` | A capture is exactly the registry: its entity slots, its components in index order, and each component's member rows, dirty flags, encoded values and removals. Restoring rebuilds the entities exactly and installs exactly the rows, decoded values and removals that the snapshot holds, or refuses, for reasons it names: an unknown or repeated name, a bad flag, or a destroyed component or job. So a registry restored from a snapshot is a copy of the captured one, with each value as its codec rounds it. A delta holds exactly the dirty rows and removals since the baseline and the entity slots that changed since they were last sent, and applying it merges them as adds and removes would, which brings a registry that lags behind its sender up to date. Whatever the network loses, repeats or reorders, a client's copy has what the server had at the turn of the last frame that it took. It can't refuse a later turn's frame that is a full snapshot, or a delta of just the state that it has. See the limits below. |
| `storage` | Handles live and die as they should, and the index freed last is reused first. A column maps each entity index to its value. |
| `erased` | A typed handle reads and writes its column at the type it was made with, without copies. |
| `groups` | The entities that a group's sets share are exactly the front of each set, in one order. |
| `registry` | Every member of a component is alive, names are unique, and a key reads its component at one type. Each operation changes only what its contract says, including which events it records, and an edit of one entity leaves which others have a component, and their change flags, as they were. A view gets to exactly the entities that its request keeps, each once, and changes only the components that its request writes. Jobs and the holder of singletons can't be destroyed. |
| `schedule` | Conflicting jobs run in order, in different stages. |
| `jobs` | A typed job changes only the components that its keys name, and two jobs that don't conflict give the same registry in either order. A structural job changes only the components that its request writes and those that it declared, and with `Reach::Current` edits the declared ones only on the entities that it runs for. If no job is given the whole registry and no event reaches a handler, `run_jobs` changes no component that no job declared, whatever the pool. If it returns, it gives a receipt for each job, made where that job's body is called, and reports what it did: a dispatch, then each stage of a valid schedule, with a dispatch after each stage that had a structural job. Each dispatch gives every event, in rounds until none are left, to each handler for its component. Whichever pool runs jobs of known types at once, or none, each body is called with what the registry had before and what the body's own calls left since, and the registry then has what they all left. So if each sets a component's values by a function, every entity's new value is one that the function's contract allows for its old one (`run_together`, `map_both`); see the limits below. |
| `parallel` | Tasks that borrow can be given to any `Pool`, even one that loses or delays them, with no undefined behaviour. `run_all` returns only if every task ran, with what each task gave, in the tasks' order: the same contract as `run_in_order`, which uses no pool. It panics if the pool loses a task's result, and hangs if the pool keeps a task forever. |
| `debug_server` | A string that it writes reads back as the same bytes. A request is cut off when it would pass the size limit, and its body lies within what was read. Each entity, component, tag and singleton that it lists is alive and is what it is listed as. |

[`rattle/README.md`](rattle/README.md) gives each crate's contracts in full. The contracts themselves are in each
crate's `src/`, and the definitions they use are in its `specs/`.

**What the proofs rely on, and what they leave out:**

- **The trusted base:** the Rattle compiler's front end, its standard library's foreign calls and the operating
  system. Rattle's backend carries the proofs down to the executable. A proved program can still abort when it
  runs out of stack or heap.
- **Not proved, only tested:**
  - the benchmarks, the differential test driver and the random runs of `stress`, which cover much of what is left out below;
  - `c_pool`, which trusts the engine to run each task exactly once, and any program that a C++ engine hosts;
  - what the operating system's sockets do for the debug server;
  - the ImGui debugger in C++.
- **Values that a codec rounds:** a restored registry's values are the captured ones as their codec rounds them, so
  they are the same only if the codec is exact.
- **A server and its clients:** the theorem is about `connected` (`snapshot/src/tests/serving.rt`), which runs
  `DirtyFrames::broadcast`, `DirtySnapshotTracker` and `SnapshotReceiver` as a game does. Between two frames the server may
  create, destroy, add, write, remove, tag, set singletons, and write through a view or `run_together`. It leaves out writes
  through `lookup(write(..))`, and those of the jobs in a `Jobs`. It assumes that:
  - no component is registered or unregistered in between, and no entity index has its versions wrap round, which takes
    2^32 - 1 destroys of it;
  - the client has one tracker's frames, fewer than 2^64 of them;
  - no component's values change through a shared reference, as an atomic's can. A proof can't see such a change.
- **What a client must take:** that is proved if each schema has a component of the same name and kind for each that is saved,
  has no jobs, and has no entity of its own that is dead on the server. A frame can still be refused with `WrongSerializer`,
  if a serializer's key isn't a clone of its registry's: keys are recognized by address, which no contract speaks of. Like
  any call, `receive` may also panic if memory runs out.
- **The call of a job's body:** in `run_jobs`, a receipt proves that the function it was made with was called. That
  this function is the job's body is proved of each typed job's turn, but not that the turn is the job's.
- **What jobs added to `Jobs` compute:** `Jobs` holds each job behind a `dyn`, which can't say what the job's body
  promises, so `run_jobs` promises which components a stage may change and not the values that its jobs leave there. So that
  a pool changes nothing isn't proved of `run_jobs`. It is of `run_together`, which runs any number of jobs whose types are
  known as one stage: its contract is the same for every pool and for none, so jobs that each have one result for an entity
  and a value leave the same values on all of them (`a_pool_changes_nothing`, `jobs/src/tests/together.rt`). A body that
  shares state with others, such as an atomic counter, may leave what its contract allows, which can differ from run
  to run. Bodies split by `each_split` are outside this proof.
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
- **Byte-for-byte checks of the snapshot format**, so that it can't change unnoticed.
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
