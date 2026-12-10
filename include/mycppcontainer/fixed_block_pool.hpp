#pragma once

#include<mycppcontainer/detail/pool_chunk.hpp>
#include<mycppcontainer/small_vector.hpp>

#include<algorithm>
#include<bit>
#include<cstddef>
#include<limits>
#include<memory>
#include<memory_resource>
#include<new>
#include<stdexcept>

namespace mycppcontainer
{

class FixedBlockPool
{
private:
    struct FreeNode
    {
        FreeNode* next;
    };

    std::size_t block_size_;
    std::size_t alignment_;     //power of 2
    std::size_t stride_;
    std::size_t blocks_per_chunk_;

    // The caller keeps the upstream alive until the pool is destroyed.
    std::pmr::memory_resource* const upstream_;
    SmallVector<detail::PoolChunk,4> chunks_;
    std::byte* cursor_{nullptr};
    std::byte* end_{nullptr};
    FreeNode* free_head_{nullptr};

    void* allocate_slow()
    {
        if(!chunks_.empty())
        {
            throw std::bad_alloc{};
        }

        const std::size_t bytes=chunk_bytes();
        auto& chunk=chunks_.emplace_back(bytes,alignment_,*upstream_);
        // Establish an array for pointer arithmetic under the original C++20 PMR contract.
        auto* start=::new (static_cast<void*>(chunk.data())) std::byte[bytes];
        if(start==nullptr)
        {
            chunks_.pop_back();
            throw std::bad_alloc{};
        }

        end_=start+bytes;
        cursor_=start+stride_;
        return start;
    }

public:
    FixedBlockPool(std::size_t blockSize,std::size_t alignment,std::size_t blocksPerChunk,
                   std::pmr::memory_resource& upstream=*std::pmr::new_delete_resource())
        :block_size_(blockSize),blocks_per_chunk_(blocksPerChunk),upstream_(&upstream)
    {
        if(blockSize==0)
        {
            throw std::invalid_argument("FixedBlockPool: block size must be positive");
        }
        if(!std::has_single_bit(alignment))
        {
            throw std::invalid_argument("FixedBlockPool: alignment must be a power of two");
        }
        if(blocksPerChunk==0)
        {
            throw std::invalid_argument("FixedBlockPool: blocks per chunk must be positive");
        }

        alignment_=std::max(alignment,alignof(FreeNode));
        const std::size_t minimumSize=std::max(blockSize,sizeof(FreeNode));
        const std::size_t remainder=minimumSize%alignment_;
        const std::size_t padding=remainder==0?0:alignment_-remainder;
        constexpr std::size_t limit=std::numeric_limits<std::size_t>::max();
        if(padding>limit-minimumSize)
        {
            throw std::length_error("FixedBlockPool: stride exceeds size_t");
        }

        stride_=minimumSize+padding;
        if(blocks_per_chunk_>limit/stride_)
        {
            throw std::length_error("FixedBlockPool: chunk byte count exceeds size_t");
        }
    }

    FixedBlockPool(const FixedBlockPool&)=delete;
    FixedBlockPool& operator=(const FixedBlockPool&)=delete;
    FixedBlockPool(FixedBlockPool&&)=delete;
    FixedBlockPool& operator=(FixedBlockPool&&)=delete;

    void* allocate()
    {
        if(free_head_!=nullptr)
        {
            auto* node=free_head_;
            free_head_=node->next;
            void* block=node;
            std::destroy_at(node);
            return block;
        }

        if(cursor_!=end_)
        {
            auto* block=cursor_;
            cursor_+=stride_;
            return block;
        }

        return allocate_slow();
    }

    // Rely on the caller to pass an outstanding block start from this pool
    // and to finish any required user object destruction before returning it.
    void deallocate(void* p) noexcept
    {
        if(p!=nullptr)
        {
            free_head_=std::construct_at(static_cast<FreeNode*>(p),FreeNode{free_head_});
        }
    }

    std::size_t block_size() const noexcept { return block_size_; }

    std::size_t alignment() const noexcept { return alignment_; }

    std::size_t stride() const noexcept { return stride_; }

    std::size_t blocks_per_chunk() const noexcept { return blocks_per_chunk_; }

    std::size_t chunk_bytes() const noexcept { return stride_*blocks_per_chunk_; }
};

}
