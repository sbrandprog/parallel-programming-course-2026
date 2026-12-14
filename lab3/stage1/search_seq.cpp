#include "search.hpp"
#include <chrono>

namespace lab3::stage1
{
CandidateAccumulator search_seq(
    const ScheduleIndex & index, const Query & query, size_t /* threads_count */, size_t /* threshold */,
    std::vector<WorkStats> & thread_work
)
{
    CandidateAccumulator accumulator;

    auto start = std::chrono::steady_clock::now();

    for (auto && first : get_first_flights(index, query))
    {
        process_from_first(index, query, first, accumulator);
    }

    auto end = std::chrono::steady_clock::now();

    auto nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();

    thread_work.assign(1, WorkStats{ accumulator.work, static_cast<uint64_t>(nanos) });

    return accumulator;
}
} // namespace lab3::stage1
