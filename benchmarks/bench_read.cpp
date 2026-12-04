#include "benchmark_common.hpp"

#include <algorithm>
#include <numeric>
#include <random>

namespace lab
{
namespace
{
enum class Read { Index, Range, Data, Random };

template<typename C>
std::uint64_t sum(const C& c, Read access, const std::vector<std::size_t>& order)
{
    std::uint64_t result = 0;
    switch(access)
    {
        case Read::Index:
            for(std::size_t i = 0; i < c.size(); ++i) result += c[i];
            break;
        case Read::Range:
            for(auto value : c) result += value;
            break;
        case Read::Data:
            for(std::size_t i = 0; i < c.size(); ++i) result += c.data()[i];
            break;
        case Read::Random:
            for(auto i : order) result += c[i];
            break;
    }
    return result;
}

template<typename S, typename E>
void add_read(Catalog& catalog, std::size_t n, Read access)
{
    using C = typename S::C;
    const auto prepare = [=](C& c, std::vector<std::size_t>& order)
    {
        c.reserve(n);
        append<E>(c, n);
        if(access == Read::Random)
        {
            order.resize(n);
            std::iota(order.begin(), order.end(), 0);
            std::mt19937 rng(20261204);
            std::shuffle(order.begin(), order.end(), rng);
        }
    };
    const auto verify = [=]
    {
        C c;
        std::vector<std::size_t> order;
        prepare(c, order);
        check<E>(c, n);
        require(sum(c, access, order) == n * (n + 1) / 2, "access checksum");
    };
    const auto run = [=](benchmark::State& state)
    {
        C c;
        std::vector<std::size_t> order;
        prepare(c, order);
        for(auto _ : state)
        {
            observe(c);
            auto result = sum(std::as_const(c), access, order);
            benchmark::DoNotOptimize(result);
        }
        state.SetItemsProcessed(state.iterations() * n);
        state.counters["elements_per_op"] = static_cast<double>(n);
    };
    constexpr std::array names{"index", "range", "data", "random_index"};
    catalog.add<S, E>({"F", names[static_cast<unsigned>(access)], n, "prepared", "", "", "traverse+sum"},
                      1, run, verify);
}

constexpr std::size_t fixedObjects = 4096;
constexpr std::size_t objectBudget = 1024 * 1024;

template<typename S>
void add_cache(Catalog& catalog, std::size_t n, bool mixed, bool budget)
{
    using C = typename S::C;
    const auto objects = budget ? objectBudget / sizeof(C) : fixedObjects;
    const auto fill = [=](C* array)
    {
        std::size_t elements = 0;
        for(std::size_t i = 0; i < objects; ++i)
        {
            constexpr std::array<std::size_t, 8> mix{0, 1, 2, 3, 4, 8, 9, 32};
            const auto count = mixed ? mix[i % mix.size()] : n;
            append<U64>(array[i], count);
            elements += count;
        }
        return elements;
    };
    const auto scan = [=](const C* array)
    {
        std::uint64_t result = 0;
        for(std::size_t i = 0; i < objects; ++i)
        {
            const auto& c = array[i];
            result += c.size();
            // An empty pointer pair is never formed by adding an offset to null.
            if(!c.empty())
                for(auto value : c) result += value;
        }
        return result;
    };
    const auto verify = [=]
    {
        const auto array = std::make_unique<C[]>(objects);
        fill(array.get());
        std::uint64_t expected = 0;
        for(std::size_t i = 0; i < objects; ++i)
        {
            const auto count = array[i].size();
            check<U64>(array[i], count);
            expected += count + count * (count + 1) / 2;
        }
        require(scan(array.get()) == expected, "cache scan checksum");
    };
    const auto run = [=](benchmark::State& state)
    {
        const auto array = std::make_unique<C[]>(objects);
        const auto elements = fill(array.get());
        for(auto _ : state)
        {
            benchmark::DoNotOptimize(array.get());
            benchmark::ClobberMemory();
            auto result = scan(array.get());
            benchmark::DoNotOptimize(result);
        }
        state.SetItemsProcessed(state.iterations() * objects);
        state.counters["objects_per_op"] = static_cast<double>(objects);
        state.counters["elements_per_op"] = static_cast<double>(elements);
        state.counters["object_array_bytes"] = static_cast<double>(objects * sizeof(C));
    };
    catalog.add<S, U64>({"I", mixed ? "scan_mixed" : "scan_uniform", n,
                         budget ? "object_budget_1MiB" : "fixed_4096_objects", "", "", "size+traverse+sum"},
                        1, run, verify);
}
}

void register_read(Catalog& catalog)
{
    for_families<std::uint64_t>([&]<typename S>()
    {
        for(auto n : {4, 8, 9, 64, 1024, 4096, 16384, 262144})
            for(auto access : {Read::Index, Read::Range, Read::Data, Read::Random})
                add_read<S, U64>(catalog, n, access);

        for(bool budget : {false, true})
        {
            for(auto n : {0, 1, 4}) add_cache<S>(catalog, n, false, budget);
            add_cache<S>(catalog, 0, true, budget);
        }
    });

    for_sbo_sizes<std::uint64_t>([&]<typename S>()
    {
        if constexpr(S::inlineCapacity != 8)
            for(bool budget : {false, true})
                add_cache<S>(catalog, 4, false, budget);
    });
}
}
