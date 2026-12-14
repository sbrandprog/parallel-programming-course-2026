#include "index.hpp"
#include "search.hpp"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <format>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace
{
using namespace lab3::stage1;

struct Options
{
    std::string impl = "seq";
    size_t threads = std::max<size_t>(1, std::thread::hardware_concurrency());
    size_t threshold = 1;
    size_t warmup = 0;
    size_t repeat = 1;
    bool stats = false;
};

void print_usage(std::ostream & out)
{
    out << "usage: lab3_stage1 [--impl seq|th|tbb] [--threads N] [--threshold N]\n"
           "                   [--warmup K] [--repeat R] [--stats]\n";
}

size_t parse_size(std::string_view text, std::string_view option)
{
    size_t value = 0;

    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);

    if (ec != std::errc{} || ptr != text.data() + text.size() || text.empty())
    {
        throw std::runtime_error(std::format("invalid value for {}: '{}'", option, text));
    }

    return value;
}

Options parse_options(int argc, char ** argv)
{
    Options options;

    for (int i = 1; i < argc; ++i)
    {
        std::string_view argument = argv[i];
        auto name = argument.substr(0, argument.find('='));

        auto value = [&]() -> std::string_view
        {
            if (i + 1 >= argc)
            {
                throw std::runtime_error(std::format("missing value for {}", name));
            }

            return argv[++i];
        };

        if (name == "-h" || name == "--help")
        {
            print_usage(std::cout);
            std::exit(0);
        }
        else if (name == "--impl")
        {
            options.impl = std::string(value());
        }
        else if (name == "--threads")
        {
            options.threads = parse_size(value(), name);
        }
        else if (name == "--threshold")
        {
            options.threshold = parse_size(value(), name);
        }
        else if (name == "--warmup")
        {
            options.warmup = parse_size(value(), name);
        }
        else if (name == "--repeat")
        {
            options.repeat = parse_size(value(), name);
        }
        else if (name == "--stats")
        {
            options.stats = true;
        }
        else
        {
            throw std::runtime_error(std::format("unknown argument: {}", argument));
        }
    }

    if (options.impl != "seq" && options.impl != "th" && options.impl != "tbb")
    {
        throw std::runtime_error(std::format("unknown --impl: {}", options.impl));
    }

    if (options.repeat < 1)
    {
        throw std::runtime_error("--repeat must be at least 1");
    }

    return options;
}

std::vector<Query> read_queries(const std::string & path, const ScheduleIndex & idx)
{
    std::ifstream in(path);

    if (!in)
    {
        throw std::runtime_error(std::format("cannot open {}", path));
    }

    std::vector<Query> queries;
    std::string line;

    while (std::getline(in, line))
    {
        Query query;

        std::istringstream ss(line);

        ss >> query.from_code;
        ss >> query.to_code;
        ss >> query.day;

        query.from = idx.get_airport_id(query.from_code);
        query.to = idx.get_airport_id(query.to_code);

        queries.push_back(std::move(query));
    }

    return queries;
}

void print_result(size_t number, const Query & query, const CandidateAccumulator & accumulator, long long ms)
{
    std::format_to(
        std::ostreambuf_iterator(std::cout), "Q{} {} {} {} count={} ms={}\n", number, query.from_code.c_str(),
        query.to_code.c_str(), query.day, accumulator.count, ms
    );

    for (auto && candidate : accumulator.top)
    {
        std::format_to(std::ostreambuf_iterator(std::cout), "  {} {}", candidate.price, candidate.duration);

        for (size_t flight_i = 0; flight_i < candidate.flights.size(); ++flight_i)
        {
            std::format_to(
                std::ostreambuf_iterator(std::cout), "{}{}", (flight_i == 0 ? ' ' : '-'), candidate.flights[flight_i]
            );
        }

        std::cout << "\n";
    }
}

long long median(std::vector<long long> values)
{
    if (values.empty())
    {
        return 0;
    }

    std::sort(values.begin(), values.end());

    return values[values.size() / 2];
}

int MainCore(const Options & options)
{
    auto load_start = std::chrono::steady_clock::now();

    auto index = ScheduleIndex::load("lab3/data/schedule.bin");

    auto queries = read_queries("lab3/data/queries.txt", index);

    auto load_end = std::chrono::steady_clock::now();

    std::format_to(
        std::ostreambuf_iterator(std::cerr), "loaded {} flights and {} queries in {} ms\n", index.get_flights_size(),
        queries.size(), std::chrono::duration_cast<std::chrono::milliseconds>(load_end - load_start).count()
    );

    decltype(&search_seq) search_impl = nullptr;

    if (options.impl == "seq")
    {
        search_impl = &search_seq;
    }
    else if (options.impl == "th")
    {
        search_impl = &search_th;
    }
    else
    {
        search_impl = &search_tbb;
    }

    CandidateAccumulator accumulator;
    std::vector<WorkStats> thread_work;
    std::vector<long long> durations;

    for (size_t i = 0; i < queries.size(); ++i)
    {
        accumulator = {};
        thread_work.clear();
        durations.clear();

        for (size_t warm = 0; warm < options.warmup; ++warm)
        {
            std::vector<WorkStats> warm_work;

            search_impl(index, queries[i], options.threads, options.threshold, warm_work);
        }

        for (size_t run = 0; run < options.repeat; ++run)
        {
            std::vector<WorkStats> run_work;

            auto start = std::chrono::steady_clock::now();

            auto run_acc = search_impl(index, queries[i], options.threads, options.threshold, run_work);

            auto end = std::chrono::steady_clock::now();

            auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();

            durations.push_back(duration);

            std::format_to(std::ostreambuf_iterator(std::cerr), "RUN Q{} run={} ms={}\n", i + 1, run + 1, duration);

            if (run == 0)
            {
                accumulator = std::move(run_acc);
                thread_work = std::move(run_work);
            }
        }

        auto median_ms = median(durations);

        print_result(i + 1, queries[i], accumulator, median_ms);

        if (options.stats)
        {
            std::format_to(
                std::ostreambuf_iterator(std::cerr), "STATS Q{} impl={} threads={} threshold={} work={}\n", i + 1,
                options.impl, options.threads, options.threshold, accumulator.work
            );

            for (size_t thread_id = 0; thread_id < thread_work.size(); ++thread_id)
            {
                std::format_to(
                    std::ostreambuf_iterator(std::cerr), "  thread {} routes={} ns={}\n", thread_id,
                    thread_work[thread_id].routes, thread_work[thread_id].nanos
                );
            }
        }
    }

    return 0;
}
} // namespace

int main(int argc, char ** argv)
{
    try
    {
        return MainCore(parse_options(argc, argv));
    }
    catch (const std::exception & e)
    {
        std::format_to(std::ostreambuf_iterator(std::cerr), "error: {}\n", e.what());

        print_usage(std::cerr);

        return 1;
    }
}
