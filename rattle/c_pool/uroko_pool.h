/* Lends an engine's threads to Uroko. `CPool` in src/lib.rt is the same struct. */
#ifndef UROKO_POOL_H
#define UROKO_POOL_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct UrokoPool {
    /* What the functions below are given. */
    void *context;

    /* Has some thread call run(task), now or later. It must be called exactly once, and whoever spawned the task waits
     * for that. */
    void (*spawn)(void *context, void (*run)(void *task), void *task);

    /* Runs one waiting task on this thread, or gives false if none waits. It may be null, unless the pool's own threads
     * call into Uroko: they could then all wait for tasks that none of them is free to run. */
    bool (*run_one)(void *context);
} UrokoPool;

#ifdef __cplusplus
}
#endif

#endif
