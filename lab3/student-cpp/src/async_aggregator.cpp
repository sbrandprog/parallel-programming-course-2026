#include "aggregator.hpp"
#include "aggregator_util.hpp"
#include "airline_client.hpp"
#include <algorithm>
#include <boost/asio/any_completion_handler.hpp>
#include <boost/asio/awaitable.hpp>
#include <boost/asio/bind_cancellation_slot.hpp>
#include <boost/asio/cancellation_signal.hpp>
#include <boost/asio/co_spawn.hpp>
#include <boost/asio/detached.hpp>
#include <boost/asio/executor_work_guard.hpp>
#include <boost/asio/experimental/awaitable_operators.hpp>
#include <boost/asio/io_context.hpp>
#include <boost/asio/post.hpp>
#include <boost/asio/steady_timer.hpp>
#include <boost/asio/this_coro.hpp>
#include <boost/asio/use_awaitable.hpp>
#include <boost/system/error_code.hpp>
#include <chrono>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace lab3::student
{
namespace asio = boost::asio;
using namespace asio::experimental::awaitable_operators;
using std::chrono::milliseconds;

namespace
{
class AsyncLimiter
{
public:
    struct Waiter
    {
        std::function<void()> resume;
        bool cancelled = false;
    };

    explicit AsyncLimiter(int limit)
        : limit(std::max(1, limit))
    {
    }

    bool try_acquire()
    {
        if (used < limit)
        {
            ++used;
            return true;
        }

        return false;
    }

    void enqueue(std::shared_ptr<Waiter> waiter)
    {
        waiters.push_back(std::move(waiter));
    }

    void release()
    {
        while (!waiters.empty())
        {
            auto waiter = std::move(waiters.front());
            waiters.pop_front();

            if (waiter->cancelled)
            {
                continue;
            }

            waiter->resume();
            return;
        }

        if (used > 0)
        {
            --used;
        }
    }

private:
    int limit;
    int used = 0;
    std::deque<std::shared_ptr<Waiter>> waiters;
};

class AcquireOp : public std::enable_shared_from_this<AcquireOp>
{
public:
    AcquireOp(
        AsyncLimiter & limiter, asio::any_io_executor executor, clock::time_point deadline,
        asio::any_completion_handler<void(bool)> handler
    )
        : limiter(limiter)
        , executor(std::move(executor))
        , timer(this->executor, deadline)
        , handler(std::move(handler))
    {
    }

    void start()
    {
        if (limiter.try_acquire())
        {
            finish(true);
            return;
        }

        node = std::make_shared<AsyncLimiter::Waiter>();
        node->resume = [weak = weak_from_this()]
        {
            if (auto self = weak.lock())
            {
                self->finish(true);
            }
        };
        limiter.enqueue(node);
        timer.async_wait(
            [self = shared_from_this()](const boost::system::error_code & error)
            {
                if (!error)
                {
                    self->finish(false);
                }
            }
        );
    }

private:
    void finish(bool acquired)
    {
        if (done)
        {
            return;
        }

        done = true;

        if (!acquired && node)
        {
            node->cancelled = true;
        }

        timer.cancel();
        auto completion = std::move(handler);
        asio::post(
            executor,
            [completion = std::move(completion), acquired]() mutable
            {
                completion(acquired);
            }
        );
    }

    AsyncLimiter & limiter;
    asio::any_io_executor executor;
    asio::steady_timer timer;
    asio::any_completion_handler<void(bool)> handler;
    std::shared_ptr<AsyncLimiter::Waiter> node;
    bool done = false;
};

template <typename CompletionToken>
auto async_acquire_slot(
    AsyncLimiter & limiter, asio::any_io_executor executor, clock::time_point deadline, CompletionToken && token
)
{
    return asio::async_initiate<CompletionToken, void(bool)>(
        [&limiter, executor, deadline](auto handler) mutable
        {
            std::make_shared<AcquireOp>(limiter, std::move(executor), deadline, std::move(handler))->start();
        },
        std::forward<CompletionToken>(token)
    );
}

struct AsyncState
{
    explicit AsyncState(asio::any_io_executor executor)
        : timer(std::move(executor))
    {
    }

    std::shared_ptr<const lab3::search> request;
    std::function<void(lab3::answer)> done;
    KeyPlan plan;
    std::vector<price_result> results;
    size_t pending = 0;
    bool finished = false;
    clock::time_point stop_at;
    asio::steady_timer timer;
    std::vector<std::shared_ptr<asio::cancellation_signal>> cancels;
};

void finalize(const std::shared_ptr<AsyncState> & state)
{
    if (state->finished)
    {
        return;
    }

    state->finished = true;
    state->timer.cancel();

    for (auto & cancel : state->cancels)
    {
        cancel->emit(asio::cancellation_type::all);
    }

    auto result = assemble(*state->request, state->plan, state->results);
    auto done = std::move(state->done);

    if (done)
    {
        done(std::move(result));
    }
}

void on_key_finished(const std::shared_ptr<AsyncState> & state, size_t key_index, price_result result)
{
    if (state->finished)
    {
        return;
    }

    state->results[key_index] = std::move(result);

    if (--state->pending == 0)
    {
        finalize(state);
    }
}
} // namespace

class AsyncAggregator : public aggregator
{
public:
    explicit AsyncAggregator(kit & kit)
        : kit_ref(kit)
        , work(asio::make_work_guard(io))
        , margin_ms(std::max(2, kit.int_option("margin", 10)))
    {
        for (const auto & [airline, limit] : kit.limits)
        {
            limits.emplace(airline, std::make_unique<AsyncLimiter>(limit));
        }

        thread = std::thread(
            [this]
            {
                io.run();
            }
        );
    }

    ~AsyncAggregator() override
    {
        work.reset();
        io.stop();

        if (thread.joinable())
        {
            thread.join();
        }
    }

    void search(std::shared_ptr<const lab3::search> s, std::function<void(lab3::answer)> done) override
    {
        auto plan = KeyPlan::build(*s);

        asio::post(
            io,
            [this, s = std::move(s), plan = std::move(plan), done = std::move(done)]() mutable
            {
                start(std::move(s), std::move(plan), std::move(done));
            }
        );
    }

private:
    AsyncLimiter * limiter_for(const std::string & airline)
    {
        auto it = limits.find(airline);
        return it == limits.end() ? nullptr : it->second.get();
    }

    void start(std::shared_ptr<const lab3::search> request, KeyPlan plan, std::function<void(lab3::answer)> done)
    {
        auto state = std::make_shared<AsyncState>(io.get_executor());
        state->request = std::move(request);
        state->done = std::move(done);
        state->plan = std::move(plan);
        state->results.resize(state->plan.keys.size());
        state->pending = state->plan.keys.size();
        state->stop_at = state->request->deadline - milliseconds(margin_ms + 1);
        state->cancels.resize(state->plan.keys.size());

        if (state->plan.keys.empty() || state->request->routes.empty())
        {
            finalize(state);
            return;
        }

        for (auto & cancel : state->cancels)
        {
            cancel = std::make_shared<asio::cancellation_signal>();
        }

        state->timer.expires_at(state->request->deadline - milliseconds(margin_ms));
        state->timer.async_wait(
            [state](const boost::system::error_code & error)
            {
                if (!error)
                {
                    finalize(state);
                }
            }
        );

        for (size_t key_index = 0; key_index < state->plan.keys.size(); ++key_index)
        {
            asio::co_spawn(
                io, run_key(state, key_index),
                asio::bind_cancellation_slot(state->cancels[key_index]->slot(), asio::detached)
            );
        }
    }

    asio::awaitable<void> run_key(std::shared_ptr<AsyncState> state, size_t key_index)
    {
        auto executor = co_await asio::this_coro::executor;
        const price_key & key = state->plan.keys[key_index];
        price_result result;

        auto * limiter = limiter_for(key.airline);

        if (limiter == nullptr)
        {
            on_key_finished(state, key_index, std::move(result));
            co_return;
        }

        while (!state->finished && clock::now() < state->stop_at)
        {
            auto acquired = co_await async_acquire_slot(*limiter, executor, state->stop_at, asio::use_awaitable);

            if (!acquired)
            {
                break;
            }

            if (state->finished)
            {
                limiter->release();
                break;
            }

            try
            {
                asio::steady_timer timer(executor, state->stop_at);
                auto outcome = co_await (
                    kit_ref.client.async_get(key, state->request->id) || timer.async_wait(asio::use_awaitable)
                );

                result = outcome.index() == 0 ? std::get<0>(std::move(outcome)) : price_result{};
            }
            catch (...)
            {
                result = price_result{};
            }

            limiter->release();

            if (result.ok() || result.k == price_result::kind::limit || result.k == price_result::kind::timeout)
            {
                break;
            }

            try
            {
                asio::steady_timer pause(executor, milliseconds(1));
                co_await pause.async_wait(asio::use_awaitable);
            }
            catch (...)
            {
                break;
            }
        }

        on_key_finished(state, key_index, std::move(result));
    }

    kit & kit_ref;
    asio::io_context io;
    asio::executor_work_guard<asio::io_context::executor_type> work;
    std::thread thread;
    std::unordered_map<std::string, std::unique_ptr<AsyncLimiter>> limits;
    int margin_ms;
};
} // namespace lab3::student

LAB3_REGISTER("async", lab3::student::AsyncAggregator);
