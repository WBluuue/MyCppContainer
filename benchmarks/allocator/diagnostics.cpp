#include "support/arena_variants.hpp"
#include "support/chunks.hpp"
#include "support/resources.hpp"

#include <mycppcontainer/object_pool.hpp>

#include <array>
#include <chrono>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <sys/resource.h>
#include <unordered_set>

namespace allocator_lab
{

using mycppcontainer::ArenaAllocator;
using mycppcontainer::CapacityPolicy;
using mycppcontainer::FixedBlockPool;
using Clock = std::chrono::steady_clock;

struct ProbeObject
{
    std::array<std::byte, 64> value;
};

extern "C" [[gnu::noinline]] void* probe_fixed_alloc(FixedBlockPool& pool) { return pool.allocate(); }
extern "C" [[gnu::noinline]] void probe_fixed_free(FixedBlockPool& pool, void* ptr) { pool.deallocate(ptr); }
extern "C" [[gnu::noinline]] ProbeObject* probe_object_create(mycppcontainer::ObjectPool<ProbeObject>& pool)
{
    return pool.create();
}
extern "C" [[gnu::noinline]] void probe_object_destroy(mycppcontainer::ObjectPool<ProbeObject>& pool,
                                                     ProbeObject* ptr)
{
    pool.destroy(ptr);
}
extern "C" [[gnu::noinline]] ProbeObject* probe_manual_create(FixedBlockPool& pool)
{
    return std::construct_at(static_cast<ProbeObject*>(pool.allocate()));
}
extern "C" [[gnu::noinline]] void probe_manual_destroy(FixedBlockPool& pool, ProbeObject* ptr)
{
    std::destroy_at(ptr);
    pool.deallocate(ptr);
}
extern "C" [[gnu::noinline]] void* probe_arena_alloc(ArenaAllocator& arena, std::size_t bytes, std::size_t align)
{
    return arena.allocate(bytes, align);
}
extern "C" [[gnu::noinline]] void* probe_variant_large(ArenaVariant<false>& arena, std::size_t bytes, std::size_t align)
{
    return arena.allocate(bytes, align);
}
extern "C" [[gnu::noinline]] void* probe_variant_bump(ArenaVariant<false, false>& arena, std::size_t bytes, std::size_t align)
{
    return arena.allocate(bytes, align);
}
extern "C" [[gnu::noinline]] std::size_t probe_mod_runtime(std::uintptr_t ptr, std::size_t align)
{
    return alignment_padding<false>(ptr, align);
}
extern "C" [[gnu::noinline]] std::size_t probe_mask_runtime(std::uintptr_t ptr, std::size_t align)
{
    return alignment_padding<true>(ptr, align);
}
extern "C" [[gnu::noinline]] std::size_t probe_mod_constant(std::uintptr_t ptr)
{
    return alignment_padding<false>(ptr, 64);
}
extern "C" [[gnu::noinline]] std::size_t probe_mask_constant(std::uintptr_t ptr)
{
    return alignment_padding<true>(ptr, 64);
}

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

template<ChunkLayout Layout>
void validate_chunks()
{
    CountingMemoryResource stats;
    {
        ChunkPool<Layout> pool(4, stats);
        std::array<void*, 40> ptrs{};
        std::unordered_set<void*> live;
        for (auto& ptr : ptrs)
        {
            ptr = pool.allocate();
            require(reinterpret_cast<std::uintptr_t>(ptr) % 16 == 0, "experimental chunk alignment");
            require(live.insert(ptr).second, "experimental chunk overlap");
            *static_cast<std::byte*>(ptr) = std::byte{42};
        }
        for (auto ptr : ptrs)
            require(*static_cast<std::byte*>(ptr) == std::byte{42}, "experimental chunk relocation");
        for (auto ptr : ptrs)
            pool.deallocate(ptr);
        for (auto iter = ptrs.rbegin(); iter != ptrs.rend(); ++iter)
            require(pool.allocate() == *iter, "experimental LIFO");
        require(stats.allocation_count == 10, "experimental chunk growth");
    }
    require(stats.current_allocated_bytes == 0 && stats.deallocation_count == 10,
            "experimental chunk teardown");
}

template<class Arena>
void validate_arena()
{
    CountingMemoryResource stats;
    auto trace = requests(384, "mixed_align");
    trace[10] = {65536, 128};
    {
        Arena arena(1024, stats);
        std::vector<void*> allocations;
        for (auto request : trace)
        {
            auto* ptr = arena.allocate(request.bytes, request.alignment);
            require(ptr != nullptr && reinterpret_cast<std::uintptr_t>(ptr) % request.alignment == 0,
                    "experimental arena alignment");
            auto* data = static_cast<std::byte*>(ptr);
            data[0] = data[request.bytes - 1] = std::byte{83};
            allocations.push_back(ptr);
        }
        for (std::size_t i = 0; i < allocations.size(); ++i)
        {
            auto* data = static_cast<std::byte*>(allocations[i]);
            require(data[0] == std::byte{83} && data[trace[i].bytes - 1] == std::byte{83},
                    "experimental arena contents");
        }
    }
    require(stats.current_allocated_bytes == 0 && stats.allocation_count == stats.deallocation_count,
            "experimental arena teardown");
}

void validate()
{
    validate_chunks<ChunkLayout::Vector>();
    validate_chunks<ChunkLayout::Small>();
    validate_chunks<ChunkLayout::Intrusive>();
    validate_arena<ArenaAllocator>();
    validate_arena<ArenaVariant<false>>();
    validate_arena<ArenaVariant<true>>();
    validate_arena<ArenaVariant<false, false>>();
    validate_arena<ArenaVariant<false, true, false>>();

    const auto page = page_size();
    void* raw = ::operator new(page * 4, std::align_val_t(page));
    auto* buffer = ::new (raw) std::byte[page * 4];
    std::fill_n(buffer, page * 4, std::byte{55});
    auto* start = buffer + page - 1;
    const auto bytes = page + 2;
    const auto n = write_pages(start, bytes, page);
    const bool valid = n == 3 && buffer[page - 2] == std::byte{55} &&
        buffer[page - 1] == std::byte{0} && buffer[page] == std::byte{0} &&
        buffer[2 * page] == std::byte{0} && buffer[2 * page + 1] == std::byte{55};
    ::operator delete(raw, std::align_val_t(page));
    require(valid, "pretouch first and last partial pages");
    std::cout << "Validated experimental ownership, capacity, alignment, LIFO, preserved contents and page boundaries\n";
}

std::uint64_t rss_bytes()
{
    std::ifstream data("/proc/self/statm");
    std::uint64_t vm = 0, resident = 0;
    data >> vm >> resident;
    return resident * page_size();
}

rusage usage()
{
    rusage result{};
    if (::getrusage(RUSAGE_SELF, &result) != 0)
        throw std::runtime_error("getrusage");
    return result;
}

template<bool Touch>
void prefault(bool reserve, bool mmap_backend, std::size_t count, std::size_t capacity,
              std::size_t bytes, std::size_t chunk)
{
    require(count <= capacity, "invalid utilization");
    MmapResource mapping;
    std::pmr::memory_resource& backend = mmap_backend ? static_cast<std::pmr::memory_resource&>(mapping)
                                                     : *std::pmr::new_delete_resource();
    CountingMemoryResource stats(backend);
    PretouchMemoryResource<Touch, true> resource(stats);
    FixedBlockPool pool(bytes, 16, chunk, resource, CapacityPolicy::Growable);
    std::vector<void*> ptrs(count);
    const auto order = indices(count, "random");

    struct Row
    {
        const char* name;
        std::int64_t ns, touch_ns;
        long minor, major, peak_rss;
        std::size_t rss, allocations, deallocations, cumulative, held, peak, live, touched;
    };
    std::array<Row, 8> rows{};
    std::size_t number = 0;
    auto phase = [&](const char* name, std::size_t live, auto work)
    {
        const auto faults = usage();
        const auto prior_touch = resource.touch_ns;
        const auto prior_touched = resource.touched_pages;
        const auto start = Clock::now();
        work();
        const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        const auto after = usage();
        rows[number++] = {name, ns, resource.touch_ns - prior_touch,
            after.ru_minflt - faults.ru_minflt, after.ru_majflt - faults.ru_majflt,
            after.ru_maxrss * 1024, rss_bytes(), stats.allocation_count, stats.deallocation_count,
            stats.total_allocated_bytes, stats.current_allocated_bytes, stats.peak_allocated_bytes,
            live, resource.touched_pages - prior_touched};
    };

    phase("reserve", 0, [&] { if (reserve) pool.reserve_blocks(capacity); });
    phase("allocate", count * bytes, [&] {
        for (auto& ptr : ptrs)
            ptr = pool.allocate();
        benchmark::ClobberMemory();
    });
    phase("first_write", count * bytes, [&] { for (auto ptr : ptrs) touch(ptr); });
    phase("sequential", count * bytes, [&] { for (auto ptr : ptrs) touch(ptr); });
    phase("random", count * bytes, [&] { for (auto index : order) touch(ptrs[index]); });
    phase("free_list_population", 0, [&] { for (auto ptr : ptrs) pool.deallocate(ptr); });
    phase("warm_reuse", 0, [&] {
        for (std::size_t i = 0; i < count; ++i)
        {
            auto* ptr = pool.allocate();
            benchmark::DoNotOptimize(ptr);
            pool.deallocate(ptr);
        }
    });
    phase("release", 0, [&] { pool.release(); });

    std::cout << "backend,reserve,touch,count,capacity,block,chunk,phase,ns,touch_ns,minor,major,total_faults,"
                 "rss_bytes,peak_rss_bytes,allocation_count,deallocation_count,total_allocated_bytes,"
                 "current_allocated_bytes,peak_allocated_bytes,current_live_payload_bytes,touched_pages\n";
    for (const auto& row : rows)
    {
        std::cout << (mmap_backend ? "mmap" : "new_delete") << ',' << reserve << ',' << Touch
                  << ',' << count << ',' << capacity << ',' << bytes << ',' << chunk << ','
                  << row.name << ',' << row.ns << ',' << row.touch_ns << ',' << row.minor
                  << ',' << row.major << ',' << row.minor + row.major << ',' << row.rss << ','
                  << row.peak_rss << ',' << row.allocations << ',' << row.deallocations << ','
                  << row.cumulative << ',' << row.held << ',' << row.peak << ',' << row.live
                  << ',' << row.touched << '\n';
    }
    require(stats.current_allocated_bytes == 0 && stats.allocation_count == stats.deallocation_count,
            "prefault phase teardown");
}

template<ChunkLayout Layout>
void chunk_memory()
{
    for (auto count : {1U, 2U, 4U, 5U, 8U, 16U, 64U, 256U, 1024U})
    {
        CountingMemoryResource stats;
        ChunkPool<Layout> pool(16, stats);
        std::size_t descriptorAllocations = 0;
        auto previousCapacity = pool.descriptor_capacity();
        for (std::size_t i = 0; i < count * 16; ++i)
        {
            (void)pool.allocate();
            auto capacity = pool.descriptor_capacity();
            if (capacity != previousCapacity)
            {
                ++descriptorAllocations;
                previousCapacity = capacity;
            }
        }
        auto descriptors = pool.descriptor_capacity();
        const auto separate = Layout == ChunkLayout::Small && descriptors <= 4 ? 0 : descriptors;
        std::cout << name(Layout) << ',' << count << ',' << sizeof(pool) << ',' << sizeof(ChunkStorage<Layout>)
                  << ',' << descriptors << ',' << separate * sizeof(mycppcontainer::detail::PoolChunk)
                  << ',' << (Layout == ChunkLayout::Intrusive ? ChunkStorage<ChunkLayout::Intrusive>::header_bytes(16) : 0)
                  << ',' << descriptorAllocations << ',' << stats.allocation_count
                  << ',' << stats.current_allocated_bytes << ',' << count * 1024 << '\n';
    }
}

void arena_memory(std::string_view mix, std::size_t initial, std::size_t count)
{
    CountingMemoryResource stats(*std::pmr::new_delete_resource(), true);
    ArenaAllocator arena(initial, stats);
    const auto trace = requests(count, mix);
    std::size_t next = initial, ordinary = 0, large = 0, ordinaryBytes = 0, largeBytes = 0;
    std::size_t padding = 0, oldTails = 0, endOffset = 0, activeSize = 0;
    std::uintptr_t activeBase = 0;
    for (auto request : trace)
    {
        const auto prev = stats.allocation_count;
        auto* ptr = arena.allocate(request.bytes, request.alignment);
        const auto address = reinterpret_cast<std::uintptr_t>(ptr);
        if (request.bytes > next)
        {
            require(stats.allocation_count == prev + 1 && stats.events.back().bytes == request.bytes &&
                    stats.events.back().alignment == request.alignment, "large path model disagreement");
            require(stats.events.back().address == address, "large allocation base");
            ++large;
            largeBytes += request.bytes;
        }
        else
        {
            if (stats.allocation_count != prev)
            {
                require(stats.allocation_count == prev + 1 && stats.events.back().bytes == next &&
                        stats.events.back().alignment == request.alignment, "ordinary path model disagreement");
                oldTails += activeSize - endOffset;
                activeSize = next;
                next = mycppcontainer::detail::grow_arena_slab_size(next);
                activeBase = stats.events.back().address;
                endOffset = 0;
                ordinaryBytes += activeSize;
                ++ordinary;
            }
            require(address >= activeBase && address - activeBase >= endOffset,
                    "ordinary allocation offset");
            const auto offset = address - activeBase;
            require(offset <= activeSize && request.bytes <= activeSize - offset,
                    "ordinary allocation bounds");
            padding += offset - endOffset;
            endOffset = offset + request.bytes;
        }
    }
    const auto held = stats.current_allocated_bytes;
    const auto remaining = activeSize - endOffset;
    require(held == payload(trace) + padding + oldTails + remaining, "arena capacity accounting");
    arena.reset();
    const auto retained = stats.current_allocated_bytes;
    arena.release();
    require(stats.current_allocated_bytes == 0, "arena release accounting");
    std::cout << "mix,initial,requests,requested_bytes,current_live_payload_bytes,peak_live_payload_bytes,"
                 "allocation_count,deallocation_count,ordinary_slabs,large_slabs,ordinary_bytes,large_bytes,"
                 "padding_bytes,old_tail_bytes,current_tail_bytes,total_allocated_bytes,current_allocated_bytes,"
                 "peak_allocated_bytes,retained_after_reset\n";
    const auto bytes = payload(trace);
    std::cout << mix << ',' << initial << ',' << count << ',' << bytes << ',' << bytes << ',' << bytes
              << ',' << stats.allocation_count << ',' << stats.deallocation_count << ',' << ordinary
              << ',' << large << ',' << ordinaryBytes << ',' << largeBytes << ',' << padding
              << ',' << oldTails << ',' << remaining << ',' << stats.total_allocated_bytes << ','
              << held << ',' << stats.peak_allocated_bytes << ',' << retained << '\n';
}

void pool_memory(std::size_t bytes, std::size_t alignment, std::size_t chunk, std::size_t live, bool reserve)
{
    CountingMemoryResource stats;
    FixedBlockPool pool(bytes, alignment, chunk, stats, CapacityPolicy::Growable);
    if (reserve)
        pool.reserve_blocks(live * 2);
    std::vector<void*> slots(live);
    for (auto& ptr : slots)
        ptr = pool.allocate();
    const auto capacity = pool.capacity_blocks();
    const auto held = stats.current_allocated_bytes;
    const auto chunks = pool.chunk_count();
    const auto stride = pool.stride();
    for (auto* ptr : slots)
        pool.deallocate(ptr);
    const auto prev = stats.allocation_count;
    for (auto& ptr : slots)
        ptr = pool.allocate();
    require(stats.allocation_count == prev, "expected free list reuse");
    pool.release();
    require(stats.current_allocated_bytes == 0, "pool release accounting");
    std::cout << "block_size,alignment,chunk,reserve,live_blocks,capacity_blocks,chunk_count,stride,"
                 "requested_bytes,current_live_payload_bytes,peak_live_payload_bytes,internal_padding_bytes,"
                 "unused_block_bytes,allocation_count,deallocation_count,total_allocated_bytes,"
                 "current_allocated_bytes,peak_allocated_bytes,reused_blocks\n";
    std::cout << bytes << ',' << pool.alignment() << ',' << chunk << ',' << reserve << ',' << live
              << ',' << capacity << ',' << chunks << ',' << stride << ',' << bytes * live
              << ',' << bytes * live << ',' << bytes * live << ',' << (stride - bytes) * live
              << ',' << (capacity - live) * stride << ',' << stats.allocation_count
              << ',' << stats.deallocation_count << ',' << stats.total_allocated_bytes << ','
              << held << ',' << stats.peak_allocated_bytes << ',' << live << '\n';
}

template<bool Double>
void growth_memory(std::size_t initial, std::size_t count)
{
    CountingMemoryResource stats;
    std::size_t held;
    {
        ArenaVariant<false, true, Double> arena(initial, stats);
        for (std::size_t i = 0; i < count; ++i)
            (void)arena.allocate(64, 16);
        held = stats.current_allocated_bytes;
    }
    require(stats.current_allocated_bytes == 0, "experimental growth accounting");
    std::cout << (Double ? "double" : "fixed") << ',' << initial << ',' << count << ','
              << stats.allocation_count << ',' << held << ',' << stats.peak_allocated_bytes
              << ',' << count * 64 << ',' << held - count * 64 << '\n';
}

template<class Fn>
void sample(std::vector<std::int64_t>& samples, Fn operation)
{
    const auto start = Clock::now();
    operation();
    const auto end = Clock::now();
    samples.push_back(std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count());
}

template<bool Touch>
void pool_tail(std::string_view kind, std::size_t count, std::vector<std::int64_t>& samples)
{
    PretouchMemoryResource<Touch> upstream;
    if (kind == "warm_pool")
    {
        FixedBlockPool pool(64, 16, 64, upstream, CapacityPolicy::Growable);
        auto* ptr = pool.allocate();
        pool.deallocate(ptr);
        for (std::size_t i = 0; i < count; ++i)
        {
            sample(samples, [&] { ptr = probe_fixed_alloc(pool); benchmark::DoNotOptimize(ptr); });
            pool.deallocate(ptr);
        }
        return;
    }

    const bool bump = kind == "pool_bump";
    const bool growth = kind.starts_with("growth_");
    const auto chunk = kind.starts_with("growth_chunk_")
        ? std::stoull(std::string(kind.substr(std::string_view("growth_chunk_").size()))) : 64;
    const bool reserved = kind.starts_with("reserved");
    const bool firstWrite = !bump && !growth;
    for (std::size_t i = 0; i < count;)
    {
        FixedBlockPool pool(64, 16, chunk, upstream, CapacityPolicy::Growable);
        if (bump || reserved)
            pool.reserve_blocks(reserved ? 256 : 64);
        if (growth)
            for (std::size_t j = 0; j < chunk; ++j)
                (void)pool.allocate();
        const auto batch = bump ? std::min<std::size_t>(64, count - i) : 1;
        for (std::size_t j = 0; j < batch; ++j)
        {
            sample(samples, [&] {
                auto* ptr = probe_fixed_alloc(pool);
                if (firstWrite)
                    touch(ptr);
                benchmark::DoNotOptimize(ptr);
            });
        }
        i += batch;
    }
}

struct alignas(mycppcontainer::detail::PoolChunk) DescriptorProbe
{
    std::array<std::byte, sizeof(mycppcontainer::detail::PoolChunk)> bytes{};
};

template<ChunkLayout Layout>
struct MetadataBatch
{
    Descriptors<Layout, DescriptorProbe> entries;
    void append() { benchmark::DoNotOptimize(&entries.emplace_back()); }
};

template<>
struct MetadataBatch<ChunkLayout::Intrusive>
{
    struct Node { Node* next; DescriptorProbe entry; };
    Node* head = nullptr;

