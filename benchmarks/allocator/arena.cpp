#include "support/arena_variants.hpp"

#include <memory>
#include <optional>

namespace allocator_lab
{
namespace
{

enum class ArenaBackend { New, PMRNew, Monotonic, Buffer, Arena };

constexpr const char* name(ArenaBackend kind)
{
    switch (kind)
    {
    case ArenaBackend::New: return "new";
    case ArenaBackend::PMRNew: return "pmr_new";
    case ArenaBackend::Monotonic: return "monotonic";
    case ArenaBackend::Buffer: return "monotonic_buffer";
    case ArenaBackend::Arena: return "arena";
    }
    return "unknown";
}

template<ArenaBackend B>
class Batch
{
    struct Empty {};
    using Store = std::conditional_t<B == ArenaBackend::Arena, mycppcontainer::ArenaAllocator,
                  std::conditional_t<B == ArenaBackend::Monotonic || B == ArenaBackend::Buffer,
                                     std::pmr::monotonic_buffer_resource, Empty>>;
    std::conditional_t<B == ArenaBackend::Buffer, std::unique_ptr<std::byte[]>, Empty> buffer_;
    Store store_;

    static auto make_buffer(std::size_t initial)
    {
        if constexpr (B == ArenaBackend::Buffer)
            return std::make_unique<std::byte[]>(initial);
        else
            return Empty{};
    }

    Store make_store(std::size_t initial)
    {
        if constexpr (B == ArenaBackend::Buffer)
            return Store(buffer_.get(), initial);
        else if constexpr (B == ArenaBackend::Arena || B == ArenaBackend::Monotonic)
            return Store(initial);
        else
            return Store{};
    }

public:
    explicit Batch(std::size_t initial) : buffer_(make_buffer(initial)), store_(make_store(initial)) {}

    void* allocate(Request request)
    {
        if constexpr (B == ArenaBackend::New)
            return RawNew::allocate(request.bytes, request.alignment);
        else if constexpr (B == ArenaBackend::PMRNew)
            return std::pmr::new_delete_resource()->allocate(request.bytes, request.alignment);
        else
            return store_.allocate(request.bytes, request.alignment);
    }

    void release(const std::vector<void*>& slots, const std::vector<Request>& trace, bool reset = false)
    {
        if constexpr (B == ArenaBackend::New || B == ArenaBackend::PMRNew)
        {
            for (std::size_t i = 0; i < slots.size(); ++i)
            {
                if constexpr (B == ArenaBackend::New)
                    RawNew::deallocate(slots[i], trace[i].alignment);
                else
                    std::pmr::new_delete_resource()->deallocate(slots[i], trace[i].bytes, trace[i].alignment);
            }
        }
        else if constexpr (B == ArenaBackend::Arena)
        {
            if (reset)
                store_.reset();
            else
                store_.release();
        }
        else
            store_.release();
    }
};

template<ArenaBackend B>
void run(benchmark::State& state, std::string_view mode, std::string_view mix,
         std::size_t count, std::size_t initial, std::size_t bytes)
{
    const auto trace = requests(count, mix, bytes);
    std::vector<void*> slots(count);
    auto fill = [&](Batch<B>& store, bool write)
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            slots[i] = store.allocate(trace[i]);
            if (write)
                touch(slots[i]);
            benchmark::DoNotOptimize(slots[i]);
        }
    };

    if (mode == "lifetime")
    {
        for (auto _ : state)
        {
            Batch<B> store(initial);
            fill(store, true);
            store.release(slots, trace);
        }
    }
    else
    {
        Batch<B> store(initial);
        for (auto _ : state)
        {
            if (mode == "reclaim_reset" || mode == "reclaim_release")
            {
                state.PauseTiming();
                fill(store, true);
                state.ResumeTiming();
                store.release(slots, trace, mode == "reclaim_reset");
            }
            else
            {
                fill(store, mode != "allocate");
                if (mode == "allocate")
                    state.PauseTiming();
                store.release(slots, trace, mode == "cycle_reset");
                if (mode == "allocate")
                    state.ResumeTiming();
            }
        }
    }
    finish(state, mode.starts_with("reclaim") ? 1 : count, payload(trace));
}

