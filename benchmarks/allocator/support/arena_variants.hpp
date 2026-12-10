#pragma once

#include "workload.hpp"

#include <mycppcontainer/arena_allocator.hpp>

namespace allocator_lab
{

// Experimental controls share the production storage ownership and validation.
template<bool Mask, bool LargeFirst = true, bool Double = true>
class ArenaVariant
{
    std::size_t next_;
    std::pmr::memory_resource* resource_;
    mycppcontainer::SmallVector<mycppcontainer::detail::PoolChunk, 4> ordinary_;
    mycppcontainer::SmallVector<mycppcontainer::detail::PoolChunk, 4> large_;
    std::byte* cursor_ = nullptr;
    std::byte* end_ = nullptr;

    void* try_allocate(std::size_t bytes, std::size_t alignment)
    {
        if (cursor_ == end_)
            return nullptr;
        const auto address = reinterpret_cast<std::uintptr_t>(cursor_);
        const auto remainder = Mask ? (address & (alignment - 1)) : address % alignment;
        const auto padding = remainder == 0 ? 0 : alignment - remainder;
        const auto remaining = static_cast<std::size_t>(end_ - cursor_);
        if (padding > remaining || bytes > remaining - padding)
            return nullptr;
        auto* ptr = cursor_ + padding;
        cursor_ = ptr + bytes;
        return ptr;
    }

public:
    explicit ArenaVariant(std::size_t initial, std::pmr::memory_resource& resource =
                         *std::pmr::new_delete_resource())
        : next_(initial), resource_(&resource)
    {
        if (initial == 0 || initial > mycppcontainer::detail::arena_slab_size_limit)
            throw std::invalid_argument("invalid experimental arena size");
    }

    void* allocate(std::size_t bytes, std::size_t alignment)
    {
        if (bytes == 0 || !std::has_single_bit(alignment))
            throw std::invalid_argument("invalid experimental arena request");
        if (bytes > mycppcontainer::detail::arena_slab_size_limit)
            throw std::bad_alloc{};
        if constexpr (!LargeFirst)
        {
            if (auto* ptr = try_allocate(bytes, alignment))
                return ptr;
        }
        if (bytes > next_)
            return large_.emplace_back(bytes, alignment, *resource_).data();
        if constexpr (LargeFirst)
        {
            if (auto* ptr = try_allocate(bytes, alignment))
                return ptr;
        }
        auto& slab = ordinary_.emplace_back(next_, alignment, *resource_);
        cursor_ = slab.data();
        end_ = cursor_ + slab.bytes();
        if constexpr (Double)
            next_ = mycppcontainer::detail::grow_arena_slab_size(next_);
        return try_allocate(bytes, alignment);
    }
};

template<bool Mask>
inline std::size_t alignment_padding(std::uintptr_t address, std::size_t alignment)
{
    const auto remainder = Mask ? (address & (alignment - 1)) : address % alignment;
    return remainder == 0 ? 0 : alignment - remainder;
}

}
