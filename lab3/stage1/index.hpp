#pragma once
#include <string>
#include <unordered_map>
#include <vector>

namespace lab3::stage1
{
struct FlightData
{
    int32_t departure = 0;
    int32_t arrival = 0;
    int32_t price = 0;
    int32_t from = 0;
    int32_t to = 0;
};

struct DepartureEntry
{
    int32_t departure = 0;
    int32_t arrival = 0;
    int32_t price = 0;
    int32_t to = 0;
    int32_t flight = 0;
};

class ScheduleIndex
{
public:
    static ScheduleIndex load(const std::string & path);

    int32_t get_airport_id(const std::string & code) const;

    auto && get_flight(int32_t id) const
    {
        return flights[id];
    }
    auto && get_departures(int32_t from, int32_t to) const
    {
        return departures[from][to];
    }

    auto get_flights_size() const
    {
        return static_cast<int32_t>(flights.size());
    }
    auto get_airports_size() const
    {
        return static_cast<int32_t>(departures.size());
    }

private:
    std::vector<FlightData> flights;
    std::vector<std::vector<std::vector<DepartureEntry>>> departures;
    std::unordered_map<std::string, int32_t> airport_ids;
};
} // namespace lab3::stage1
