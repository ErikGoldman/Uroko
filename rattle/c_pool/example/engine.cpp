// An engine with its own thread pool, which it lends to the game's jobs.

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "c_pool/uroko_pool.h"

struct Game;
extern "C" {
Game* game_new(std::size_t entity_count);
void game_tick(Game* game, const UrokoPool* pool);
std::uint64_t game_total(const Game* game);
void game_free(Game* game);
}

class EnginePool {
public:
    explicit EnginePool(int threads) {
        for (int i = 0; i < threads; ++i) {
            threads_.emplace_back([this] { serve(); });
        }
    }

    ~EnginePool() {
        {
            std::lock_guard lock(mutex_);
            closed_ = true;
        }
        changed_.notify_all();
        for (auto& thread : threads_) {
            thread.join();
        }
    }

    void submit(std::function<void()> task) {
        {
            std::lock_guard lock(mutex_);
            waiting_.push_back(std::move(task));
        }
        changed_.notify_one();
    }

    bool run_one() {
        std::function<void()> task;
        {
            std::lock_guard lock(mutex_);
            if (waiting_.empty()) {
                return false;
            }
            task = std::move(waiting_.front());
            waiting_.pop_front();
        }
        task();
        return true;
    }

private:
    void serve() {
        for (;;) {
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock, [this] { return closed_ || !waiting_.empty(); });
                if (closed_ && waiting_.empty()) {
                    return;
                }
            }
            run_one();
        }
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::function<void()>> waiting_;
    std::vector<std::thread> threads_;
    bool closed_ = false;
};

std::atomic<int> spawned{0};

UrokoPool lend(EnginePool& pool) {
    return UrokoPool{
        &pool,
        [](void* context, void (*run)(void*), void* task) {
            ++spawned;
            static_cast<EnginePool*>(context)->submit([run, task] { run(task); });
        },
        [](void* context) { return static_cast<EnginePool*>(context)->run_one(); },
    };
}

// Ticks a game from this thread. False if a job was lost or ran twice.
bool play(const UrokoPool& pool) {
    constexpr std::size_t entities = 100;
    constexpr int ticks = 200;
    Game* game = game_new(entities);
    for (int tick = 0; tick < ticks; ++tick) {
        game_tick(game, &pool);
    }
    const bool is_right = game_total(game) == 4 * entities * ticks;
    game_free(game);
    return is_right;
}

int main() {
    EnginePool threads(3);
    const UrokoPool pool = lend(threads);

    if (!play(pool)) {
        std::puts("wrong total from the main thread");
        return 1;
    }

    // Games that the pool's own threads tick at once, more of them than there are threads.
    constexpr int games = 8;
    std::atomic<int> right{0};
    std::atomic<int> unfinished{games};
    for (int game = 0; game < games; ++game) {
        threads.submit([&] {
            right += play(pool);
            --unfinished;
        });
    }
    while (unfinished > 0) {
        std::this_thread::yield();
    }
    if (right != games) {
        std::puts("wrong total from the pool's threads");
        return 1;
    }

    // Each stage has four jobs, of which the calling thread runs one.
    if (spawned != 3 * 200 * (games + 1)) {
        std::puts("the jobs didn't run on the engine's pool");
        return 1;
    }
    std::puts("ok");
    return 0;
}
