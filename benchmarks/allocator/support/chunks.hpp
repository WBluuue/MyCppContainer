#pragma once

#include <mycppcontainer/detail/pool_chunk.hpp>
#include <mycppcontainer/small_vector.hpp>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <memory_resource>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <new>
#include <vector>

namespace allocator_lab
{

enum class ChunkLayout { Vector, Small, Intrusive };

inline constexpr const char* name(ChunkLayout layout)
{
    switch (layout)
    {
    case ChunkLayout::Vector: return "vector";
    case ChunkLayout::Small: return "small";
    case ChunkLayout::Intrusive: return "intrusive";
    }
    return "unknown";
}

template<ChunkLayout Layout, typename T>
using Descriptors = std::conditional_t<Layout == ChunkLayout::Vector,
    std::vector<T>, mycppcontainer::SmallVector<T, 4>>;

template<ChunkLayout Layout>
class ChunkStorage
{
    Descriptors<Layout, mycppcontainer::detail::PoolChunk> chunks_;

public:
    std::byte* append(std::size_t bytes, std::size_t alignment, std::pmr::memory_resource& resource)
    {
        return chunks_.emplace_back(bytes, alignment, resource).data();
    }
    void clear(std::pmr::memory_resource&) { chunks_.clear(); }
    std::size_t capacity() const { return chunks_.capacity(); }
};

template<>
class ChunkStorage<ChunkLayout::Intrusive>
{
    struct Node
    {
        Node* next;
        std::size_t allocationBytes;
        std::size_t allocationAlignment;
    };
    Node* head_ = nullptr;

public:
    static std::size_t header_bytes(std::size_t alignment)
    {
        const auto remainder = sizeof(Node) % alignment;
        return sizeof(Node) + (remainder == 0 ? 0 : alignment - remainder);
    }

    std::byte* append(std::size_t bytes, std::size_t alignment, std::pmr::memory_resource& resource)
    {
        const auto prefix = header_bytes(alignment);
        const auto allocationAlignment = std::max(alignof(Node), alignment);
        if (bytes > std::numeric_limits<std::size_t>::max() - prefix)
            throw std::bad_alloc{};
        const auto total = prefix + bytes;
        void* raw = resource.allocate(total, allocationAlignment);
        try
        {
            auto* storage = ::new (raw) std::byte[total];
            if (storage == nullptr)
                throw std::bad_alloc{};
            auto* data = storage + prefix;
            head_ = std::construct_at(static_cast<Node*>(raw), Node{head_, total, allocationAlignment});
            return data;
        }
        catch (...)
        {
            resource.deallocate(raw, total, allocationAlignment);
            throw;
        }
    }

    void clear(std::pmr::memory_resource& resource)
    {
        while (head_ != nullptr)
        {
            auto* node = head_;
            head_ = node->next;
            const auto bytes = node->allocationBytes;
            const auto alignment = node->allocationAlignment;
            std::destroy_at(node);
            resource.deallocate(node, bytes, alignment);
        }
    }

    std::size_t capacity() const { return 0; }
};

// The experiment fixes the layout at 64-byte blocks aligned to 16 bytes.
template<ChunkLayout Layout>
class ChunkPool
{
    struct FreeNode { FreeNode* next; };

    ChunkStorage<Layout> storage_;
    std::pmr::memory_resource* upstream_;
    std::size_t blocks_;
    std::byte* cursor_ = nullptr;
    std::byte* end_ = nullptr;
    FreeNode* free_ = nullptr;

public:
    explicit ChunkPool(std::size_t blocks = 64,
                       std::pmr::memory_resource& upstream = *std::pmr::new_delete_resource())
        : upstream_(&upstream), blocks_(blocks)
    {
        static_assert(sizeof(FreeNode) <= 64 && alignof(FreeNode) <= 16);
        if (blocks == 0 || blocks > std::numeric_limits<std::size_t>::max() / 64)
            throw std::invalid_argument("invalid experimental Chunk size");
    }

    ChunkPool(const ChunkPool&) = delete;
    ChunkPool& operator=(const ChunkPool&) = delete;
    ~ChunkPool() { release(); }

    void* allocate()
    {
        if (free_ != nullptr)
        {
            auto* node = free_;
            free_ = node->next;
            std::destroy_at(node);
            return node;
        }
        if (cursor_ == end_)
        {
            const auto bytes = blocks_ * 64;
            cursor_ = storage_.append(bytes, 16, *upstream_);
            end_ = cursor_ + bytes;
        }
        auto* result = cursor_;
        cursor_ += 64;
        return result;
    }

    void deallocate(void* ptr)
    {
        free_ = std::construct_at(static_cast<FreeNode*>(ptr), FreeNode{free_});
    }

    void release()
    {
        cursor_ = end_ = nullptr;
        free_ = nullptr;
        storage_.clear(*upstream_);
    }

    std::size_t descriptor_capacity() const { return storage_.capacity(); }
};

}
