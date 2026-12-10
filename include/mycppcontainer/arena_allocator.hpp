#pragma once

#include<mycppcontainer/detail/pool_chunk.hpp>
#include<mycppcontainer/small_vector.hpp>

#include<bit>
#include<cstdint>
#include<memory_resource>
#include<new>
#include<stdexcept>
#include<utility>

namespace mycppcontainer
{

class ArenaAllocator
{
private:
    const std::size_t initial_slab_size_;
    // The caller keeps the upstream alive until the arena is destroyed.
    std::pmr::memory_resource* const upstream_;
    SmallVector<detail::PoolChunk,4> slabs_;
    std::byte* cursor_{nullptr};
    std::byte* end_{nullptr};

    void* try_allocate(std::size_t bytes,std::size_t alignment) noexcept
    {
        if(cursor_==end_)
        {
            return nullptr;
        }

        const auto address=reinterpret_cast<std::size_t>(cursor_);
        const std::size_t remainder=address%alignment;
        const std::size_t padding=remainder==0?0:alignment-remainder;
        const auto remaining=static_cast<std::size_t>(end_-cursor_);
        if(padding>remaining || bytes>remaining-padding)
        {
            return nullptr;
        }

        auto* storage=cursor_+padding;
        cursor_=storage+bytes;
        return storage;
    }

public:
    explicit ArenaAllocator(std::size_t initialSlabSize=4096,
                            std::pmr::memory_resource& upstream=*std::pmr::new_delete_resource())
        :initial_slab_size_(initialSlabSize),upstream_(&upstream)
    {
        if(initialSlabSize==0)
        {
            throw std::invalid_argument("ArenaAllocator: slab size must be positive");
        }
        if(!std::in_range<std::ptrdiff_t>(initialSlabSize))
        {
            throw std::length_error("ArenaAllocator: slab size exceeds ptrdiff_t");
        }
    }

    ArenaAllocator(const ArenaAllocator&)=delete;
    ArenaAllocator& operator=(const ArenaAllocator&)=delete;
    ArenaAllocator(ArenaAllocator&&)=delete;
    ArenaAllocator& operator=(ArenaAllocator&&)=delete;

    void* allocate(std::size_t bytes,std::size_t alignment=alignof(std::max_align_t))
    {
        if(bytes==0)
        {
            throw std::invalid_argument("ArenaAllocator: byte count must be positive");
        }
        if(!std::has_single_bit(alignment))
        {
            throw std::invalid_argument("ArenaAllocator: alignment must be a power of two");
        }
        if(auto* storage=try_allocate(bytes,alignment))
        {
            return storage;
        }
        if(!slabs_.empty() || bytes>initial_slab_size_)
        {
            throw std::bad_alloc{};
        }

        auto& slab=slabs_.emplace_back(initial_slab_size_,alignment,*upstream_);
        cursor_=slab.data();
        end_=cursor_+slab.bytes();

        return try_allocate(bytes,alignment);
    }
};

}
