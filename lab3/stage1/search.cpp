#include "search.hpp"
#include <algorithm>
#include <ranges>

namespace lab3::stage1
{
namespace
{
auto lower_dep(const std::vector<DepartureEntry> & list, int32_t departure_time)
{
    return std::ranges::lower_bound(list, departure_time, std::less{}, &DepartureEntry::departure);
}
auto upper_dep(const std::vector<DepartureEntry> & list, int32_t departure_time)
{
    return std::ranges::upper_bound(list, departure_time, std::less{}, &DepartureEntry::departure);
}
} // namespace

bool is_better(const Candidate & left, const Candidate & right)
{
    if (left.price != right.price)
    {
        return left.price < right.price;
    }

    if (left.duration != right.duration)
    {
        return left.duration < right.duration;
    }

    return std::lexicographical_compare(
        left.flights.begin(), left.flights.end(), right.flights.begin(), right.flights.end(), std::less{}
    );
}

void Top10Candidates::offer(const Candidate & candidate)
{
    if (size == capacity)
    {
        if (!is_better(candidate, items[size - 1]))
        {
            return;
        }

        --size;
    }

    auto position = size;

    while (position > 0 && is_better(candidate, items[position - 1]))
    {
        items[position] = items[position - 1];
        --position;
    }

    items[position] = candidate;
    ++size;
}
void Top10Candidates::merge(const Top10Candidates & other)
{
    for (auto && item : other)
    {
        offer(item);
    }
}

void CandidateAccumulator::offer(const Candidate & candidate)
{
    count += 1;
    top.offer(candidate);
}
void CandidateAccumulator::merge(const CandidateAccumulator & other)
{
    count += other.count;
    work += other.work;
    top.merge(other.top);
}

std::vector<int32_t> get_first_flights(const ScheduleIndex & index, const Query & query)
{
    int32_t day_start = query.day * 1440;
    int32_t day_end = day_start + 1439;

    std::vector<int32_t> firsts;

    for (int32_t to = 0; to < index.get_airports_size(); ++to)
    {
        auto && list = index.get_departures(query.from, to);

        for (auto it = lower_dep(list, day_start); it != upper_dep(list, day_end); ++it)
        {
            firsts.push_back(it->flight);
        }
    }

    return firsts;
}

void process_from_first(const ScheduleIndex & index, const Query & query, int32_t first, CandidateAccumulator & acc)
{
    acc.work += 1;

    auto && flight = index.get_flight(first);

    if (flight.to == query.from)
    {
        return;
    }

    if (flight.to == query.to)
    {
        acc.offer(Candidate{ flight.price, flight.arrival - flight.departure, { first } });
        return;
    }

    for (int32_t to = 0; to < index.get_airports_size(); ++to)
    {
        auto && second_list = index.get_departures(flight.to, to);

        for (auto && second : std::ranges::subrange(
                 lower_dep(second_list, flight.arrival + 60), upper_dep(second_list, flight.arrival + 360)
             ))
        {
            if (second.to == query.from || second.to == flight.to)
            {
                continue;
            }

            acc.work += 1;

            if (second.to == query.to)
            {
                acc.offer(
                    Candidate{ flight.price + second.price, second.arrival - flight.departure, { first, second.flight } }
                );
                continue;
            }

            auto && third_list = index.get_departures(second.to, query.to);

            for (auto && third : std::ranges::subrange(
                     lower_dep(third_list, second.arrival + 60), upper_dep(third_list, second.arrival + 360)
                 ))
            {
                acc.work += 1;

                acc.offer(
                    Candidate{ flight.price + second.price + third.price,
                               third.arrival - flight.departure,
                               { first, second.flight, third.flight } }
                );
            }
        }
    }
}

} // namespace lab3::stage1
