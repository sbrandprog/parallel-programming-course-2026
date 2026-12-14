#include "search.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

namespace lab3::stage1
{
CandidateAccumulator search_th(
    const ScheduleIndex & index, const Query & query, size_t threads_count, size_t threshold,
    std::vector<WorkStats> & thread_work
)
{
    auto firsts = get_first_flights(index, query);

    if (firsts.empty())
    {
        thread_work.clear();
        return {};
    }

    auto workers = std::clamp<size_t>(threads_count, 1, firsts.size());

    auto chunk = std::max<size_t>(1, threshold);
    std::atomic<size_t> next{ 0 };
    std::vector<CandidateAccumulator> parts(workers);
    thread_work.assign(workers, WorkStats{});

    {
        std::vector<std::jthread> threads;

        for (size_t thread_id = 0; thread_id < workers; ++thread_id)
        {
            threads.emplace_back(
                [&, thread_id]
                {
                    auto && accumulator = parts[thread_id];

                    auto start = std::chrono::steady_clock::now();

                    for (;;)
                    {
                        auto begin = next.fetch_add(chunk, std::memory_order_relaxed);

                        if (begin >= firsts.size())
                        {
                            break;
                        }

                        for (auto i = begin, end = std::min(firsts.size(), begin + chunk); i < end; ++i)
                        {
                            process_from_first(index, query, firsts[i], accumulator);
                        }
                    }

                    auto end = std::chrono::steady_clock::now();

                    auto nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();

                    thread_work[thread_id] = WorkStats{ accumulator.work, static_cast<uint64_t>(nanos) };
                }
            );
        }
    }

    CandidateAccumulator total;

    for (auto && part : parts)
    {
        total.merge(part);
    }

    return total;
}
} // namespace lab3::stage1
