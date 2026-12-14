#include "aggregator.hpp"
#include "aggregator_util.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <queue>
#include <stop_token>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lab3::student
{
namespace
{
using std::chrono::milliseconds;

class ThreadPool
{
public:
    explicit ThreadPool(size_t size)
    {
        workers.reserve(std::max<size_t>(1, size));

        for (size_t i = 0; i < std::max<size_t>(1, size); ++i)
        {
            workers.emplace_back(
                [this]
                {
                    run();
                }
            );
        }
    }

    ~ThreadPool()
    {
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }

        condition.notify_all();

        for (auto & worker : workers)
        {
            worker.join();
        }
    }

    void submit(std::function<void()> task)
    {
        {
            std::lock_guard lock(mutex);

            if (stopping)
            {
                return;
            }

            tasks.push_back(std::move(task));
        }

        condition.notify_one();
    }

private:
    void run()
    {
        for (;;)
        {
            std::function<void()> task;

            {
                std::unique_lock lock(mutex);
                condition.wait(
                    lock,
                    [this]
                    {
                        return stopping || !tasks.empty();
                    }
                );

                if (stopping && tasks.empty())
                {
                    return;
                }

                task = std::move(tasks.front());
                tasks.pop_front();
            }

            task();
        }
    }

    std::vector<std::thread> workers;
    std::deque<std::function<void()>> tasks;
    std::mutex mutex;
    std::condition_variable condition;
    bool stopping = false;
};

class TimerService
{
public:
    TimerService()
        : thread(
              [this]
              {
                  run();
              }
          )
    {
    }

    ~TimerService()
    {
        {
            std::lock_guard lock(mutex);
            stopping = true;
        }

        condition.notify_all();

        if (thread.joinable())
        {
            thread.join();
        }
    }

    void at(clock::time_point when, std::function<void()> callback)
    {
        {
            std::lock_guard lock(mutex);
            queue.push(Item{ when, ++sequence, std::move(callback) });
        }

        condition.notify_all();
    }

private:
    struct Item
    {
        clock::time_point when;
        std::uint64_t sequence = 0;
        std::function<void()> callback;
    };

    struct Later
    {
        bool operator()(const Item & left, const Item & right) const
        {
            if (left.when != right.when)
            {
                return left.when > right.when;
            }

            return left.sequence > right.sequence;
        }
    };

    void run()
    {
        std::unique_lock lock(mutex);

        while (!stopping)
        {
            if (queue.empty())
            {
                condition.wait(lock);
                continue;
            }

            auto when = queue.top().when;

            if (clock::now() < when)
            {
                condition.wait_until(lock, when);
                continue;
            }

            auto item = queue.top();
            queue.pop();

            lock.unlock();
            item.callback();
            lock.lock();
        }
    }

    std::priority_queue<Item, std::vector<Item>, Later> queue;
    std::mutex mutex;
    std::condition_variable condition;
    std::uint64_t sequence = 0;
    bool stopping = false;
    std::thread thread;
};

class AirlineLimits
{
public:
    explicit AirlineLimits(const std::map<std::string, int> & limits)
    {
        for (const auto & [airline, limit] : limits)
        {
            entries.emplace(airline, Entry{ limit, 0 });
        }
    }

    bool acquire(const std::string & airline, clock::time_point until, const std::atomic<bool> & finished)
    {
        std::unique_lock lock(mutex);
        auto it = entries.find(airline);

        if (it == entries.end())
        {
            return false;
        }

        auto & entry = it->second;

        while (entry.used >= entry.limit)
        {
            if (finished.load(std::memory_order_relaxed) || clock::now() >= until)
            {
                return false;
            }

            condition.wait_until(lock, until);
        }

        if (finished.load(std::memory_order_relaxed))
        {
            return false;
        }

        ++entry.used;
        return true;
    }

    void release(const std::string & airline)
    {
        {
            std::lock_guard lock(mutex);
            auto it = entries.find(airline);

            if (it != entries.end() && it->second.used > 0)
            {
                --it->second.used;
            }
        }

        condition.notify_all();
    }

private:
    struct Entry
    {
        int limit = 0;
        int used = 0;
    };

    std::mutex mutex;
    std::condition_variable condition;
    std::unordered_map<std::string, Entry> entries;
};

class ActiveCounter
{
public:
    void enter()
    {
        std::lock_guard lock(mutex);
        ++count;
    }

    void leave()
    {
        {
            std::lock_guard lock(mutex);
            --count;
        }

        condition.notify_all();
    }

    void wait_for(milliseconds timeout)
    {
        std::unique_lock lock(mutex);
        condition.wait_for(
            lock, timeout,
            [this]
            {
                return count == 0;
            }
        );
    }

private:
    std::mutex mutex;
    std::condition_variable condition;
    int count = 0;
};

struct BlockingState
{
    std::shared_ptr<const search> request;
    std::function<void(answer)> done;
    KeyPlan plan;
    std::vector<price_result> results;
    std::mutex mutex;
    std::atomic<bool> finished{ false };
    std::atomic<size_t> pending{ 0 };
    std::stop_source stop;
    ActiveCounter active;
    AirlineLimits * limits = nullptr;
    airline_client * client = nullptr;
    milliseconds worker_margin{ 2 };
    milliseconds answer_margin{ 1 };
    milliseconds cancel_wait{ 1 };
};

void finalize(const std::shared_ptr<BlockingState> & state)
{
    if (state->finished.exchange(true, std::memory_order_acq_rel))
    {
        return;
    }

    state->stop.request_stop();
    state->active.wait_for(state->cancel_wait);

    answer result;

    {
        std::lock_guard lock(state->mutex);
        result = assemble(*state->request, state->plan, state->results);
    }

    auto done = std::move(state->done);

    if (done)
    {
        done(std::move(result));
    }
}

void on_key_finished(const std::shared_ptr<BlockingState> & state, size_t key_index, price_result result)
{
    {
        std::lock_guard lock(state->mutex);
        state->results[key_index] = std::move(result);
    }

    if (state->pending.fetch_sub(1, std::memory_order_acq_rel) == 1)
    {
        finalize(state);
    }
}

void run_key(const std::shared_ptr<BlockingState> & state, size_t key_index)
{
    auto && key = state->plan.keys[key_index];
    auto stop_at = state->request->deadline - state->worker_margin;
    price_result result;

    while (!state->finished.load(std::memory_order_relaxed) && clock::now() < stop_at)
    {
        if (!state->limits->acquire(key.airline, stop_at, state->finished))
        {
            break;
        }

        state->active.enter();

        if (state->finished.load(std::memory_order_relaxed))
        {
            state->active.leave();
            state->limits->release(key.airline);
            break;
        }

        auto left = stop_at - clock::now();

        if (left < milliseconds(1))
        {
            state->active.leave();
            state->limits->release(key.airline);
            break;
        }

        result = state->client->get(
            key, state->request->id, std::chrono::duration_cast<std::chrono::nanoseconds>(left), state->stop.get_token()
        );
        state->active.leave();
        state->limits->release(key.airline);

        if (result.ok())
        {
            break;
        }

        if (result.k == price_result::kind::limit)
        {
            break;
        }

        if (result.k == price_result::kind::timeout)
        {
            break;
        }
    }

    on_key_finished(state, key_index, std::move(result));
}
} // namespace

