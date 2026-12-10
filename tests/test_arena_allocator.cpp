#include "tracking_resource.hpp"

#include <mycppcontainer/arena_allocator.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace
{

using mycppcontainer::ArenaAllocator;
using test_support::check_released;
using test_support::TrackingResource;

static_assert(!std::is_copy_constructible_v<ArenaAllocator>);
static_assert(!std::is_copy_assignable_v<ArenaAllocator>);
static_assert(!std::is_move_constructible_v<ArenaAllocator>);
static_assert(!std::is_move_assignable_v<ArenaAllocator>);

}

TEST_CASE("ArenaAllocator leaves upstream untouched until first use", "[arena_allocator]")
{
    TrackingResource resource;
    {
        ArenaAllocator arena(128, resource);
        CHECK(resource.allocate_calls == 0);
    }
    check_released(resource, 0);
}

TEST_CASE("ArenaAllocator defaults to a 4096 byte slab and max_align_t alignment", "[arena_allocator]")
{
    ArenaAllocator arena;
    auto* storage = arena.allocate(4096);
    REQUIRE(storage != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(storage) % alignof(std::max_align_t) == 0);
    CHECK_THROWS_AS(arena.allocate(1), std::bad_alloc);
}

TEST_CASE("ArenaAllocator bumps by payload and padding for mixed alignments", "[arena_allocator]")
{
    struct Request
    {
        std::size_t bytes;
        std::size_t alignment;
        std::size_t offset;
    };
    // 从 64 字节对齐的 Slab 起点出发，前两次后续请求无需 Padding。
    constexpr std::array requests{Request{2, 64, 0}, Request{3, 2, 2}, Request{4, 1, 5},
                                  Request{5, 8, 16}, Request{3, 16, 32}, Request{7, 32, 64},
                                  Request{9, 64, 128}};
    constexpr std::size_t slabSize = 160;
    TrackingResource resource;
    {
        ArenaAllocator arena(slabSize, resource);
        std::byte* base = nullptr;
        for (std::size_t i = 0; i < requests.size(); ++i)
        {
            const auto& request = requests[i];
            CAPTURE(i, request.bytes, request.alignment, request.offset);
            auto* storage = static_cast<std::byte*>(arena.allocate(request.bytes, request.alignment));
            REQUIRE(storage != nullptr);
            if (i == 0)
            {
                base = storage;
                REQUIRE(resource.owns(base, slabSize, request.alignment));
            }
            REQUIRE(storage == base + request.offset);
            CHECK(reinterpret_cast<std::uintptr_t>(storage) % request.alignment == 0);
            std::fill_n(storage, request.bytes, static_cast<std::byte>(i + 1));
        }

        for (std::size_t i = 0; i < requests.size(); ++i)
        {
            const auto& request = requests[i];
            const auto* storage = base + request.offset;
            const auto marker = static_cast<std::byte>(i + 1);
            CAPTURE(i);
            CHECK(std::all_of(storage, storage + request.bytes,
                              [marker](std::byte value) { return value == marker; }));
        }
        CHECK(resource.allocate_calls == 1);
    }
    check_released(resource, 1);
}

TEST_CASE("ArenaAllocator asks upstream for the first over-aligned slab without rounding its size",
          "[arena_allocator]")
{
    constexpr std::size_t alignment = 128;
    constexpr std::size_t slabSize = alignment + 7;
    TrackingResource resource;
    {
        ArenaAllocator arena(slabSize, resource);
        auto* first = static_cast<std::byte*>(arena.allocate(3, alignment));
        REQUIRE(resource.owns(first, slabSize, alignment));
        auto* second = arena.allocate(7, alignment);
        CHECK(second == first + alignment);
        CHECK(reinterpret_cast<std::uintptr_t>(first) % alignment == 0);
        CHECK(reinterpret_cast<std::uintptr_t>(second) % alignment == 0);
        // 125 字节 Padding 与 7 字节请求恰好耗尽剩余空间。
        CHECK_THROWS_AS(arena.allocate(1, 1), std::bad_alloc);
        CHECK_THROWS_AS(arena.allocate(1, alignment), std::bad_alloc);
        CHECK(resource.allocate_calls == 1);
    }
    check_released(resource, 1);
}

