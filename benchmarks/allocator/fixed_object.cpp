#include "support/workload.hpp"

#include <mycppcontainer/object_pool.hpp>

#include <array>
#include <memory>
#include <optional>

namespace allocator_lab
{
namespace
{

template<Backend B>
void blocks(benchmark::State& state, std::string_view mode, std::size_t bytes,
            std::size_t alignment, std::size_t chunk, std::size_t count, std::string_view order)
{
    std::vector<void*> slots(count);
    const auto returns = indices(count, order);
    const auto churn = churn_indices(count, count);
    if (mode == "fresh" || mode == "reserved" || mode == "bulk_release" ||
        mode == "reserve_setup")
    {
        std::optional<BlockSource<B>> pool;
        for (auto _ : state)
        {
            state.PauseTiming();
            pool.emplace(bytes, alignment, chunk);
            if (mode == "reserved" ||
                ((mode == "fresh" || mode == "bulk_release") && B == Backend::Fixed))
                pool->reserve(count);
            if (mode == "bulk_release")
                for (auto& ptr : slots)
                    ptr = pool->allocate();
            state.ResumeTiming();

            if (mode == "bulk_release")
                pool->release(slots);
            else if (mode == "reserve_setup")
                pool->reserve(count);
            else
            {
                for (auto& ptr : slots)
                {
                    ptr = pool->allocate();
                    benchmark::DoNotOptimize(ptr);
                }
            }
            state.PauseTiming();
            if (mode != "bulk_release" && mode != "reserve_setup")
                pool->release(slots);
            pool.reset();
            state.ResumeTiming();
        }
        finish(state, mode == "bulk_release" || mode == "reserve_setup" ? 1 : count,
               count * bytes);
        return;
    }

    BlockSource<B> pool(bytes, alignment, chunk);
    pool.reserve(count);
    for (auto& ptr : slots)
        ptr = pool.allocate();
    if (mode != "churn")
        for (auto index : returns)
            pool.deallocate(slots[index]);

    for (auto _ : state)
    {
        if (mode == "immediate")
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                auto* ptr = pool.allocate();
                benchmark::DoNotOptimize(ptr);
                pool.deallocate(ptr);
            }
        }
        else if (mode == "churn")
        {
            for (auto index : churn)
            {
                pool.deallocate(slots[index]);
                slots[index] = pool.allocate();
                benchmark::DoNotOptimize(slots[index]);
            }
        }
        else
        {
            for (auto& ptr : slots)
            {
                ptr = pool.allocate();
                benchmark::DoNotOptimize(ptr);
            }
            if (mode == "warm_alloc")
                state.PauseTiming();
            for (auto index : returns)
                pool.deallocate(slots[index]);
            if (mode == "warm_alloc")
                state.ResumeTiming();
        }
    }
    if (mode == "churn")
        for (void* ptr : slots)
            pool.deallocate(ptr);
    finish(state, count, count * bytes);
}

template<Backend B>
void block_case(std::string_view mode, std::size_t bytes, std::size_t alignment, std::size_t chunk,
                std::size_t live, std::string_view order = "lifo")
{
    add("F/" + std::string(mode) + "/" + name(B) + "/" + std::to_string(bytes) +
        "/" + std::to_string(alignment) + "/" + std::to_string(chunk) +
        "/" + std::to_string(live) + "/" + std::string(order),
        [=](benchmark::State& st) { blocks<B>(st, mode, bytes, alignment, chunk, live, order); });
}

template<Backend B>
void block_matrix()
{
    for (auto size : {16, 64, 256, 1024})
        block_case<B>("immediate", size, 16, 256, 256);
    for (auto order : {"lifo", "fifo", "random"})
        block_case<B>("batch", 64, 16, 256, 4096, order);
    for (auto count : {64, 4096, 65536})
        block_case<B>("churn", 64, 16, 256, count);
    block_case<B>("batch", 64, 64, 256, 4096);
    block_case<B>("warm_alloc", 64, 16, 256, 4096);
    block_case<B>("fresh", 64, 16, 256, 4096);
    block_case<B>("bulk_release", 64, 16, 256, 4096);
}

template<std::size_t N, std::size_t Alignment = 8>
struct alignas(Alignment) Plain
{
    std::array<std::byte, N> data;
};

struct NonTrivial
{
    std::array<std::byte, 64> data{};
    NonTrivial() noexcept { data[0] = std::byte{7}; }
    ~NonTrivial() { benchmark::DoNotOptimize(data[0]); }
};

enum class ObjectBackend { New, Manual, Object, PMR };

template<typename T, ObjectBackend B>
class Objects
{
    struct Empty {};
    using Allocator = std::conditional_t<B == ObjectBackend::Object, mycppcontainer::ObjectPool<T>,
                      std::conditional_t<B == ObjectBackend::Manual, mycppcontainer::FixedBlockPool,
                      std::conditional_t<B == ObjectBackend::PMR, std::pmr::unsynchronized_pool_resource, Empty>>>;
    Allocator pool_;