class BlockingAggregator : public aggregator
{
public:
    explicit BlockingAggregator(kit & kit)
        : kit_ref(kit)
        , limits(kit.limits)
        , pool(std::max<size_t>(1, kit.int_option("pool", 128)))
        , margin_ms(std::max(2, kit.int_option("margin", 10)))
    {
    }

    void search(std::shared_ptr<const lab3::search> s, std::function<void(lab3::answer)> done) override
    {
        auto state = std::make_shared<BlockingState>();

        state->request = std::move(s);
        state->done = std::move(done);
        state->plan = KeyPlan::build(*state->request);
        state->results.resize(state->plan.keys.size());
        state->pending.store(state->plan.keys.size(), std::memory_order_relaxed);
        state->limits = &limits;
        state->client = &kit_ref.client;
        state->worker_margin = milliseconds(margin_ms + 1);
        state->answer_margin = milliseconds(margin_ms);
        state->cancel_wait = milliseconds(std::max(1, margin_ms - 1));

        if (state->plan.keys.empty())
        {
            timers.at(
                clock::now(),
                [state]
                {
                    finalize(state);
                }
            );
            return;
        }

        timers.at(
            state->request->deadline - state->answer_margin,
            [state]
            {
                finalize(state);
            }
        );

        for (size_t key_index = 0; key_index < state->plan.keys.size(); ++key_index)
        {
            pool.submit(
                [state, key_index]
                {
                    run_key(state, key_index);
                }
            );
        }
    }

private:
    kit & kit_ref;
    AirlineLimits limits;
    ThreadPool pool;
    TimerService timers;
    int margin_ms;
};
} // namespace lab3::student

LAB3_REGISTER("blocking", lab3::student::BlockingAggregator);
