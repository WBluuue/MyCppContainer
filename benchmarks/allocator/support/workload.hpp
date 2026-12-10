#pragma once

#include <benchmark/benchmark.h>
#include <mycppcontainer/fixed_block_pool.hpp>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <new>
#include <numeric>
#include <random>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace allocator_lab
{

inline constexpr std::uint32_t seed = 0x42A110C;

inline std::vector<std::size_t> indices(std::size_t count, std::string_view order)
{
    std::vector<std::size_t> result(count);
    std::iota(result.begin(), result.end(), 0);
    if (order == "lifo")
        std::reverse(result.begin(), result.end());
    if (order == "random")
    {
        std::mt19937 random(seed);
        std::shuffle(result.begin(), result.end(), random);
    }
    return result;
}

inline std::vector<std::size_t> churn_indices(std::size_t live, std::size_t count)
{
    std::mt19937 random(seed);
    std::uniform_int_distribution<std::size_t> choose(0, live - 1);
    std::vector<std::size_t> result(count);
    for (auto& index : result)
        index = choose(random);
    return result;
}

inline void finish(benchmark::State& state, std::size_t ops, std::size_t bytes = 0)
{
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(ops));
    state.counters["ops_per_batch"] = static_cast<double>(ops);
    if (bytes != 0)
    {
        state.SetBytesProcessed(state.iterations() * static_cast<std::int64_t>(bytes));
        state.counters["bytes_per_batch"] = static_cast<double>(bytes);
    }
}

template<typename Fn>
void add(std::string name, Fn fn)
{
    benchmark::RegisterBenchmark(name.c_str(), fn)->Unit(benchmark::kNanosecond);
}

struct RawNew
{
    static void* allocate(std::size_t bytes, std::size_t alignment)
    {
        if (alignment > __STDCPP_DEFAULT_NEW_ALIGNMENT__)
            return ::operator new(bytes, std::align_val_t(alignment));
        return ::operator new(bytes);
    }

    static void deallocate(void* ptr, std::size_t alignment) noexcept
    {
        if (alignment > __STDCPP_DEFAULT_NEW_ALIGNMENT__)
            ::operator delete(ptr, std::align_val_t(alignment));
        else
            ::operator delete(ptr);
    }
};

enum class Backend { New, PMRNew, PMRPool, Fixed, Grow };

inline constexpr const char* name(Backend backend)
{
    switch (backend)
    {
    case Backend::New: return "new";
    case Backend::PMRNew: return "pmr_new";
    case Backend::PMRPool: return "pmr_pool";
    case Backend::Fixed: return "fixed";
    case Backend::Grow: return "grow";
    }
    return "unknown";
}

template<Backend B>
class BlockSource
{
    struct Empty {};
    using Pool = std::conditional_t<B == Backend::Fixed || B == Backend::Grow,
                                    mycppcontainer::FixedBlockPool,
                 std::conditional_t<B == Backend::PMRPool,
                                    std::pmr::unsynchronized_pool_resource, Empty>>;
    std::size_t bytes_;
    std::size_t alignment_;
    Pool pool_;

    static Pool make_pool(std::size_t bytes, std::size_t alignment, std::size_t chunk,
                          std::pmr::memory_resource& upstream)
    {
        if constexpr (B == Backend::Fixed || B == Backend::Grow)
            return Pool(bytes, alignment, chunk, upstream, B == Backend::Fixed
                        ? mycppcontainer::CapacityPolicy::Fixed : mycppcontainer::CapacityPolicy::Growable);
        else if constexpr (B == Backend::PMRPool)
            return Pool(std::pmr::pool_options{}, &upstream);
        else
            return Pool{};
    }

public:
    BlockSource(std::size_t bytes, std::size_t alignment, std::size_t chunk,
                std::pmr::memory_resource& upstream = *std::pmr::new_delete_resource())
        : bytes_(bytes), alignment_(alignment), pool_(make_pool(bytes, alignment, chunk, upstream))
    {}

    void reserve(std::size_t count)
    {
        if constexpr (B == Backend::Fixed || B == Backend::Grow)
            pool_.reserve_blocks(count);
    }

    void* allocate()
    {
        if constexpr (B == Backend::New)
            return RawNew::allocate(bytes_, alignment_);
        else if constexpr (B == Backend::PMRNew)
            return std::pmr::new_delete_resource()->allocate(bytes_, alignment_);
        else if constexpr (B == Backend::PMRPool)
            return pool_.allocate(bytes_, alignment_);
        else
            return pool_.allocate();
    }

    void deallocate(void* ptr)
    {
        if constexpr (B == Backend::New)
            RawNew::deallocate(ptr, alignment_);
        else if constexpr (B == Backend::PMRNew)
            std::pmr::new_delete_resource()->deallocate(ptr, bytes_, alignment_);
        else if constexpr (B == Backend::PMRPool)
            pool_.deallocate(ptr, bytes_, alignment_);
        else
            pool_.deallocate(ptr);
    }

    void release(std::vector<void*>& slots)
    {
        if constexpr (B == Backend::New || B == Backend::PMRNew)
        {
            for (void* ptr : slots)
                deallocate(ptr);
        }
        else
            pool_.release();
    }
};

struct Request
{
    std::size_t bytes;
    std::size_t alignment;
};

inline std::vector<Request> requests(std::size_t count, std::string_view mix,
                                     std::size_t bytes = 64, std::size_t alignment = 16)
{
    std::vector<Request> result(count, {bytes, alignment});
    std::mt19937 random(seed);
    constexpr std::size_t sizes[]{16, 24, 48, 64, 96, 129, 256, 1024};
    constexpr std::size_t aligns[]{8, 16, 32, 64, 256};
    for (std::size_t i = 0; i < count; ++i)
    {
        if (mix == "mixed" || mix == "mixed_align")
            result[i].bytes = sizes[random() % std::size(sizes)];
        if (mix == "mixed_align")
            result[i].alignment = aligns[random() % std::size(aligns)];
        if ((mix == "large1" && i % 100 == 0) || (mix == "large5" && i % 20 == 0))
            result[i] = {65536, 64};
        if (mix == "large1m" && i % 100 == 0)
            result[i] = {1U << 20, 64};
    }
    return result;
}

inline std::size_t payload(const std::vector<Request>& trace)
{
    std::size_t bytes = 0;
    for (const auto& request : trace)
        bytes += request.bytes;
    return bytes;
}

inline void touch(void* ptr)
{
    *static_cast<volatile std::byte*>(ptr) = std::byte{1};
}

}