    void append()
    {
        head = new Node{head, {}};
        benchmark::DoNotOptimize(head);
    }

    ~MetadataBatch()
    {
        while (head)
        {
            auto* node = head;
            head = node->next;
            delete node;
        }
    }
};

template<ChunkLayout Layout>
void metadata_phases(std::size_t count)
{
    constexpr std::size_t batch = 32;
    std::array<std::optional<MetadataBatch<Layout>>, batch> objects;
    for (std::size_t sampleIndex = 0; sampleIndex < 40; ++sampleIndex)
    {
        const auto start = Clock::now();
        for (auto& object : objects)
        {
            object.emplace();
            for (std::size_t i = 0; i < count; ++i)
                object->append();
        }
        const auto afterCreate = Clock::now();
        for (auto& object : objects)
            object.reset();
        const auto afterDestroy = Clock::now();
        std::cout << name(Layout) << ',' << count << ',' << sampleIndex << ',' << batch << ','
                  << std::chrono::duration_cast<std::chrono::nanoseconds>(afterCreate - start).count()
                  << ',' << std::chrono::duration_cast<std::chrono::nanoseconds>(afterDestroy - afterCreate).count()
                  << '\n';
    }
}

void tail(std::string_view kind, std::size_t count)
{
    std::vector<std::int64_t> samples;
    samples.reserve(count);
    if (kind == "clock")
    {
        for (std::size_t i = 0; i < count; ++i)
            sample(samples, [] { benchmark::ClobberMemory(); });
    }
    else if (kind == "arena_fast")
    {
        ArenaAllocator arena(4096);
        (void)arena.allocate(16, 16);
        for (std::size_t i = 0; i < count; ++i)
        {
            if (i % 256 == 0)
                arena.reset();
            sample(samples, [&] { benchmark::DoNotOptimize(probe_arena_alloc(arena, 16, 16)); });
        }
    }
    else if (kind.starts_with("arena"))
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            ArenaAllocator arena(256);
            (void)arena.allocate(256, 16);
            if (kind == "arena_growth")
                sample(samples, [&] { benchmark::DoNotOptimize(probe_arena_alloc(arena, 16, 16)); });
            else if (kind == "arena_large")
                sample(samples, [&] { benchmark::DoNotOptimize(probe_arena_alloc(arena, 8192, 64)); });
            else
            {
                (void)arena.allocate(512, 16);
                (void)arena.allocate(8192, 64);
                if (kind == "arena_reset")
                    sample(samples, [&] { arena.reset(); });
                else
                    sample(samples, [&] { arena.release(); });
            }
        }
    }
    else if (kind.ends_with("_on"))
        pool_tail<true>(kind, count, samples);
    else
        pool_tail<false>(kind, count, samples);

    std::cout << "sample,ns\n";
    for (std::size_t i = 0; i < samples.size(); ++i)
        std::cout << i << ',' << samples[i] << '\n';
}

