#pragma once

#include<algorithm>
#include<bit>
#include<cstddef>
#include<limits>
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

public:
    FixedBlockPool(std::size_t blockSize,std::size_t alignment,std::size_t blocksPerChunk)
        :block_size_(blockSize),blocks_per_chunk_(blocksPerChunk)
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

    std::size_t block_size() const noexcept { return block_size_; }

    std::size_t alignment() const noexcept { return alignment_; }

    std::size_t stride() const noexcept { return stride_; }

    std::size_t blocks_per_chunk() const noexcept { return blocks_per_chunk_; }

    std::size_t chunk_bytes() const noexcept { return stride_*blocks_per_chunk_; }
};

}
