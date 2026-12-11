#pragma once

#include <benchmark/benchmark.h>
#include <llvm/ADT/SmallVector.h>
#include <mycppcontainer/small_vector.hpp>
#include <mycppcontainer/vector.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace lab
{
enum class Family { Std, Vector, Small, LLVM };
constexpr std::array families{"std", "vector", "small", "llvm"};

template<std::size_t Words>
struct Blob
{
    std::array<std::uint64_t, Words> words;
};
using Blob64 = Blob<8>;
using Blob256 = Blob<32>;
static_assert(sizeof(Blob64) == 64 && std::is_trivially_copyable_v<Blob64>);
static_assert(sizeof(Blob256) == 256 && std::is_trivially_copyable_v<Blob256>);

template<typename Element, std::string_view::size_type StringLength = 0>
struct Input
{
    using T = Element;
    static constexpr std::size_t length = StringLength;
    static constexpr const char* label = []
    {
        if constexpr(std::is_same_v<T, int>) return "int";
        else if constexpr(std::is_same_v<T, std::uint64_t>) return "u64";
        else if constexpr(std::is_same_v<T, Blob64>) return "blob64";
        else if constexpr(std::is_same_v<T, Blob256>) return "blob256";
        else if constexpr(std::is_same_v<T, std::unique_ptr<int>>) return "unique_int";
        else
        {
            static_assert(std::is_same_v<T, std::string>);
            return length == 8 ? "string8" : "string128";
        }
    }();

    template<typename C>
    static void append(C& c, std::size_t i)
    {
        if constexpr(std::is_same_v<T, std::string>)
            c.emplace_back(length, static_cast<char>('a' + i % 26));
        else if constexpr(std::is_same_v<T, std::unique_ptr<int>>)
            c.emplace_back(std::make_unique<int>(static_cast<int>(i + 1)));
        else if constexpr(std::is_same_v<T, Blob64> || std::is_same_v<T, Blob256>)
        {
            T value;
            value.words.fill(i + 1);
            c.emplace_back(value);
        }
        else
            c.emplace_back(static_cast<T>(i + 1));
    }

    static bool equal(const T& value, std::size_t i)
    {
        if constexpr(std::is_same_v<T, std::string>)
            return value.size() == length &&
                   value.find_first_not_of(static_cast<char>('a' + i % 26)) == std::string::npos;
        else if constexpr(std::is_same_v<T, std::unique_ptr<int>>)
            return value && *value == static_cast<int>(i + 1);
        else if constexpr(std::is_same_v<T, Blob64> || std::is_same_v<T, Blob256>)
        {
            for(auto word : value.words)
                if(word != i + 1) return false;
            return true;
        }
        else
            return value == static_cast<T>(i + 1);
    }
};

using Int = Input<int>;
using U64 = Input<std::uint64_t>;
using B64 = Input<Blob64>;
using B256 = Input<Blob256>;
using ShortString = Input<std::string, 8>;
using LongString = Input<std::string, 128>;
using Unique = Input<std::unique_ptr<int>>;

template<typename T, Family F, std::size_t N>
struct Setup
{
    static constexpr bool sbo = F == Family::Small || F == Family::LLVM;
    static constexpr std::size_t inlineCapacity = sbo ? N : 0;
    static constexpr auto family = F;
    static constexpr auto label = families[static_cast<std::size_t>(F)];
    using C = std::conditional_t<F == Family::Std, std::vector<T>,
              std::conditional_t<F == Family::Vector, mycppcontainer::Vector<T>,
              std::conditional_t<F == Family::Small, mycppcontainer::SmallVector<T, N>,
                                           llvm::SmallVector<T, N>>>>;
};

template<typename T, std::size_t N = 8, typename Fn>
void for_families(Fn run)
{
    run.template operator()<Setup<T, Family::Std, N>>();
    run.template operator()<Setup<T, Family::Vector, N>>();
    run.template operator()<Setup<T, Family::Small, N>>();
    run.template operator()<Setup<T, Family::LLVM, N>>();
}

template<typename T, typename Fn>
void for_sbo_sizes(Fn run)
{
    const auto both = [&]<std::size_t N>()
    {
        run.template operator()<Setup<T, Family::Small, N>>();
        run.template operator()<Setup<T, Family::LLVM, N>>();
    };
    both.template operator()<1>();
    both.template operator()<2>();
    both.template operator()<4>();
    both.template operator()<8>();
    both.template operator()<16>();
    both.template operator()<32>();
    both.template operator()<64>();
}

inline void require(bool ok, std::string_view reason)
{
    if(!ok)
    {
        std::cerr << "Benchmark fixture failed: " << reason << '\n';
        std::abort();
    }
}

template<typename C>
bool inside_object(const C& object, const void* address)
{
    const auto base = reinterpret_cast<std::uintptr_t>(&object);
    const auto candidate = reinterpret_cast<std::uintptr_t>(address);
    return candidate >= base && candidate - base < sizeof(C);
}

template<typename S>
std::string_view mode(const typename S::C& c)
{
    if constexpr(S::sbo)
        return inside_object(c, c.data()) ? "inline" : "heap";
    else
        return c.capacity() == 0 ? "unallocated" : "heap";
}

template<typename E, typename C>
void append(C& c, std::size_t n)
{
    for(std::size_t i = c.size(); i < n; ++i)
        E::append(c, i);
}

template<typename E, typename C>
void check(const C& c, std::size_t n)
{
    require(c.size() == n && c.capacity() >= n, "size/capacity");
    for(std::size_t i = 0; i < n; ++i)
        require(E::equal(c[i], i), "element value");
}

template<typename C>
void observe(const C& c)
{
    benchmark::DoNotOptimize(&c);
    benchmark::ClobberMemory();
}

struct Case
{
    const char* experiment;
    const char* operation;
    std::size_t n;
    std::string_view reserve;
    std::string_view source;
    std::string_view target;
    const char* scope;
};

struct Catalog
{
    bool validate;
    std::ostream& output;
    std::size_t count = 0;

    template<typename S, typename E, typename Run, typename Validate>
    void add(const Case& c, std::size_t batch, Run run, Validate verify)
    {
        using T = typename E::T;
        const auto name = std::string(c.experiment) + "/" + c.operation + "/" + S::label +
                          "/" + E::label + "/N" + std::to_string(S::inlineCapacity) +
                          "/n" + std::to_string(c.n) + "/" + std::string(c.reserve) +
                          "/" + std::string(c.source) + "/" + std::string(c.target);
        if(validate)
        {
            verify();
            output << name << ',' << c.experiment << ',' << c.operation << ',' << S::label
                   << ',' << E::label << ',' << sizeof(T) << ',' << E::length << ','
                   << S::inlineCapacity << ',' << c.n << ',' << c.reserve << ',' << c.source
                   << ',' << c.target << ',' << c.scope << ',' << batch << '\n';
        }
        else
        {
            benchmark::RegisterBenchmark(name.c_str(), run)->Unit(benchmark::kNanosecond);
        }
        ++count;
    }
};

constexpr std::size_t batchSize = 16;

template<typename Fixture, typename Prepare, typename Execute, typename Finish>
void batches(benchmark::State& state, Prepare prepare, Execute execute, Finish finish)
{
    std::array<Fixture, batchSize> group;
    for(auto _ : state)
    {
        state.PauseTiming();
        for(auto& fixture : group) prepare(fixture);
        state.ResumeTiming();
        for(auto& fixture : group) execute(fixture);
        state.PauseTiming();
        for(auto& fixture : group) finish(fixture);
        state.ResumeTiming();
    }
    state.SetItemsProcessed(state.iterations() * batchSize);
}

void register_append(Catalog&);
void register_transfer(Catalog&);
void register_read(Catalog&);
void write_diagnostics(const char* directory);
}
