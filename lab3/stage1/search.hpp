#pragma once
#include "index.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lab3::stage1
{
struct Query
{
    std::string from_code;
    std::string to_code;
    int day = 0;
    int32_t from = -1;
    int32_t to = -1;
};

struct FlightPath
{
    static constexpr size_t capacity = 3;

    std::array<int32_t, capacity> ids{};
    uint8_t count = 0;

    FlightPath() = default;
    FlightPath(int32_t first)
        : ids{ first }
        , count(1)
    {
    }
    FlightPath(int32_t first, int32_t second)
        : ids{ first, second }
        , count(2)
    {
    }
    FlightPath(int32_t first, int32_t second, int32_t third)
        : ids{ first, second, third }
        , count(3)
    {
    }

    size_t size() const
    {
        return count;
    }
    int32_t operator[](size_t i) const
    {
        return ids[i];
    }
    auto begin() const
    {
        return ids.begin();
    }
    auto end() const
    {
        return ids.begin() + count;
    }
};

struct alignas(32) Candidate
{
    int32_t price = 0;
    int32_t duration = 0;
    FlightPath flights{};
};

struct Top10Candidates
{
    static constexpr size_t capacity = 10;
    std::array<Candidate, capacity> items{};
    size_t size = 0;

    void offer(const Candidate & candidate);
    void merge(const Top10Candidates & other);

    auto begin() const
    {
        return items.begin();
    }
    auto end() const
    {
        return items.begin() + size;
    }
};

struct WorkStats
{
    uint64_t routes = 0;
    uint64_t nanos = 0;
};

struct alignas(64) CandidateAccumulator
{
    uint64_t count = 0;
    uint64_t work = 0;
    Top10Candidates top;

    void offer(const Candidate & candidate);
    void merge(const CandidateAccumulator & other);
};

bool is_better(const Candidate & a, const Candidate & b);

std::vector<int32_t> get_first_flights(const ScheduleIndex & index, const Query & query);

void process_from_first(
    const ScheduleIndex & index, const Query & query, int32_t first, CandidateAccumulator & accumulator
);

CandidateAccumulator search_seq(
    const ScheduleIndex & index, const Query & query, size_t threads_count, size_t threshold,
    std::vector<WorkStats> & thread_work
);
CandidateAccumulator search_th(
    const ScheduleIndex & index, const Query & query, size_t threads_count, size_t threshold,
    std::vector<WorkStats> & thread_work
);
CandidateAccumulator search_tbb(
    const ScheduleIndex & index, const Query & query, size_t threads_count, size_t threshold,
    std::vector<WorkStats> & thread_work
);
} // namespace lab3::stage1
