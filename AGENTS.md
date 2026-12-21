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

## Parity with the C++ reference

The C++ reference library is at commit `d5cca47` of this repository's history. The differential test (`rattle/difftest`), the
debug server comparison (`rattle/debug_server/cpp`) and the snapshot fixtures (`rattle/persist/cpp`) build it from
`d5cca47`, as their first lines say. Run the differential test in all three modes after changing registry or
snapshot behaviour.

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
