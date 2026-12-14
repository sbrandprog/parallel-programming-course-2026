#pragma once
#include "aggregator.hpp"
#include <unordered_map>
#include <utility>
#include <vector>

namespace lab3::student
{
struct KeyPlan
{
    std::vector<price_key> keys;
    std::vector<std::vector<std::pair<int32_t, int32_t>>> route_keys;

    static KeyPlan build(const search & s)
    {
        KeyPlan plan;
        plan.route_keys.resize(s.routes.size());
        std::unordered_map<price_key, int32_t> indices;

        for (size_t route_index = 0; route_index < s.routes.size(); ++route_index)
        {
            auto && route = s.routes[route_index];

            for (size_t flight_index = 0; flight_index < route.flights.size(); ++flight_index)
            {
                auto key = route.flights[flight_index].key();
                auto [it, inserted] = indices.try_emplace(key, static_cast<int32_t>(plan.keys.size()));

                if (inserted)
                {
                    plan.keys.push_back(std::move(key));
                }

                plan.route_keys[route_index].emplace_back(static_cast<int32_t>(flight_index), it->second);
            }
        }

        return plan;
    }
};

inline answer assemble(const search & s, const KeyPlan & plan, const std::vector<price_result> & results)
{
    std::vector<answer::route_result> route_results(s.routes.size());

    for (size_t route_index = 0; route_index < s.routes.size(); ++route_index)
    {
        bool no_seats = false;
        bool all_ok = true;
        int32_t sum = 0;

        for (auto [flight_index, key_index] : plan.route_keys[route_index])
        {
            auto && result = results[key_index];

            if (!result.ok())
            {
                all_ok = false;
                continue;
            }

            auto price = result.price_of(s.routes[route_index].flights[flight_index].id);

            if (price < 0)
            {
                no_seats = true;
            }
            else
            {
                sum += price;
            }
        }

        if (no_seats)
        {
            route_results[route_index] = answer::route_result::no_seats();
        }
        else if (all_ok)
        {
            route_results[route_index] = answer::route_result::priced(sum);
        }
        else
        {
            route_results[route_index] = answer::route_result::unpriced();
        }
    }

    return answer::of(s, std::move(route_results));
}
} // namespace lab3::student