TEST_CASE("ArenaAllocator leaves the cursor unchanged when a request cannot fit with padding",
          "[arena_allocator]")
{
    TrackingResource resource;
    {
        ArenaAllocator arena(15, resource);
        auto* first = static_cast<std::byte*>(arena.allocate(13, 16));
        REQUIRE(first != nullptr);
        first[12] = std::byte{42};

        SECTION("the payload fits but padding makes the request too large")
        {
            CHECK_THROWS_AS(arena.allocate(2, 2), std::bad_alloc);
        }
        SECTION("padding alone exceeds the remaining space")
        {
            CHECK_THROWS_AS(arena.allocate(1, 16), std::bad_alloc);
        }

        CHECK(arena.allocate(2, 1) == first + 13);
        CHECK(first[12] == std::byte{42});
        CHECK_THROWS_AS(arena.allocate(1, 1), std::bad_alloc);
        CHECK(resource.allocate_calls == 1);
    }
    check_released(resource, 1);
}

TEST_CASE("ArenaAllocator rejects oversized requests without allocating or advancing",
          "[arena_allocator]")
{
    constexpr auto maxBytes = std::numeric_limits<std::size_t>::max();
    constexpr auto maxAlignment = std::bit_floor(maxBytes);
    TrackingResource resource;
    ArenaAllocator arena(8, resource);
    CHECK_THROWS_AS(arena.allocate(9, 1), std::bad_alloc);
    CHECK_THROWS_AS(arena.allocate(maxBytes, maxAlignment), std::bad_alloc);
    CHECK(resource.allocate_calls == 0);

    auto* first = static_cast<std::byte*>(arena.allocate(1, 8));
    REQUIRE(first != nullptr);
    // 将 7 字节 Padding 与 SIZE_MAX 直接相加会回绕。
    CHECK_THROWS_AS(arena.allocate(maxBytes, 8), std::bad_alloc);
    CHECK_THROWS_AS(arena.allocate(2, maxAlignment), std::bad_alloc);
    CHECK(arena.allocate(7, 1) == first + 1);
    CHECK(resource.allocate_calls == 1);
}

TEST_CASE("ArenaAllocator validates allocation arguments before requesting a slab", "[arena_allocator]")
{
    TrackingResource resource;
    ArenaAllocator arena(16, resource);
    CHECK_THROWS_AS(arena.allocate(0), std::invalid_argument);
    CHECK_THROWS_AS(arena.allocate(1, 0), std::invalid_argument);
    CHECK_THROWS_AS(arena.allocate(1, 3), std::invalid_argument);
    CHECK_THROWS_AS(arena.allocate(17, 6), std::invalid_argument);
    CHECK(resource.allocate_calls == 0);
}

TEST_CASE("ArenaAllocator checks that slab pointer differences are representable", "[arena_allocator]")
{
    TrackingResource resource;
    CHECK_THROWS_AS(ArenaAllocator(0, resource), std::invalid_argument);
    if constexpr (std::numeric_limits<std::ptrdiff_t>::digits < std::numeric_limits<std::size_t>::digits)
    {
        constexpr auto limit = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());
        ArenaAllocator arena(limit, resource);
        CHECK_THROWS_AS(ArenaAllocator(limit + 1, resource), std::length_error);
        CHECK_THROWS_AS(ArenaAllocator(std::numeric_limits<std::size_t>::max(), resource), std::length_error);
    }
    CHECK(resource.allocate_calls == 0);
    check_released(resource, 0);
}

TEST_CASE("ArenaAllocator can retry the first allocation after upstream throws",
          "[arena_allocator][exception]")
{
    TrackingResource resource;
    {
        ArenaAllocator arena(32, resource);
        resource.fail_next_allocation();
        REQUIRE_THROWS_AS(arena.allocate(3, 64), std::bad_alloc);
        CHECK(resource.allocate_calls == 1);
        check_released(resource, 0);

        REQUIRE(arena.allocate(32, 1) != nullptr);
        CHECK(resource.allocate_calls == 2);
        CHECK_THROWS_AS(arena.allocate(1, 1), std::bad_alloc);
    }
    check_released(resource, 1);
}
