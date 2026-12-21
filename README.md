# Ashiato ECS

A sparse-set entity component system, written in [Rattle](https://github.com/anthropics/rattle) and formally proved:
building it proves that it is memory safe and that it does what its contracts say. The library, how to build it and
what each crate proves are in [`rattle/README.md`](rattle/README.md).

This was a C++17 library. The C++ is on `main`; on this branch it was replaced, and the last commit that has it is
`d5cca47`, which also has fixes that `main` lacks. Tools that compare the two libraries, in `rattle/difftest`,
`rattle/debug_server/cpp` and `rattle/persist/cpp`, build the C++ from that commit.

## The debugger

`tools/debugger` is a Dear ImGui debugger, in C++, that talks to the debug server of `rattle/debug_server` over
HTTP. It doesn't link the library. To build it and its tests:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

It needs OpenGL and X11 development headers. CMake fetches GLFW, Dear ImGui, nlohmann/json and Catch2.
