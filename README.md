# Uroko

A sparse-set entity component system written in [Rattle](https://github.com/anthropics/rattle) and formally
verified.

- **Proved, not just tested.** Building the library checks a machine proof that every crate but the C bridge is
  memory safe and meets its contracts for every input. For example: a component's column holds exactly the values
  written for its live members, a job changes only the components it declared unless you give it the whole registry,
  and rewinding to a frame gives back exactly the registry that was recorded.
- **Rewind, replay and save.** A `History` keeps the last frames of the world in memory, up to a size or for a time. Stop,
  go back to any of them, and run on from there to look into a bug. Save the frames as a file to look into it elsewhere.
  Frames share the blocks of data that stayed the same, so a frame costs about what changed in it.
- **Change tracking.** Every component tracks which values changed and which entities lost it, for replication and netcode.
  Each write is proved to mark what it writes.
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

To rewind, record the world into a `History` once a frame. It needs the key of each component that holds values, and each
value's type has to be `Recorded`, which says what it is made of. Numbers, `bool`, `Entity`, `String`, and pairs, `Option`s and
`Vec`s of them already are:

```rust
let recorded = (position.clone(), (velocity.clone(), (health.clone(), ())));
let mut history = History::new(recorded.clone(), Limit::Time(60));

// ... once a frame:
history.record(&world, tick).unwrap();

// Go back to the frame at place 2 (the oldest is at 0), and run on from there.
history.rewind(&mut world, 2).unwrap();
history.forget_after(2);

// Save the frames, and load them in a program whose registry has the same components, registered in the same order.
let file = history.save(&world).unwrap();
let loaded = History::load(recorded, Limit::Time(60), &elsewhere, file).unwrap();
loaded.rewind(&mut elsewhere, 3).unwrap();
```

- **The limit** is a size, `Limit::Bytes`, or a time, `Limit::Time`, in whatever unit you record times in. The oldest frames
  over it are forgotten, but never the newest.
- **A frame has all that the registry holds**: entities, free indices, values, tags, singletons, dirty flags, removals and
  waiting events. It doesn't have what your game keeps elsewhere. To run frames again and get the same ones, also keep the
  inputs, time steps and random seeds that they had.
- **Register components before you record.** Once one is registered or unregistered, `rewind` refuses the frames from
  before that. A component that no key was given for is an error when you record, not a gap in the frame.
- **What it costs:** a frame of 16,384 entities with eight `u64`s each takes about 0.1 ms to record, 0.2 ms if entities and components
  came and went, and 0.5 ms to rewind to. Changing 2,048 scattered values a frame, 60 frames are 17 MB, where 60 copies would be 63 MB
  of values alone. (`BM_HistoryRecordDirtyValues/16384` and the other `BM_History` cases, best of three on a busy machine.)
- **A file is for the build that saved it.** It has the components' names but not their types, so load it with the same recorders.

### Change tracking

`registry.is_dirty(id, entity)` says whether a value changed, and `registry.removals(id)` which entities lost it, since they were
last cleared. To send the changes somewhere, subscribe a listener to a `DirtyFrames`: `broadcast(&mut world)`, once a frame, shows every
listener the world and then clears the changes. A value is marked as changed when it is lent as `&mut`. So a component that can change through a shared
reference, such as one with an `AtomicU32` or a `Mutex` in it, can change without a mark. If you rely on the marks, write to
components only through `&mut`.

### Proving your own code

The example is proved the same way the library is, and it shows what that takes:

- **A recorded type proves its laws.** `impl Recorded for Vec2` says that a `Vec2` is made of its two coordinates. Leaving one out,
  or swapping them on the way back, is refused by the build.
- **What the contracts don't promise is checked at run time.** With a structural job or waiting events, `run_jobs`
  doesn't promise which components exist afterwards, since a job or a handler may unregister one. So the example
  checks `owns` before it uses a key again. In the other registry, the first one's keys hold because both registered
  the same components in the same order, which the example also checks.
- **The tactic does the rest.** The registrations' `let … else` hands the tactic the facts it needs, so
  `watch`, `add`, the jobs and the history need no written proofs.

## Architecture

The crates are in [`rattle/`](rattle). Each depends only on the ones it lists:

| Layer | Crate | What it holds | Depends on |
|---|---|---|---|
| Storage | `storage` | Entity handles (index and version) and their store, and sparse sets with dense columns, dirty flags and removals | — |
| | `erased` | Columns of any type behind one interface, so component types can be registered at run time | — |
| World | `registry` | The `Registry`: entities, typed components, tags and singletons, and keys that read a column at its type, plus `Read` and `Write` views, the event queue, the job records, and restoring what it held | `storage`, `erased` |
| Jobs | `schedule` | Sorts jobs into stages in which no two conflict, and splits a stage's entities between threads | — |
| | `jobs` | `Jobs`: typed jobs, whose access comes from their keys, structural jobs, which get the whole registry and run alone, and the handlers that drain events after each stage | `parallel`, `registry`, `schedule`, `storage` |
| | `parallel` | `Pool`, the trait by which an engine lends its threads, and `Workers`, a pool for programs without one | — |
| | `c_pool` | `CPool`, a `Pool` that an engine in C or C++ implements as a struct of function pointers (`uroko_pool.h`) | `parallel` |
| Serialization | `bit_buffer` | Bit-level reading and writing | — |
| | `history` | `History`: a ring of a registry's last frames, which share what stayed the same, to rewind to, save and load | `bit_buffer`, `erased`, `registry`, `storage` |
| Tools | `debug_server` | HTTP polled without threads, answering the debugger's GraphQL queries; an `Inspect` impl shows and sets a component's fields | `history`, `registry`, `storage` |

Some design choices:

- **The registry doesn't know component types.** Columns are type-erased, and a `Key<T>` is the proof that a
  column holds `T`. So reading through a key is checked once, when the key is made, and then copies nothing.
- **Hooks are events, not callbacks.** A callback inside `add` couldn't be given `&mut Registry`. Instead
  `add` and `remove` queue an event, and `dispatch` gives each event to the handlers once the change is
  finished.
- **Access is part of a job's type.** `Jobs::each` takes a request (reads, writes, lookups, tags) and a body that is
  lent exactly what it asks for. The schedule reads the access from the keys, so a job can't touch what it didn't declare.
- **Recorders are nested pairs, not trait objects.** `(a, (b, ()))` keeps each value's type, and with it its own proofs.
- **Frames share blocks.** A history cuts each list into blocks of 256, and a frame keeps the last one's block where nothing in it
  changed. It compares the values rather than trust the dirty flags, so clearing them can't make a frame wrong.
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
  into runs, one per thread, as C++'s `max_threads` does; its other terms may only read. So does a `Split` body in
  `run_together`. A structural job and the event
  handlers get the whole registry and run alone.

## What is formally proved

Every library crate but `c_pool` is proved when it builds. A crate builds only if its proofs check. Each is proved to
have no undefined behaviour: no out-of-bounds access, use after free or data race. All but `parallel`
are `#![total]`, so each of their functions is also proved to end and never to panic, unless its
`panics_only_if` clause says when it may. Each crate also proves its own contracts:

| Crate | Proved |
|---|---|
| `bit_buffer` | Reads give back the bits that were written. |
| `history` | Rewinding to a frame gives exactly the registry that was recorded there: the same entities and free indices, and each component's members in the same order with their values, dirty flags, removals and waiting events. If `rewind` refuses a frame for having other components, the registry stays as it was. The limit forgets only the oldest frames, only when they are over it, and never the newest. Loading what was saved gives exactly the same frames, floats bit for bit. This is for any types whose author proves the laws of `Recorded`. See the limits below. |
| `storage` | Handles live and die as they should, and the index freed last is reused first. A column maps each entity index to its value. |
| `erased` | A typed handle reads and writes its column at the type it was made with, without copies. |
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
- **What a history can't see:** a value's `Recorded` law covers what its contract says that it is made of. State behind a shared
  reference, or outside the registry, isn't in a frame.
- **Damaged frames:** `rewind` checks a frame while it installs it, since a file can hold anything. If it returns `Damaged`, the
  registry may be left partly restored. A frame that was recorded is proved never to be `Damaged` in the registry that it was
  recorded from. A loaded one is as good as the history that was saved, but nothing is promised of a file that `save` didn't write.
- **Jobs:** a frame doesn't have the jobs, which are code. Rewinding leaves them as they are.
- **The call of a job's body:** in `run_jobs`, a receipt proves that the function it was made with was called. That
  this function is the job's body is proved of each typed job's turn, but not that the turn is the job's.
- **What jobs added to `Jobs` compute:** `Jobs` holds each job behind a `dyn`, which can't say what the job's body
  promises, so `run_jobs` promises which components a stage may change and not the values that its jobs leave there. So that
  a pool changes nothing isn't proved of `run_jobs`. It is of `run_together`, which runs any number of jobs whose types are
  known as one stage: its contract is the same for every pool and for none, so jobs that each have one result for an entity
  and a value leave the same values on all of them (`a_pool_changes_nothing`, `jobs/src/tests/together.rt`). A body that
  shares state with others, such as an atomic counter, may leave what its contract allows, which can differ from run
  to run. A job that `run_together` splits across threads (`Split`) is proved to do what one thread does. `each_split` cuts
  and walks with the same code, but adds its job to `Jobs`, so there it promises only what `run_jobs` does.
- **Termination:** functions marked `#[partial]` may panic or fail to end. Event handlers that keep causing events
  are one case: nothing bounds them.
- **Correct contracts:** a proof shows that the code meets its contract, not that the contract is what you
  wanted. Read the contracts that you rely on.

To check that a contract has teeth, plant a bug in a copy of the tree and confirm that the build refuses it. The
contracts above were checked that way.

## Benchmarks

ns for each entity, with 65,536 entities and components of one `i64`. Lower is better:

| Benchmark | Uroko | [EnTT](https://github.com/skypjack/entt) 4.0.0 | [Flecs](https://github.com/SanderMertens/flecs) 4.2.0 | [Bevy ECS](https://github.com/bevyengine/bevy/tree/main/crates/bevy_ecs) 0.20.1 | [hecs](https://github.com/Ralith/hecs) 0.11.4 |
|---|---|---|---|---|---|
| Create and destroy an entity | **4.67** | 8.42 | 15.13 | 17.38 | 8.83 |
| Add and remove a component | **10.29** | 12.90 | 40.28 | 41.21 | 19.26 |
| Read one component | **0.03** | 0.22 | 0.09 | **0.03** | **0.03** |
| Read two components | 0.58 | 0.89 | 0.10 | **0.08** | **0.08** |
| Read eight components | 3.62 | 13.13 | **0.45** | 0.79 | 0.75 |
| Read two, where a tenth have both | 0.69 | 0.96 | 0.10 | **0.06** | **0.06** |
| Write one component | 0.19 | 0.24 | 0.06 | 0.07 | **0.05** |

Uroko and EnTT keep each component in a sparse set, so changing what an entity has is cheap. The others keep entities with the same
components together, so walking them is cheaper. Uroko's and Bevy's writes also mark each value as changed.

Components that are declared an owned group (`declare_owned_group`) are read at the walk's position, with no lookup. Reading two then
takes 0.09, and eight 1.22. The table's components are in no group.

These are the best of 12 runs, taken in turns, on one core of a Ryzen 9 9950X under WSL2, while other programs used some of the other
cores. The medians were at most a fifth higher. Each library walks with its own call for each entity, EnTT without its groups, and all
are built with full optimization for AVX2. [`rattle/bench/compare`](rattle/bench/compare) has the programs, and `compare.py`
there says how to build and run them.

Uroko's cases are in [`rattle/bench`](rattle/bench). Build them and run one by its exact name:

```sh
cd rattle
bazel build //bench:basic_operations_benchmark
bazel-bin/bench/basic_operations_benchmark BM_IterateTwoComponentsView/65536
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
- **A differential test** (`rattle/difftest`). It runs seeded random sequences of registry operations
  and rewinds, and compares the result with a C++ reference implementation.
- **A stress test** (`rattle/stress`). It plays random games, with jobs, handlers and views, against a plain model. It rewinds to random
  frames, runs them again, and checks that it gets the same ones, byte for byte.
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
