#include "benchmark_common.hpp"

namespace lab
{
namespace
{
enum class Append { Natural, Reserved, Empty, Reuse, Spare, Noop, Boundary, Grow, ReserveGrow };

template<typename S, typename E>
void add_append(Catalog& catalog, Append op, std::size_t n)
{
    using C = typename S::C;
    using Slot = std::optional<C>;
    const bool isolated = op == Append::Spare || op == Append::Boundary ||
                          op == Append::Grow || op == Append::ReserveGrow;
    const bool growth = op == Append::Grow || op == Append::ReserveGrow;
    const char* operation = "";
    Case c{"B", operation, n, "none", "", "", "construct+append+destroy"};
    switch(op)
    {
        case Append::Natural: c.operation = "append_all"; break;
        case Append::Reserved: c.operation = "append_all"; c.reserve = "exact_request"; c.scope = "construct+reserve+append+destroy"; break;
        case Append::Empty: c.operation = "empty_lifetime"; c.scope = "construct+destroy"; break;
        case Append::Reuse: c.operation = "clear_refill"; c.reserve = "previous_fill"; c.scope = "clear+append"; break;
        case Append::Spare: c.operation = "append_spare"; c.reserve = "prepared"; c.scope = "append"; break;
        case Append::Noop: c = {"C", "reserve_noop", n, "prepared", "", "", "reserve"}; break;
        case Append::Boundary: c = {"C", "append_one", n, "N_minus_1", "inline", "", "single_append"}; break;
        case Append::Grow: c = {"C", "append_one", n, "full", "", "", "single_append"}; break;
        case Append::ReserveGrow: c = {"C", "reserve_grow", n, "full", "heap", "", "reserve"}; break;
    }

    if(op == Append::Grow)
        c.source = S::sbo && n == S::inlineCapacity ? "inline" : "heap";

    const auto prepare = [=](Slot& slot)
    {
        C& value = slot.emplace();
        if(op == Append::Spare || op == Append::Noop || op == Append::Reserved || growth)
            value.reserve(n);
        if(op == Append::Reuse || op == Append::Boundary || growth)
            append<E>(value, n);
        if(growth)
            require(value.size() == value.capacity() && value.capacity() == n &&
                    mode<S>(value) == c.source, "full fixture mode and exact starting capacity");
        if(op == Append::Boundary)
            require(value.capacity() == n + 1 && mode<S>(value) == "inline", "SBO last slot");
    };

    const auto execute = [=](C& value)
    {
        switch(op)
        {
            case Append::Noop: value.reserve(n); break;
            case Append::ReserveGrow: value.reserve(n + 1); break;
            case Append::Reuse: value.clear(); append<E>(value, n); break;
            case Append::Boundary:
            case Append::Grow: E::append(value, n); break;
            default: append<E>(value, n); break;
        }
        observe(value);
    };

    const auto validate = [=]
    {
        Slot slot;
        prepare(slot);
        const auto before = slot->capacity();
        execute(*slot);
        const auto expected = op == Append::Noop ? 0 :
                              n + (op == Append::Boundary || op == Append::Grow);
        check<E>(*slot, expected);
        if(growth) require(slot->capacity() > before && mode<S>(*slot) == "heap", "growth outcome");
        if(op == Append::Noop || op == Append::Reuse || op == Append::Boundary || op == Append::Spare)
            require(slot->capacity() == before, "unchanged capacity");
    };

    const std::size_t batch = isolated || op == Append::Empty || op == Append::Noop ? batchSize : 1;
    const auto run = [=](benchmark::State& state)
    {
        if(isolated)
        {
            batches<Slot>(state, prepare, [&](Slot& slot) { execute(*slot); },
                          [](Slot& slot) { slot.reset(); });
        }
        else if(op == Append::Reuse || op == Append::Noop)
        {
            Slot slot;
            prepare(slot);
            for(auto _ : state)
                for(std::size_t i = 0; i < batch; ++i) execute(*slot);
            state.SetItemsProcessed(state.iterations() * batch);
        }
        else
        {
            for(auto _ : state)
                for(std::size_t i = 0; i < batch; ++i)
                {
                    Slot slot;
                    prepare(slot);
                    execute(*slot);
                }
            state.SetItemsProcessed(state.iterations() * batch);
        }
    };
    catalog.add<S, E>(c, batch, run, validate);
}

template<typename E>
void append_grid(Catalog& catalog, std::initializer_list<std::size_t> sizes)
{
    for_families<typename E::T>([&]<typename S>()
    {
        for(auto n : sizes)
        {
            add_append<S, E>(catalog, Append::Natural, n);
            add_append<S, E>(catalog, Append::Reserved, n);
        }
    });
}
}

void register_append(Catalog& catalog)
{
    append_grid<Int>(catalog, {1, 2, 4, 7, 8, 9, 16, 32, 64, 128, 256, 1024, 4096});
    append_grid<U64>(catalog, {8, 9, 256});
    append_grid<B64>(catalog, {4, 8, 9, 256});
    append_grid<B256>(catalog, {8, 9, 256});
    append_grid<ShortString>(catalog, {4, 8, 9, 64});
    append_grid<LongString>(catalog, {4, 8, 9, 64});
    append_grid<Unique>(catalog, {4, 9, 64});

    for_families<int>([&]<typename S>()
    {
        add_append<S, Int>(catalog, Append::Empty, 0);
        for(auto n : {8, 64})
        {
            add_append<S, Int>(catalog, Append::Spare, n);
            add_append<S, Int>(catalog, Append::Reuse, n);
            add_append<S, Int>(catalog, Append::Noop, n);
        }
        add_append<S, Int>(catalog, Append::Grow, 32);
        add_append<S, Int>(catalog, Append::ReserveGrow, 32);
        if constexpr(!S::sbo)
            add_append<S, Int>(catalog, Append::Grow, 8);
    });
    for_sbo_sizes<int>([&]<typename S>()
    {
        add_append<S, Int>(catalog, Append::Boundary, S::inlineCapacity - 1);
        add_append<S, Int>(catalog, Append::Grow, S::inlineCapacity);
    });
    for_families<Blob64>([&]<typename S>()
    {
        add_append<S, B64>(catalog, Append::Grow, 32);
        add_append<S, B64>(catalog, Append::ReserveGrow, 32);
        add_append<S, B64>(catalog, Append::Grow, 8);
    });
}
}
