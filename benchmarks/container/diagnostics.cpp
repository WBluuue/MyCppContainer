#include "benchmark_common.hpp"

#include <fstream>
#include <string>

namespace lab
{
namespace
{
struct Counts
{
    std::size_t construct{}, copyConstruct{}, moveConstruct{}, copyAssign{}, moveAssign{}, destroy{};
};

template<bool NothrowMove>
struct Probe
{
    static inline Counts counts{};
    int value;

    explicit Probe(int v) : value(v) { ++counts.construct; }
    Probe(const Probe& p) : value(p.value) { ++counts.copyConstruct; }
    Probe(Probe&& p) noexcept(NothrowMove) : value(std::exchange(p.value, -1)) { ++counts.moveConstruct; }
    Probe& operator=(const Probe& p)
    {
        ++counts.copyAssign;
        value = p.value;
        return *this;
    }
    Probe& operator=(Probe&& p) noexcept(NothrowMove)
    {
        ++counts.moveAssign;
        value = std::exchange(p.value, -1);
        return *this;
    }
    ~Probe() { ++counts.destroy; }
};

std::ofstream csv(const char* directory, const char* filename, const char* header)
{
    std::ofstream out(std::string(directory) + "/" + filename);
    require(out.is_open(), filename);
    out << header << '\n';
    return out;
}

template<typename S, typename T>
void layout(std::ostream& out, const char* label)
{
    typename S::C c;
    const auto inlineBytes = sizeof(T) * S::inlineCapacity;
    out << S::label << ',' << label << ',' << sizeof(T) << ',' << alignof(T) << ','
        << S::inlineCapacity << ',' << sizeof(c) << ',' << alignof(typename S::C) << ',' << c.capacity()
        << ',' << inlineBytes << ',' << sizeof(c) - inlineBytes << ',' << mode<S>(c) << '\n';
    require(c.capacity() == S::inlineCapacity && c.empty(), "initial capacity and size");
    if constexpr(S::sbo)
        require(mode<S>(c) == "inline", "inline placement");
}

template<typename E>
void layouts(std::ostream& out)
{
    using T = typename E::T;
    for_families<T>([&]<typename S>()
    {
        if constexpr(!S::sbo) layout<S, T>(out, E::label);
    });
    for_sbo_sizes<T>([&]<typename S>() { layout<S, T>(out, E::label); });
}

template<typename S, typename E>
void trajectory(std::ostream& out, bool preReserve)
{
    constexpr std::size_t n = 4096;
    typename S::C c;
    const auto step = [&](std::size_t old, auto oldMode, const char* event)
    {
        out << S::label << ',' << E::label << ',' << S::inlineCapacity << ','
            << (preReserve ? "reserve_4096" : "natural") << ',' << event << ',' << c.size()
            << ',' << old << ',' << c.capacity() << ',' << oldMode << ',' << mode<S>(c)
            << ',' << (old != c.capacity() && mode<S>(c) == "heap" ? 1 : 0) << '\n';
    };
    step(c.capacity(), mode<S>(c), "initial");
    if(preReserve)
    {
        const auto old = c.capacity();
        const auto oldMode = mode<S>(c);
        c.reserve(n);
        step(old, oldMode, "reserve");
    }
    for(std::size_t i = 0; i < n; ++i)
    {
        const auto old = c.capacity();
        const auto oldMode = mode<S>(c);
        E::append(c, i);
        if(old != c.capacity()) step(old, oldMode, "append");
    }
    check<E>(c, n);
}

enum class CountOp { Natural, ReserveAppend, Grow, Reserve, CopyCtor, CopyAssign, MoveCtor, MoveAssign };

template<typename S, bool Noexcept>
void count(std::ostream& out, CountOp op, std::size_t n, std::size_t sourceReserve,
           std::size_t targetSize, std::size_t targetReserve, const char* scenario)
{
    using T = Probe<Noexcept>;
    using C = typename S::C;
    std::optional<C> source;
    std::optional<C> target;
    const auto fill = [](C& c, std::size_t size)
    {
        while(c.size() < size) c.emplace_back(static_cast<int>(c.size() + 1));
    };
    const bool appends = op <= CountOp::Reserve;
    const bool ctor = op == CountOp::CopyCtor || op == CountOp::MoveCtor;
    if(!appends)
    {
        source.emplace();
        source->reserve(sourceReserve);
        fill(*source, n);
    }
    if(!ctor)
    {
        target.emplace();
        target->reserve(targetReserve);
        fill(*target, targetSize);
    }
    const auto sourceMode = source ? mode<S>(*source) : std::string_view{};
    const auto targetMode = target ? mode<S>(*target) : std::string_view{};
    const auto sourceCap = source ? source->capacity() : 0;
    const auto targetCap = target ? target->capacity() : 0;
    const auto sourceAddress = source ? reinterpret_cast<std::uintptr_t>(source->data()) : 0;
    const auto targetAddress = target ? reinterpret_cast<std::uintptr_t>(target->data()) : 0;

    T::counts = {};
    std::size_t growth = 0;
    constexpr std::array names{"append_natural", "reserve_then_append", "append_one", "reserve_grow",
                               "copy_construct", "copy_assign", "move_construct", "move_assign"};
    switch(op)
    {
        case CountOp::ReserveAppend:
            target->reserve(n);
            growth += target->capacity() != targetCap;
            [[fallthrough]];
        case CountOp::Natural:
            for(std::size_t i = 0; i < n; ++i)
            {
                const auto before = target->capacity();
                target->emplace_back(static_cast<int>(i + 1));
                growth += target->capacity() != before;
            }
            break;
        case CountOp::Grow:
            require(target->size() == target->capacity(), "count growth starts full");
            target->emplace_back(static_cast<int>(targetSize + 1));
            growth = target->capacity() != targetCap;
            break;
        case CountOp::Reserve:
            target->reserve(n);
            growth = target->capacity() != targetCap;
            break;
        case CountOp::CopyCtor: target.emplace(*source); break;
        case CountOp::CopyAssign: *target = *source; break;
        case CountOp::MoveCtor: target.emplace(std::move(*source)); break;
        case CountOp::MoveAssign: *target = std::move(*source); break;
    }
    const auto done = T::counts;
    const auto expected = op == CountOp::Grow ? targetSize + 1 : op == CountOp::Reserve ? targetSize : n;
    require(target->size() == expected, "count result size");
    for(std::size_t i = 0; i < expected; ++i)
        require((*target)[i].value == static_cast<int>(i + 1), "count result value");

    const auto resultAddress = reinterpret_cast<std::uintptr_t>(target->data());
    const bool takeover = sourceAddress != 0 && sourceMode == "heap" && resultAddress == sourceAddress &&
                          (op == CountOp::MoveCtor || op == CountOp::MoveAssign);
    // For copy/move cases, infer heap replacement only when the destination's resulting ownership proves it.
    const bool newHeap = mode<S>(*target) == "heap" && !takeover && resultAddress != targetAddress;
    const bool releasedHeap = targetMode == "heap" && resultAddress != targetAddress;
    out << S::label << ',' << (Noexcept ? "probe_nothrow_move" : "probe_potentially_throwing_move")
        << ',' << S::inlineCapacity << ',' << names[static_cast<unsigned>(op)] << ',' << scenario << ','
        << n << ',' << sourceMode << ',' << sourceCap << ',' << targetMode << ',' << targetSize << ','
        << targetCap << ',' << mode<S>(*target) << ',' << target->size() << ',' << target->capacity() << ',';
    if(source) out << source->size() << ',' << source->capacity() << ',' << mode<S>(*source);
    else out << ",,";
    out << ',' << done.construct << ',' << done.copyConstruct << ',' << done.moveConstruct
        << ',' << done.copyAssign << ',' << done.moveAssign << ',' << done.destroy
        << ',' << takeover << ',' << releasedHeap << ',' << (appends ? growth : newHeap)
        << ",measured_object_ops,inferred_heap_acquisition_or_growth\n";
}

template<typename S, bool Noexcept>
void counts(std::ostream& out)
{
    count<S, Noexcept>(out, CountOp::Natural, 64, 0, 0, 0, "natural");
    count<S, Noexcept>(out, CountOp::ReserveAppend, 64, 0, 0, 0, "reserved");
    count<S, Noexcept>(out, CountOp::Grow, 32, 0, 32, 32, "full_heap");
    count<S, Noexcept>(out, CountOp::Reserve, 65, 0, 32, 32, "full_heap");
    if constexpr(S::sbo) count<S, Noexcept>(out, CountOp::Grow, 8, 0, 8, 0, "full_inline");
    for(auto n : {4, 64})
    {
        count<S, Noexcept>(out, CountOp::CopyCtor, n, n, 0, 0, "normal");
        count<S, Noexcept>(out, CountOp::CopyAssign, n, n, 2, n, "sufficient");
        count<S, Noexcept>(out, CountOp::CopyAssign, n, n, 2, 0, "nonempty_target");
        count<S, Noexcept>(out, CountOp::CopyAssign, n, n, 0, 0, "empty_target");
        count<S, Noexcept>(out, CountOp::MoveCtor, n, n, 0, 0, "normal");
        count<S, Noexcept>(out, CountOp::MoveAssign, n, n, 0, 0, "empty_target");
        count<S, Noexcept>(out, CountOp::MoveAssign, n, n, 2, 0, "nonempty_target");
        count<S, Noexcept>(out, CountOp::MoveAssign, n, n, 2, 32, "heap_target");
    }
    if constexpr(S::sbo)
    {
        count<S, Noexcept>(out, CountOp::CopyCtor, 4, 32, 0, 0, "small_heap_source");
        count<S, Noexcept>(out, CountOp::CopyAssign, 4, 32, 2, 0, "small_heap_source");
        count<S, Noexcept>(out, CountOp::CopyAssign, 4, 4, 2, 32, "heap_target");
        count<S, Noexcept>(out, CountOp::MoveAssign, 4, 32, 2, 0, "small_heap_source");
    }
}
}

void write_diagnostics(const char* directory)
{
    auto objectLayout = csv(directory, "object_layout.csv",
        "container,element_type,element_size,element_alignment,inline_capacity,container_size,"
        "container_alignment,initial_capacity,theoretical_inline_bytes,other_bytes_including_padding,initial_mode");
    layouts<Int>(objectLayout);
    layouts<U64>(objectLayout);
    layouts<B64>(objectLayout);
    layouts<B256>(objectLayout);
    layouts<ShortString>(objectLayout);
    layouts<Unique>(objectLayout);
    for_families<Probe<true>>([&]<typename S>() { layout<S, Probe<true>>(objectLayout, "probe_nothrow_move"); });

    auto growth = csv(directory, "capacity_growth.csv",
        "container,element_type,inline_capacity,policy,event,size,old_capacity,new_capacity,old_mode,new_mode,"
        "inferred_heap_growth_events");
    for_families<int>([&]<typename S>()
    {
        trajectory<S, Int>(growth, false);
        trajectory<S, Int>(growth, true);
    });
    for_families<Blob64>([&]<typename S>()
    {
        trajectory<S, B64>(growth, false);
        trajectory<S, B64>(growth, true);
    });

    auto operations = csv(directory, "operation_counts.csv",
        "container,element_type,inline_capacity,operation,scenario,request_or_source_size,source_mode_before,"
        "source_capacity_before,target_mode_before,target_size_before,target_capacity_before,target_mode_after,"
        "target_size_after,target_capacity_after,source_size_after,source_capacity_after,source_mode_after,"
        "construct,copy_construct,move_construct,copy_assign,move_assign,destroy,observed_heap_takeover,"
        "observed_target_heap_address_replacement,inferred_heap_acquisitions_or_growth,object_counts_basis,allocation_counts_basis");
    for_families<Probe<true>>([&]<typename S>() { counts<S, true>(operations); });
    for_families<Probe<false>>([&]<typename S>() { counts<S, false>(operations); });

    auto strings = csv(directory, "string_layout.csv", "length,sizeof_string,data_inside_string_object");
    for(auto n : {8, 128})
    {
        const std::string s(n, 'x');
        strings << n << ',' << sizeof(s) << ',' << inside_object(s, s.data()) << '\n';
    }
}
}