template<class Arena, class Fn>
void arena_perf(std::string_view mix, std::size_t count, Fn allocate)
{
    auto trace = requests(256, mix);
    for (std::size_t i = 0; i < count; ++i)
    {
        Arena arena(4096);
        for (auto r : trace)
            benchmark::DoNotOptimize(allocate(arena, r.bytes, r.alignment));
    }
}

void fixed_perf(std::string_view kind, std::size_t count)
{
    if (kind == "arena_fixed" || kind == "arena_large_mix")
        arena_perf<ArenaAllocator>(kind == "arena_fixed" ? "fixed" : "large5", count, probe_arena_alloc);
    else if (kind == "large_first" || kind == "bump_first")
    {
        if (kind == "large_first")
            arena_perf<ArenaVariant<false>>("large5", count, probe_variant_large);
        else
            arena_perf<ArenaVariant<false, false>>("large5", count, probe_variant_bump);
    }
    else if (kind.starts_with("pretouch_"))
    {
        using A = PretouchMemoryResource<true>;
        using B = PretouchMemoryResource<false>;
        A on;
        B off;
        std::pmr::memory_resource& upstream = kind.ends_with("on")
            ? static_cast<std::pmr::memory_resource&>(on)
            : static_cast<std::pmr::memory_resource&>(off);
        for (std::size_t i = 0; i < count; ++i)
        {
            FixedBlockPool pool(64, 16, 256, upstream, CapacityPolicy::Growable);
            for (std::size_t j = 0; j < 256; ++j)
                touch(probe_fixed_alloc(pool));
        }
    }
    else if (kind == "object" || kind == "manual")
    {
        mycppcontainer::ObjectPool<ProbeObject> object(256);
        FixedBlockPool manual(64, 1, 256);
        for (std::size_t i = 0; i < count * 256; ++i)
        {
            if (kind == "object")
            {
                auto* ptr = probe_object_create(object);
                touch(ptr);
                probe_object_destroy(object, ptr);
            }
            else
            {
                auto* ptr = probe_manual_create(manual);
                touch(ptr);
                probe_manual_destroy(manual, ptr);
            }
        }
    }
    else if (kind == "mod" || kind == "mask")
    {
        auto trace = requests(256, "mixed_align");
        for (std::size_t i = 0; i < count; ++i)
            for (auto request : trace)
            {
                const auto address = reinterpret_cast<std::uintptr_t>(trace.data()) + request.bytes;
                auto pad = kind == "mod" ? probe_mod_runtime(address, request.alignment) :
                                           probe_mask_runtime(address, request.alignment);
                benchmark::DoNotOptimize(pad);
            }
    }
    else if (kind == "pmr_pool" || kind == "new")
    {
        std::pmr::unsynchronized_pool_resource resource;
        for (std::size_t i = 0; i < count * 256; ++i)
        {
            if (kind == "new")
            {
                void* ptr = RawNew::allocate(64, 16);
                benchmark::DoNotOptimize(ptr);
                RawNew::deallocate(ptr, 16);
            }
            else
            {
                void* ptr = resource.allocate(64, 16);
                benchmark::DoNotOptimize(ptr);
                resource.deallocate(ptr, 64, 16);
            }
        }
    }
    else
    {
        FixedBlockPool pool(64, 16, 256);
        for (std::size_t i = 0; i < count * 256; ++i)
        {
            auto* ptr = probe_fixed_alloc(pool);
            benchmark::DoNotOptimize(ptr);
            probe_fixed_free(pool, ptr);
        }
    }
    std::cout << "operations=" << count * 256 << '\n';
}

}