template<ArenaBackend B>
void arena_case(std::string_view mode, std::string_view mix, std::size_t count,
                std::size_t initial = 4096, std::size_t bytes = 64)
{
    add("A/" + std::string(mode) + "/" + name(B) + "/" + std::string(mix) +
        "/" + std::to_string(count) + "/" + std::to_string(initial) + "/" + std::to_string(bytes),
        [=](benchmark::State& st) { run<B>(st, mode, mix, count, initial, bytes); });
}

template<ArenaBackend B>
void arena_matrix()
{
    for (auto shape : {"fixed", "mixed", "mixed_align", "large1", "large5", "large1m"})
    {
        const bool large = std::string_view(shape).starts_with("large");
        arena_case<B>("allocate", shape, large ? 256 : 4096);
        arena_case<B>("lifetime", shape, large ? 256 : 4096);
    }
    arena_case<B>("allocate", "fixed", 16);
    arena_case<B>("allocate", "fixed", 64);
    arena_case<B>("allocate", "fixed", 256, 16384);
    for (auto size : {16U, 256U, 1024U})
        arena_case<B>("allocate", "fixed", 4096, 4096, size);
}

template<class Variant>
void variant_case(std::string_view experiment, std::string_view variant, std::string_view mix,
                  std::size_t initial, bool constAlignment = false)
{
    add("D/" + std::string(experiment) + "/" + std::string(variant) + "/" + std::string(mix) +
        "/" + std::to_string(initial),
        [=](benchmark::State& state)
        {
            const auto trace = requests(512, mix, 64, mix == "padded" ? 256 : 16);
            std::optional<Variant> arena;
            for (auto _ : state)
            {
                state.PauseTiming();
                arena.emplace(initial);
                state.ResumeTiming();
                for (const auto& r : trace)
                {
                    auto* ptr = constAlignment ? arena->allocate(r.bytes, 16)
                                               : arena->allocate(r.bytes, r.alignment);
                    benchmark::DoNotOptimize(ptr);
                }
                state.PauseTiming();
                arena.reset();
                state.ResumeTiming();
            }
            finish(state, trace.size(), payload(trace));
        });
}

const bool registered = []
{
    arena_matrix<ArenaBackend::New>();
    arena_matrix<ArenaBackend::PMRNew>();
    arena_matrix<ArenaBackend::Monotonic>();
    arena_matrix<ArenaBackend::Arena>();
    for (auto count : {16U, 64U, 4096U})
    {
        arena_case<ArenaBackend::Buffer>("allocate", "fixed", count);
        arena_case<ArenaBackend::Buffer>("lifetime", "fixed", count);
    }
    for (auto mode : {"cycle_reset", "cycle_release", "reclaim_reset", "reclaim_release"})
    {
        for (auto count : {16U, 64U, 256U, 4096U})
            arena_case<ArenaBackend::Arena>(mode, "fixed", count);
        arena_case<ArenaBackend::Arena>(mode, "large1", 256);
        if (std::string_view(mode).ends_with("release"))
            arena_case<ArenaBackend::Monotonic>(mode, "large1", 256);
    }
    for (auto mix : {"fixed", "padded", "mixed_align"})
    {
        variant_case<ArenaVariant<false>>("alignment", "mod", mix, 4096);
        variant_case<ArenaVariant<true>>("alignment", "mask", mix, 4096);
    }
    variant_case<ArenaVariant<false>>("alignment", "mod_const", "fixed", 4096, true);
    variant_case<ArenaVariant<true>>("alignment", "mask_const", "fixed", 4096, true);
    for (auto mix : {"fixed", "large1", "large5"})
    {
        variant_case<ArenaVariant<false>>("order", "large_first", mix, 4096);
        variant_case<ArenaVariant<false, false>>("order", "bump_first", mix, 4096);
    }
    for (auto initial : {1024U, 4096U, 16384U})
    {
        variant_case<ArenaVariant<false>>("growth", "double", "fixed", initial);
        variant_case<ArenaVariant<false, true, false>>("growth", "fixed", "fixed", initial);
    }
    return true;
}();

}
}
