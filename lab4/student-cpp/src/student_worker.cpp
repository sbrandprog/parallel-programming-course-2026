#include "broker.hpp"
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace
{
struct Order
{
    std::string order_id;
    std::string category;
    std::int64_t amount = 0;
    std::string status;
};

bool is_blank(const std::string & value)
{
    if (value.empty())
    {
        return true;
    }

    for (unsigned char ch : value)
    {
        if (!std::isspace(ch))
        {
            return false;
        }
    }

    return true;
}

bool parse_amount(std::string_view text, std::int64_t & value)
{
    if (!text.empty() && text.front() == '+')
    {
        text.remove_prefix(1);
    }

    if (text.empty())
    {
        return false;
    }

    auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);

    return ec == std::errc{} && ptr == text.data() + text.size() && value >= 0;
}

bool parse_order(const std::string & raw, Order & order)
{
    auto fields = split(raw, ',');

    if (fields.size() != 4)
    {
        return false;
    }

    if (is_blank(fields[0]) || is_blank(fields[1]))
    {
        return false;
    }

    if (!parse_amount(fields[2], order.amount))
    {
        return false;
    }

    if (fields[3] != "PAID" && fields[3] != "PENDING" && fields[3] != "CANCELLED")
    {
        return false;
    }

    order.order_id = std::move(fields[0]);
    order.category = std::move(fields[1]);
    order.status = std::move(fields[3]);

    return true;
}

std::string encode_key(const std::string & value)
{
    static constexpr char HexDigits[] = "0123456789abcdef";
    std::string result;
    result.reserve(value.size());

    for (unsigned char ch : value)
    {
        if (!std::isspace(ch) && ch != ',' && ch != ';' && ch != '|' && ch != '%')
        {
            result.push_back(static_cast<char>(ch));
        }
        else
        {
            result.push_back('%');
            result.push_back(HexDigits[ch >> 4]);
            result.push_back(HexDigits[ch & 0x0f]);
        }
    }

    return result;
}

std::uint64_t hash_category(const std::string & category)
{
    std::uint64_t hash = 14695981039346656037ull;

    for (unsigned char ch : category)
    {
        hash ^= ch;
        hash *= 1099511628211ull;
    }

    return hash;
}
} // namespace

int partition(const std::string & category, int partitions)
{
    if (partitions <= 1)
    {
        return 0;
    }

    return static_cast<int>(hash_category(category) % static_cast<std::uint64_t>(partitions));
}

void map(const Chunk & chunk, int partitions, int level, Broker & broker)
{
    std::unordered_map<std::string, std::int64_t> local_sums;

    for (const auto & raw : chunk.rows)
    {
        Order order;

        if (!parse_order(raw, order))
        {
            broker.dlq(raw);
            continue;
        }

        if (order.status != "PAID")
        {
            continue;
        }

        if (level == 1)
        {
            broker.append(
                partition(order.category, partitions), encode_key(order.order_id), order.category, order.amount
            );
        }
        else
        {
            local_sums[order.category] += order.amount;
        }
    }

    if (level >= 2)
    {
        for (const auto & [category, sum] : local_sums)
        {
            auto key = chunk.id + ":" + encode_key(category);

            broker.append(partition(category, partitions), key, category, sum);
        }
    }

    broker.ack(chunk.tag);
}

void reduce(int partition_id, int level, Broker & broker)
{
    std::unordered_map<std::string, std::int64_t> sums;
    std::unordered_set<std::string> seen;
    auto offset = broker.offset(partition_id);

    for (;;)
    {
        auto batch = broker.read(partition_id, offset, 64);

        if (batch.state == State::WAIT)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }

        if (batch.state == State::END)
        {
            break;
        }

        for (const auto & record : batch.records)
        {
            offset = record.offset + 1;

            if (level >= 4 && !seen.insert(record.key).second)
            {
                continue;
            }

            sums[record.category] += record.value;
        }

        broker.commit(partition_id, offset);
    }

    for (const auto & [category, sum] : sums)
    {
        if (sum != 0)
        {
            broker.result(partition_id, category, sum);
        }
    }
}