int main(int argc, char** argv)
{
    using namespace allocator_lab;
    try
    {
        if (argc == 2 && std::string_view(argv[1]) == "--version")
        {
            std::cout << "Google Benchmark " << LAB_BENCHMARK_VERSION << '\n';
            return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--validate")
            validate();
        else if (argc == 8 && std::string_view(argv[1]) == "--prefault")
        {
            const bool touch = std::string_view(argv[2]) == "on";
            const bool reserve = std::string_view(argv[3]) == "reserve";
            const bool mmap_backend = std::string_view(argv[4]) == "mmap";
            const auto capacity = std::stoull(argv[5]);
            const auto count = std::stoull(argv[6]);
            const auto bytes = std::stoull(argv[7]);
            if (touch)
                prefault<true>(reserve, mmap_backend, count, capacity, bytes, 1024);
            else
                prefault<false>(reserve, mmap_backend, count, capacity, bytes, 1024);
        }
        else if (argc == 2 && std::string_view(argv[1]) == "--chunks")
        {
            std::cout << "layout,chunks,pool_size,storage_size,descriptor_capacity,modeled_descriptor_heap,"
                         "header_and_padding_per_chunk,modeled_metadata_heap_allocations,"
                         "upstream_allocations,held_bytes,live_payload\n";
            chunk_memory<ChunkLayout::Vector>();
            chunk_memory<ChunkLayout::Small>();
            chunk_memory<ChunkLayout::Intrusive>();
        }
        else if (argc == 3 && std::string_view(argv[1]) == "--metadata-phases")
        {
            const auto chunks = std::stoull(argv[2]);
            std::cout << "layout,chunks,sample,sequences,create_ns_batch,destroy_ns_batch\n";
            metadata_phases<ChunkLayout::Vector>(chunks);
            metadata_phases<ChunkLayout::Small>(chunks);
            metadata_phases<ChunkLayout::Intrusive>(chunks);
        }
        else if (argc == 5 && std::string_view(argv[1]) == "--arena-memory")
            arena_memory(argv[2], std::stoull(argv[3]), std::stoull(argv[4]));
        else if (argc == 7 && std::string_view(argv[1]) == "--pool-memory")
            pool_memory(std::stoull(argv[2]), std::stoull(argv[3]), std::stoull(argv[4]),
                        std::stoull(argv[5]), std::string_view(argv[6]) == "reserve");
        else if (argc == 4 && std::string_view(argv[1]) == "--growth-memory")
        {
            const auto initial = std::stoull(argv[2]);
            const auto count = std::stoull(argv[3]);
            std::cout << "policy,initial,requests,allocations,held_bytes,peak_bytes,live_bytes,unused_bytes\n";
            growth_memory<true>(initial, count);
            growth_memory<false>(initial, count);
        }
        else if (argc == 4 && std::string_view(argv[1]) == "--tail")
            tail(argv[2], std::stoull(argv[3]));
        else if (argc == 4 && std::string_view(argv[1]) == "--perf")
            fixed_perf(argv[2], std::stoull(argv[3]));
        else
            throw std::invalid_argument("expected diagnostic command");
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
