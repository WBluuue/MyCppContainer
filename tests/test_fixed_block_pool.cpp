#include <mycppcontainer/fixed_block_pool.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <bit>
#include <concepts>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace
{

using mycppcontainer::FixedBlockPool;

// 复现仅含自引用指针的节点布局，使测试适配当前平台的大小和对齐。
struct FreeNodeLayout
{
    FreeNodeLayout* next;
};

constexpr auto sizeLimit = std::numeric_limits<std::size_t>::max();

static_assert(!std::is_copy_constructible_v<FixedBlockPool>);
static_assert(!std::is_copy_assignable_v<FixedBlockPool>);
static_assert(!std::is_move_constructible_v<FixedBlockPool>);
static_assert(!std::is_move_assignable_v<FixedBlockPool>);

static_assert(requires(const FixedBlockPool& pool)
{
    { pool.block_size() } noexcept -> std::same_as<std::size_t>;
    { pool.alignment() } noexcept -> std::same_as<std::size_t>;
    { pool.stride() } noexcept -> std::same_as<std::size_t>;
    { pool.blocks_per_chunk() } noexcept -> std::same_as<std::size_t>;
    { pool.chunk_bytes() } noexcept -> std::same_as<std::size_t>;
});

}

TEST_CASE("FixedBlockPool preserves aligned block sizes and rounds up others", "[fixed_block_pool]")
{
    const std::size_t alignment = std::max(std::size_t{16}, alignof(FreeNodeLayout));
    const std::size_t alignedSize = alignment * (sizeof(FreeNodeLayout) / alignment + 2);
    const FixedBlockPool aligned(alignedSize, alignment, 3);
    CHECK(aligned.block_size() == alignedSize);
    CHECK(aligned.alignment() == alignment);
    CHECK(aligned.stride() == alignedSize);
    CHECK(aligned.blocks_per_chunk() == 3);
    CHECK(aligned.chunk_bytes() == alignedSize * 3);

    if constexpr (sizeof(FreeNodeLayout) <= 24 && alignof(FreeNodeLayout) <= 16)
    {
        const FixedBlockPool padded(24, 16, 5);
        CHECK(padded.block_size() == 24);
        CHECK(padded.stride() == 32);
        CHECK(padded.chunk_bytes() == 160);
    }
}

TEST_CASE("FixedBlockPool small blocks fit a free node", "[fixed_block_pool]")
{
    constexpr std::size_t sizes[] = {1, 2, 4};
    for (auto size : sizes)
    {
        CAPTURE(size);
        const FixedBlockPool pool(size, 1, 2);
        CHECK(pool.block_size() == size);
        CHECK(pool.alignment() == alignof(FreeNodeLayout));
        CHECK(pool.stride() == std::max(size, sizeof(FreeNodeLayout)));
    }
}

TEST_CASE("FixedBlockPool computes layouts for larger alignments", "[fixed_block_pool]")
{
    constexpr std::size_t alignments[] = {16, 32, 64, 128};
    for (auto requestedAlignment : alignments)
    {
        CAPTURE(requestedAlignment);
        const FixedBlockPool pool(1, requestedAlignment, 3);
        const auto alignment = std::max(requestedAlignment, alignof(FreeNodeLayout));
        CHECK(pool.alignment() == alignment);
        REQUIRE(pool.stride() >= sizeof(FreeNodeLayout));
        CHECK(pool.stride() % alignment == 0);
        CHECK(pool.stride() - sizeof(FreeNodeLayout) < alignment);
    }
}

TEST_CASE("FixedBlockPool rejects invalid layout inputs", "[fixed_block_pool]")
{
    CHECK_THROWS_AS(FixedBlockPool(0, 8, 1), std::invalid_argument);
    CHECK_THROWS_AS(FixedBlockPool(8, 0, 1), std::invalid_argument);
    CHECK_THROWS_AS(FixedBlockPool(8, 3, 1), std::invalid_argument);
    CHECK_THROWS_AS(FixedBlockPool(8, 24, 1), std::invalid_argument);
    CHECK_THROWS_AS(FixedBlockPool(8, 8, 0), std::invalid_argument);

    // 即使布局也会溢出，非法块数仍应在计算布局之前被拒绝。
    CHECK_THROWS_AS(FixedBlockPool(sizeLimit, 2, 0), std::invalid_argument);
}

TEST_CASE("FixedBlockPool rejects stride rounding overflow", "[fixed_block_pool]")
{
    CHECK_THROWS_AS(FixedBlockPool(sizeLimit, 2, 1), std::length_error);
}

TEST_CASE("FixedBlockPool rejects chunk multiplication overflow", "[fixed_block_pool]")
{
    constexpr auto stride = std::max(std::size_t{2}, sizeof(FreeNodeLayout));
    constexpr auto maxBlocks = sizeLimit / stride;
    CHECK_THROWS_AS(FixedBlockPool(stride, alignof(FreeNodeLayout), maxBlocks + 1),
                    std::length_error);
}

TEST_CASE("FixedBlockPool accepts layouts at the representable boundary", "[fixed_block_pool]")
{
    constexpr auto alignment = std::max(std::size_t{2}, alignof(FreeNodeLayout));
    constexpr auto largestAlignedSize = sizeLimit - sizeLimit % alignment;

    // 这组请求需要补一个字节，补齐后仍能用 size_t 表示。
    const FixedBlockPool rounded(largestAlignedSize - 1, alignment, 1);
    CHECK(rounded.stride() == largestAlignedSize);
    CHECK(rounded.chunk_bytes() == largestAlignedSize);

    constexpr auto chunkStride = std::max(std::size_t{2}, sizeof(FreeNodeLayout));
    const FixedBlockPool manyBlocks(chunkStride, alignof(FreeNodeLayout), sizeLimit / chunkStride);
    CHECK(manyBlocks.stride() == chunkStride);
    CHECK(manyBlocks.chunk_bytes() == sizeLimit - sizeLimit % chunkStride);

    // 最大的数值对齐只参与布局计算，不会传给平台分配函数。
    const auto largestAlignment = std::bit_floor(sizeLimit);
    const FixedBlockPool largeAlignment(1, largestAlignment, 1);
    CHECK(largeAlignment.alignment() == largestAlignment);
    CHECK(largeAlignment.stride() == largestAlignment);
}

TEST_CASE("FixedBlockPool layout satisfies its invariants", "[fixed_block_pool]")
{
    struct Request
    {
        std::size_t size;
        std::size_t alignment;
        std::size_t count;
    };

    constexpr Request requests[] = {{1, 1, 1}, {7, 8, 5}, {24, 16, 3}, {100, 64, 4}, {257, 128, 7}};
    for (const auto& [size, alignment, count] : requests)
    {
        CAPTURE(size, alignment, count);
        const FixedBlockPool pool(size, alignment, count);
        CHECK(pool.block_size() == size);
        CHECK(pool.blocks_per_chunk() == count);
        REQUIRE(pool.alignment() == std::max(alignment, alignof(FreeNodeLayout)));
        REQUIRE(pool.stride() >= size);
        REQUIRE(pool.stride() >= sizeof(FreeNodeLayout));
        CHECK(pool.stride() % pool.alignment() == 0);
        REQUIRE(pool.blocks_per_chunk() <= sizeLimit / pool.stride());
        CHECK(pool.chunk_bytes() == pool.stride() * pool.blocks_per_chunk());
    }
}
