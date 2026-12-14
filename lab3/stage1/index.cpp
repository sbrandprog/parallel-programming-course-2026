#include "index.hpp"
#include "schedule.hpp"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace lab3::stage1
{
ScheduleIndex ScheduleIndex::load(const std::string & path)
{
    lab3::schedule s = lab3::schedule::open(path);

    if (s.n_airports <= 0 || s.n_airports > std::numeric_limits<uint16_t>::max())
    {
        throw std::runtime_error("unsupported number of airports: " + std::to_string(s.n_airports));
    }

    if (s.n_flights < 0)
    {
        throw std::runtime_error("negative number of flights");
    }

    ScheduleIndex idx;

    idx.departures.resize(s.n_airports);

    for (int32_t i = 0; i < s.n_airports; ++i)
    {
        idx.departures[i].resize(s.n_airports);
        idx.airport_ids.emplace(s.airport_code(i), i);
    }

    idx.flights.resize(s.n_flights);

    for (int32_t id = 0; id < s.n_flights; ++id)
    {
        lab3::flight f = s.get(id);

        auto from = idx.airport_ids.find(f.from);
        auto to = idx.airport_ids.find(f.to);

        if (from == idx.airport_ids.end() || to == idx.airport_ids.end())
        {
            throw std::runtime_error("flight " + std::to_string(id) + " has an unknown airport");
        }

        idx.flights[id] = FlightData{ f.dep, f.arr, f.base_price, from->second, to->second };
        idx.departures[from->second][to->second].push_back(
            DepartureEntry{ f.dep, f.arr, f.base_price, to->second, id }
        );
    }

    for (auto & by_to : idx.departures)
    {
        for (auto & list : by_to)
        {
            std::ranges::sort(list, std::less{}, &DepartureEntry::departure);
        }
    }

    return idx;
}

int32_t ScheduleIndex::get_airport_id(const std::string & code) const
{
    auto it = airport_ids.find(code);
    return it == airport_ids.end() ? -1 : it->second;
}

} // namespace lab3::stage1
