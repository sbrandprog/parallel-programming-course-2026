#include "search.hpp"
#include <algorithm>
#include <chrono>
#include <tbb/blocked_range.h>
#include <tbb/enumerable_thread_specific.h>
#include <tbb/global_control.h>
#include <tbb/parallel_reduce.h>
#include <vector>

namespace lab3::stage1
{
namespace
{
struct ReduceBody
{
    const ScheduleIndex & index;
    const Query & query;
    const std::vector<int32_t> & firsts;
    tbb::enumerable_thread_specific<WorkStats> & work;
    CandidateAccumulator accumulator;

    ReduceBody(
        const ScheduleIndex & i, const Query & q, const std::vector<int32_t> & f,
        tbb::enumerable_thread_specific<WorkStats> & w
    )
        : index(i)
        , query(q)
        , firsts(f)
        , work(w)
    {
    }
    ReduceBody(ReduceBody & other, tbb::split)
        : index(other.index)
        , query(other.query)
        , firsts(other.firsts)
        , work(other.work)
    {
    }

    void operator()(const tbb::blocked_range<size_t> & range)
    {
        auto & local = work.local();

        auto start = std::chrono::steady_clock::now();
        auto work_before = accumulator.work;

        for (size_t i = range.begin(); i != range.end(); ++i)
        {
            process_from_first(index, query, firsts[i], accumulator);
        }

        auto end = std::chrono::steady_clock::now();

        local.routes += accumulator.work - work_before;
        local.nanos += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count());
    }

    void join(const ReduceBody & other)
    {
        accumulator.merge(other.accumulator);
    }
};
} // namespace

CandidateAccumulator search_tbb(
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

    auto workers = std::max<size_t>(1, threads_count);

    tbb::global_control control(tbb::global_control::max_allowed_parallelism, workers);

    auto grain = std::max<size_t>(1, threshold);

    tbb::enumerable_thread_specific<WorkStats> work;
    auto body = ReduceBody(index, query, firsts, work);

    tbb::parallel_reduce(tbb::blocked_range<size_t>(0, firsts.size(), grain), body);

    thread_work.assign(work.begin(), work.end());

    return body.accumulator;
}
} // namespace lab3::stage1
