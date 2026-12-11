#include "benchmark_common.hpp"

using Small = mycppcontainer::SmallVector<std::uint64_t, 8>;
using Vector = mycppcontainer::Vector<std::uint64_t>;
using Llvm = llvm::SmallVector<std::uint64_t, 8>;

extern "C"
{
std::uint64_t lab_sum_small_index(const Small& c)
{
    std::uint64_t sum = 0;
    for(std::size_t i = 0; i < c.size(); ++i) sum += c[i];
    return sum;
}

std::uint64_t lab_sum_small_data(const Small& c)
{
    std::uint64_t sum = 0;
    for(std::size_t i = 0; i < c.size(); ++i) sum += c.data()[i];
    return sum;
}

std::uint64_t lab_sum_vector_index(const Vector& c)
{
    std::uint64_t sum = 0;
    for(std::size_t i = 0; i < c.size(); ++i) sum += c[i];
    return sum;
}

void lab_append_small(Small& c, std::uint64_t value) { c.emplace_back(value); }
void lab_append_vector(Vector& c, std::uint64_t value) { c.emplace_back(value); }
void lab_append_llvm(Llvm& c, std::uint64_t value) { c.emplace_back(value); }
}
