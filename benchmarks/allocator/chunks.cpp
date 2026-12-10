#include "support/chunks.hpp"
#include "support/workload.hpp"

#include <array>
#include <optional>

namespace allocator_lab
{
namespace
{

// A trivially movable proxy of the same size and alignment as PoolChunk.
struct alignas(mycppcontainer::detail::PoolChunk) Metadata
{
    std::size_t index;
    std::array<std::byte, sizeof(mycppcontainer::detail::PoolChunk) - sizeof(std::size_t)> rest{};
};

static_assert(sizeof(Metadata) == sizeof(mycppcontainer::detail::PoolChunk));

template<ChunkLayout Layout>
struct MetaSequence
{
    Descriptors<Layout, Metadata> fields;
    void append(std::size_t i) { benchmark::DoNotOptimize(&fields.emplace_back(Metadata{i})); }

    std::size_t sum() const
    {
        std::size_t total = 0;
        for (const auto& field : fields)
            total += field.index;
        return total;
    }
};

template<>
struct MetaSequence<ChunkLayout::Intrusive>
{
    struct Node { Metadata field; Node* next; };
    Node* head = nullptr;

    void append(std::size_t i)
    {
        head = new Node{Metadata{i}, head};
        benchmark::DoNotOptimize(head);
    }

    std::size_t sum() const
    {
        std::size_t total = 0;
        for (auto* node = head; node != nullptr; node = node->next)
            total += node->field.index;
        return total;
    }

    ~MetaSequence()
    {
        while (head != nullptr)
        {
            auto* node = head;
            head = node->next;
            delete node;
        }
    }
};

template<ChunkLayout Layout>
void metadata(benchmark::State& state, std::size_t count, std::string_view mode)
{
    if (mode == "traverse")
    {
        MetaSequence<Layout> sequence;
        for (std::size_t i = 0; i < count; ++i)
            sequence.append(i);
        for (auto _ : state)
        {
            benchmark::ClobberMemory();
            auto sum = sequence.sum();
            benchmark::DoNotOptimize(sum);
        }
        finish(state, count);
        return;
    }

    std::optional<MetaSequence<Layout>> sequence;
    for (auto _ : state)
    {
        state.PauseTiming();
        sequence.emplace();
        for (std::size_t i = 0; i + 1 < count; ++i)
            sequence->append(i);
        state.ResumeTiming();
        sequence->append(count - 1);
        state.PauseTiming();
        sequence.reset();
        state.ResumeTiming();
    }
    finish(state, 1);
}

template<ChunkLayout Layout>
void end_to_end(benchmark::State& state, std::string_view mode, std::size_t chunks)
{
    constexpr std::size_t chunk = 64;
    const auto count = chunk * chunks;
    if (mode == "density")
    {
        auto pools = std::make_unique<ChunkPool<Layout>[]>(chunks);
        const auto order = indices(chunks, "random");
        for (auto i : order)
            pools[i].deallocate(pools[i].allocate());

        for (auto _ : state)
            for (auto index : order)
            {
                auto* ptr = pools[index].allocate();
                benchmark::DoNotOptimize(ptr);
                pools[index].deallocate(ptr);
            }
        finish(state, chunks);
        return;
    }

    if (mode == "warm")
    {
        ChunkPool<Layout> pool(chunk);
        std::vector<void*> slots(count);
        const auto order = indices(count, "random");
        for (auto& ptr : slots)
            ptr = pool.allocate();
        for (auto i : order)
            pool.deallocate(slots[i]);
        for (auto _ : state)
        {
            for (auto& ptr : slots)
            {
                ptr = pool.allocate();
                benchmark::DoNotOptimize(ptr);
            }
            for (auto i : order)
                pool.deallocate(slots[i]);
        }
        finish(state, count, count * 64);
        return;
    }

    std::optional<ChunkPool<Layout>> pool;
    for (auto _ : state)
    {
        state.PauseTiming();
        pool.emplace(chunk);
        if (mode == "release")
            for (std::size_t i = 0; i < count; ++i)
                benchmark::DoNotOptimize(pool->allocate());
        state.ResumeTiming();
        if (mode == "release")
            pool->release();
        else
            for (std::size_t i = 0; i < count; ++i)
                benchmark::DoNotOptimize(pool->allocate());
        state.PauseTiming();
        pool.reset();
        state.ResumeTiming();
    }
    finish(state, mode == "release" ? 1 : count, count * 64);
}

template<ChunkLayout Layout>
void matrix()
{
    for (auto count : {1U, 2U, 4U, 5U, 8U, 16U, 64U, 256U, 1024U})
        add("C/meta_append/" + std::string(name(Layout)) + "/" + std::to_string(count),
            [=](benchmark::State& st) { metadata<Layout>(st, count, "append"); });

    for (auto count : {4U, 5U, 64U, 1024U})
        add("C/meta_traverse/" + std::string(name(Layout)) + "/" + std::to_string(count),
            [=](benchmark::State& st) { metadata<Layout>(st, count, "traverse"); });

    for (auto mode : {"fresh", "release", "warm", "density"})
        for (auto count : {4U, 5U, 64U})
            add("C/" + std::string(mode) + "/" + name(Layout) + "/" + std::to_string(count),
                [=](benchmark::State& st) { end_to_end<Layout>(st, mode, count); });
}

const bool registered = []
{
    matrix<ChunkLayout::Vector>();
    matrix<ChunkLayout::Small>();
    matrix<ChunkLayout::Intrusive>();
    return true;
}();

}
}
