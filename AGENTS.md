# Working in this repository

The library is the Rattle crates in `rattle/`; see `rattle/README.md` for how to build them. `tools/debugger` is the
C++ Dear ImGui debugger, built with CMake from the repository's root.

## Proofs and tests

- `cd rattle && bazel test //...` proves every crate and runs every test. A change is done only when that passes.
- Answer unproved goals in a crate's `proofs/`, and loop invariants in its `proofs/Invariants.antt`.
- To check that a contract has teeth, plant a bug in a copy of the tree, built with its own `--output_base`, and
  confirm the build refuses it. A failure on a proof goal is a real catch. A missing name in a proof is only
  structural.
- Never run two Bazel builds against the same output base at once.

## Dirty flags

A delta snapshot has only what is marked as dirty, so a write that marks nothing leaves clients with an old value, silently,
until a full snapshot. Each method that writes is proved to mark what it writes, but no contract says that every write is through
one of them.

- In `registry`, anything that gives out a `&mut` of a component's value must mark it first. `Component::lend` gives the raw
  values, so look at each of its callers. Today a lent value is written only through `Write::write_at`, `Write::write` and
  `Run::write_at`, in `registry/src/view.rt`.
- A new way to write needs all three: a contract that says that it marks, a planted bug that shows that the contract has teeth,
  and a use in `stress`, which compares clients with a plain model.
- Clear dirty flags only in `DirtyFrames::broadcast`, or right after a snapshot is taken.
- Components that are sent mustn't change through a shared reference, as an atomic or a `Mutex` can: nothing marks that.

## Parity with the C++ reference

The C++ reference library is at commit `d5cca47` of this repository's history. The differential test (`rattle/difftest`) and the
debug server comparison (`rattle/debug_server/cpp`) build it from `d5cca47`, as their first lines say. Run the differential
test in all three modes after changing registry or snapshot behaviour.

The two agree on what a registry holds, not on a snapshot's bytes: since version 2 of the format, a delta has only the entity
slots that changed, so neither library can read the other's snapshots.

## Benchmarks

Build the Rattle benchmark binary:

```bash
cd rattle && bazel build //bench:basic_operations_benchmark
```

Run one case by its exact name:

```bash
rattle/bazel-bin/bench/basic_operations_benchmark BM_Snapshot/16384
```

- Run benchmark cases serially, on an idle machine. Never overlap long benchmark jobs when collecting numbers.
- Compare the same benchmark names only, and prefer fresh before and after runs on the same machine state over
  historical numbers.
- If a number looks extreme, rerun that exact case in isolation before treating it as real.
- Record the command used in any summary, and say when a run was only a smoke test.
- To compare with C++, build its `basic_operations_benchmark` from `d5cca47` with `RelWithDebInfo`. Rattle's snapshot
  cases also encode the values, so they compare with C++'s persistent write, not with `create_snapshot`.
