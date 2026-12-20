# Ashiato in Rattle

A port of the C++ library in this repository to [Rattle](https://github.com/anthropics/rattle). Building a crate proves that it is memory safe and that it does what its contracts say. To see what that is, read the contracts in its `src/` and the definitions in its `specs/`.

| Crate | Contents | What is proved, in short |
|---|---|---|
| `bit_buffer` | Bit-level serialization | Reads give back the bits that were written |
| `codec` | How a component's values are quantized and serialized | For any type whose author proves the codec laws, reading gives back each value as its quantizer rounds it |
| `codec/example` | A codec that rounds heights to steps and sends differences from a baseline | Its laws, and so that any value arrives as it was rounded, whatever baseline each side has |
| `persist` | A snapshot's frame, name table and body (entities, free list, each component's rows and removals), bit for bit as C++ writes them | Reading gives back exactly what was written, and succeeds only on a frame of the expected kind, a table whose names are distinct and non-empty, and a body whose parts would be written as they are read; writing refuses exactly the bodies that wouldn't read back |
| `snapshot` | A registry captured as a full snapshot's body and restored from one. Serializers (`Typed`: a key and a codec; `Singleton`: a singleton key and a codec) of any mix of types are given as nested pairs, `(a, (b, ()))`, and each component's values are saved and loaded by the first one for it | The body is exactly the registry: its entity slots rebuild the entity store, its names and storages are its components in index order, and each storage holds every member's row (index, dirty flag, the codec's bits) and every recorded removal with C++'s flags. Restoring rebuilds the entities exactly, refuses unknown or repeated names and flags C++ wouldn't write, and gives a registry that is the schema emptied, then each storage installed into the component of its name (to the saved rows, removals and decoded values), with every other component as it was. A delta capture holds exactly each changed component's dirty rows and removals, renumbered in index order, with values saved against a baseline's (looked up by entity index, as C++ does), and the entities only if they differ from the previous body's; a test reads a C++-written snapshot and writes it back to the same bytes |
| `parallel` | Splitting work on a slice between threads | Each item gets exactly one call of the work, whatever the number of threads, so what is proved of one call holds for the whole run |
| `storage` | Entity handles, and dense component storage that tracks changes | Handles live and die as they should, the index freed last is reused first, and a column is a map from entity index to value |
| `groups` | Owned groups, which keep the entities that several sets share at their fronts | The shared entities are exactly the front of each set, in one order |
| `erased` | Columns of any component type behind one interface, for components registered at run time | A typed handle reads and writes its column at the type it was made with, without copies |
| `registry` | Entities, components (typed, tags, singletons) and their change tracking, over `storage` and `erased` | Every member of a component is alive, names are unique, a key reads its component at one type, and each operation changes only what it says |
| `schedule` | Which jobs may run at once, and how their entities are split between threads | Conflicting jobs run in order, in different stages |

## Building

You need x86-64 Linux with AVX2, Bazelisk installed as `bazel`, and a checkout of Rattle at commit `3237c1496bb7566637d2bacf51c67d8c984d4e56` with its compiler at `rattle/build/rattle`. Bootstrapping that compiler takes hours. The result is reproducible, and its SHA-256 is `f33002fbf311d44a0c1d4df229dbcbed5bdb06e401a992fb12f615fdc35747e0`.

Name the checkout's `rattle` folder in `user.bazelrc`, which Git ignores:

```
common --override_module=rattle=/path/to/checkout/rattle
```

If the checkout is under `/tmp`, also add `build --sandbox_add_mount_pair=/path/to/checkout`, since Bazel's sandbox has its own `/tmp`.

Then prove and test everything from this folder. The first build also proves Rattle's standard library.

```sh
bazel test //...
```
