#include "support/resources.hpp"
#include "support/workload.hpp"

#include <cstring>
#include <optional>

namespace allocator_lab
{
namespace
{

template<bool PreTouch>
void work(benchmark::State& state, std::string_view phase, bool reserve, std::size_t bytes,
          std::size_t capacity, std::size_t count, std::size_t chunk, bool fixed)
{
    const auto order = indices(count, phase == "random_access" ? "random" : "fifo");
    const auto replacements = churn_indices(count, count);
    std::vector<void*> slots(count);
    PretouchMemoryResource<PreTouch> resource;
    std::optional<mycppcontainer::FixedBlockPool> pool;
    auto start = [&](bool prepare)
    {
        pool.emplace(bytes, 16, chunk, resource, fixed
            ? mycppcontainer::CapacityPolicy::Fixed : mycppcontainer::CapacityPolicy::Growable);
        if (reserve && prepare)
            pool->reserve_blocks(capacity);
    };
    auto fill = [&](std::string_view write)
    {
        for (auto& ptr : slots)
        {
            ptr = pool->allocate();
            if (write == "byte")
                touch(ptr);
            else if (write == "full")
                std::memset(ptr, 1, bytes);
            benchmark::DoNotOptimize(ptr);
        }
        benchmark::ClobberMemory();
    };

    if (phase == "warm" || phase == "churn")
    {
        start(true);
        fill("byte");
        if (phase == "warm")
            for (void* ptr : slots)
                pool->deallocate(ptr);

        for (auto _ : state)
        {
            if (phase == "churn")
            {
                for (auto index : replacements)
                {
                    pool->deallocate(slots[index]);
                    slots[index] = pool->allocate();
                    touch(slots[index]);
                }
            }
            else
            {
                for (auto& ptr : slots)
                {
                    ptr = pool->allocate();
                    benchmark::DoNotOptimize(ptr);
                    pool->deallocate(ptr);
                }
            }
        }
        finish(state, count, count * bytes);
        return;
    }

    const bool access = phase.ends_with("_access");
    for (auto _ : state)
    {
        state.PauseTiming();
        start(phase != "full" && phase != "reserve_setup");
        if (phase == "release" || access)
            fill(access ? "byte" : "none");
        if (phase == "growth")
        {
            for (std::size_t i = 0; i < chunk; ++i)
                benchmark::DoNotOptimize(pool->allocate());
        }
        state.ResumeTiming();

        if (phase == "reserve_setup")
            pool->reserve_blocks(capacity);
        else if (phase == "release")
            pool->release();
        else if (phase == "growth" || phase == "first")
            benchmark::DoNotOptimize(pool->allocate());
        else if (access)
        {
            for (auto i : order)
                touch(slots[i]);
        }
        else
        {
            if (phase == "full" && reserve)
                pool->reserve_blocks(capacity);
            fill(phase == "first_write_full" ? "full" :
                 (phase == "allocate" ? "none" : "byte"));
            if (phase == "full")
                pool->release();
        }

        state.PauseTiming();
        pool.reset();
        state.ResumeTiming();
    }
    const bool single = phase == "first" || phase == "growth";
    const bool whole = phase == "reserve_setup" || phase == "release" || phase == "full";
    finish(state, single || whole ? 1 : count,
           single ? bytes : (phase == "reserve_setup" ? capacity : count) * bytes);
}

template<bool PreTouch>
void item(std::string_view phase, bool reserve, std::size_t bytes, std::size_t capacity,
          std::size_t count, std::size_t chunk, bool fixed = false)
{
    auto name = "P/" + std::string(phase) + "/" + (reserve ? "reserve" : "grow") + "_" +
        (PreTouch ? "on" : "off") + "/" + std::to_string(bytes) + "/" +
        std::to_string(capacity) + "/" + std::to_string(count) + "/" +
        std::to_string(chunk) + "/" + (fixed ? "fixed" : "growable");
    auto* benchmarkCase = benchmark::RegisterBenchmark(name.c_str(), [=](benchmark::State& st)
        { work<PreTouch>(st, phase, reserve, bytes, capacity, count, chunk, fixed); });
    benchmarkCase->Unit(benchmark::kNanosecond);
    if (phase == "growth" || phase == "first")
        benchmarkCase->Iterations(256);
}

const bool registered = []
{
    for (bool reserve : {false, true})
    {
        for (auto phase : {"first", "allocate", "first_write", "first_write_full",
                           "sequential_access", "random_access", "warm", "churn", "release", "full"})
        {
            const auto count = std::string_view(phase) == "first" ? 1U : 65536U;
            item<false>(phase, reserve, 64, 65536, count, 1024);
            item<true>(phase, reserve, 64, 65536, count, 1024);
        }
    }
    item<false>("growth", false, 64, 65536, 1, 1024);
    item<true>("growth", false, 64, 65536, 1, 1024);
    item<false>("reserve_setup", true, 64, 65536, 65536, 1024);
    item<true>("reserve_setup", true, 64, 65536, 65536, 1024);
    item<false>("allocate", true, 64, 65536, 65536, 1024, true);
    item<true>("allocate", true, 64, 65536, 65536, 1024, true);
    for (auto count : {26214U, 131072U, 262144U})
    {
        item<false>("full", true, 256, 262144, count, 1024);
        item<true>("full", true, 256, 262144, count, 1024);
    }
    return true;
}();

}
}