    static Allocator make_pool()
    {
        if constexpr (B == ObjectBackend::Manual)
            return Allocator(sizeof(T), alignof(T), 256, *std::pmr::new_delete_resource(),
                             mycppcontainer::CapacityPolicy::Growable);
        else if constexpr (B == ObjectBackend::Object)
            return Allocator(256, *std::pmr::new_delete_resource(), mycppcontainer::CapacityPolicy::Growable);
        else
            return Allocator{};
    }

public:
    Objects() : pool_(make_pool()) {}

    T* create()
    {
        if constexpr (B == ObjectBackend::New)
            return new T();
        else if constexpr (B == ObjectBackend::Object)
            return pool_.create();
        else if constexpr (B == ObjectBackend::Manual)
            return std::construct_at(static_cast<T*>(pool_.allocate()));
        else
            return std::construct_at(static_cast<T*>(pool_.allocate(sizeof(T), alignof(T))));
    }

    void destroy(T* ptr)
    {
        if constexpr (B == ObjectBackend::New)
            delete ptr;
        else if constexpr (B == ObjectBackend::Object)
            pool_.destroy(ptr);
        else
        {
            std::destroy_at(ptr);
            if constexpr (B == ObjectBackend::Manual)
                pool_.deallocate(ptr);
            else
                pool_.deallocate(ptr, sizeof(T), alignof(T));
        }
    }
};

template<typename T, ObjectBackend B>
void objects(benchmark::State& state, std::string_view mode, std::size_t count)
{
    Objects<T, B> pool;
    std::vector<T*> slots(count);
    const auto order = indices(count, mode == "random" ? "random" : "lifo");
    const auto replacements = churn_indices(count, count);
    for (auto& ptr : slots)
        ptr = pool.create();
    if (mode != "churn")
        for (auto index : order)
            pool.destroy(slots[index]);

    auto observe = [](T* ptr)
    {
        ptr->data.back() = std::byte{23};
        benchmark::DoNotOptimize(ptr);
        benchmark::ClobberMemory();
    };

    for (auto _ : state)
    {
        if (mode == "immediate")
        {
            for (std::size_t i = 0; i < count; ++i)
            {
                auto* ptr = pool.create();
                observe(ptr);
                pool.destroy(ptr);
            }
        }
        else if (mode == "churn")
        {
            for (auto i : replacements)
            {
                pool.destroy(slots[i]);
                slots[i] = pool.create();
                observe(slots[i]);
            }
        }
        else
        {
            for (auto& ptr : slots)
            {
                ptr = pool.create();
                observe(ptr);
            }
            for (auto i : order)
                pool.destroy(slots[i]);
        }
    }
    if (mode == "churn")
        for (auto* ptr : slots)
            pool.destroy(ptr);
    finish(state, count, count * sizeof(T));
}

template<typename T, ObjectBackend B>
void object_case(std::string_view type, std::string_view mode, std::size_t count)
{
    constexpr const char* names[]{"new", "manual", "object", "pmr_pool"};
    add("O/" + std::string(mode) + "/" + names[static_cast<int>(B)] + "/" + std::string(type) +
        "/" + std::to_string(sizeof(T)) + "/" + std::to_string(alignof(T)) + "/" + std::to_string(count),
        [=](benchmark::State& st) { objects<T, B>(st, mode, count); });
}

template<ObjectBackend B>
void object_matrix()
{
    object_case<Plain<16>, B>("trivial16", "immediate", 256);
    object_case<Plain<64>, B>("trivial64", "immediate", 256);
    object_case<Plain<64>, B>("trivial64", "batch", 4096);
    object_case<Plain<256>, B>("trivial256", "random", 4096);
    object_case<NonTrivial, B>("nontrivial", "churn", 4096);
    object_case<Plain<64, 64>, B>("overaligned", "batch", 4096);
}

const bool registered = []
{
    block_matrix<Backend::New>();
    block_matrix<Backend::PMRNew>();
    block_matrix<Backend::PMRPool>();
    block_matrix<Backend::Fixed>();
    block_matrix<Backend::Grow>();
    for (auto chunk : {64, 256, 1024, 4096})
    {
        if (chunk != 256)
            block_case<Backend::Grow>("fresh", 64, 16, chunk, 4096);
        block_case<Backend::Grow>("reserved", 64, 16, chunk, 4096);
        block_case<Backend::Grow>("reserve_setup", 64, 16, chunk, 4096);
    }
    object_matrix<ObjectBackend::New>();
    object_matrix<ObjectBackend::Manual>();
    object_matrix<ObjectBackend::Object>();
    object_matrix<ObjectBackend::PMR>();
    return true;
}();

}
}
