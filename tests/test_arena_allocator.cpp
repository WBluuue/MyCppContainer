#include "tracking_resource.hpp"

#include <mycppcontainer/arena_allocator.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory_resource>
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

constexpr auto slabSizeLimit = static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max());
static_assert(mycppcontainer::detail::grow_arena_slab_size(slabSizeLimit / 2) == slabSizeLimit - 1);
static_assert(mycppcontainer::detail::grow_arena_slab_size(slabSizeLimit / 2 + 1) == slabSizeLimit);
static_assert(mycppcontainer::detail::grow_arena_slab_size(slabSizeLimit) == slabSizeLimit);

class RejectingResource final : public std::pmr::memory_resource
{
private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override
    {
        ++allocate_calls;
        requested_bytes = bytes;
        requested_alignment = alignment;
        throw std::bad_alloc{};
    }

    void do_deallocate(void*, std::size_t, std::size_t) noexcept override
    {
        ++deallocate_calls;
    }

    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override
    {
        return this == &other;
    }

public:
    std::size_t allocate_calls = 0;
    std::size_t deallocate_calls = 0;
    std::size_t requested_bytes = 0;
    std::size_t requested_alignment = 0;
};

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

TEST_CASE("ArenaAllocator can allocate the default slab size with default alignment", "[arena_allocator]")
{
    ArenaAllocator arena;
    auto* storage = arena.allocate(4096);
    REQUIRE(storage != nullptr);
    CHECK(reinterpret_cast<std::uintptr_t>(storage) % alignof(std::max_align_t) == 0);
    CHECK(arena.allocate(1) != nullptr);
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
        CHECK(resource.allocate_calls == 1);
        auto* third = arena.allocate(1, 1);
        CHECK(resource.owns(third, slabSize * 2, 1));
        CHECK(resource.allocate_calls == 2);
    }
    check_released(resource, 2);
}

TEST_CASE("ArenaAllocator keeps its cursor when upstream rejects growth caused by padding",
          "[arena_allocator][exception]")
{
    TrackingResource resource;
    {
        ArenaAllocator arena(15, resource);
        auto* first = static_cast<std::byte*>(arena.allocate(13, 16));
        REQUIRE(first != nullptr);
        first[12] = std::byte{42};
        resource.fail_next_allocation();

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
        CHECK(resource.allocate_calls == 2);
    }
    check_released(resource, 1);
}

TEST_CASE("ArenaAllocator rejects unrepresentable requests without allocating or advancing",
          "[arena_allocator]")
{
    if constexpr (slabSizeLimit < std::numeric_limits<std::size_t>::max())
    {
        TrackingResource resource;
        ArenaAllocator arena(8, resource);

        auto* first = static_cast<std::byte*>(arena.allocate(1, 8));
        REQUIRE(first != nullptr);
        resource.fail_next_allocation();
        // 将 7 字节 Padding 与 SIZE_MAX 直接相加会回绕。
        CHECK_THROWS_AS(arena.allocate(std::numeric_limits<std::size_t>::max(), 8), std::bad_alloc);
        CHECK(arena.allocate(7, 1) == first + 1);
        CHECK(resource.allocate_calls == 1);
    }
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
        ArenaAllocator arena(slabSizeLimit, resource);
        CHECK_THROWS_AS(ArenaAllocator(slabSizeLimit + 1, resource), std::length_error);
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
        auto* next = arena.allocate(1, 1);
        CHECK(resource.owns(next, 64, 1));
        CHECK(resource.allocate_calls == 3);
    }
    check_released(resource, 2);
}

TEST_CASE("ArenaAllocator doubles slab sizes and preserves storage across metadata growth",
          "[arena_allocator]")
{
    constexpr std::array<std::size_t, 9> sizes{4, 8, 16, 32, 64, 128, 256, 512, 1024};
    constexpr std::array<std::size_t, 9> alignments{1, 2, 8, 16, 32, 64, 128, 8, 1};
    TrackingResource resource;
    {
        ArenaAllocator arena(sizes.front(), resource);
        std::array<std::byte*, sizes.size()> bases{};
        for (std::size_t i = 0; i < sizes.size(); ++i)
        {
            const auto size = sizes[i];
            const auto alignment = alignments[i];
            CAPTURE(i, size, alignment);
            // 用 1 字节触发新 Slab，避免由请求大小掩盖增长策略错误。
            auto* base = static_cast<std::byte*>(arena.allocate(1, alignment));
            REQUIRE(resource.owns(base, size, alignment));
            CHECK(reinterpret_cast<std::uintptr_t>(base) % alignment == 0);
            REQUIRE(arena.allocate(size - 1, 1) == base + 1);
            bases[i] = base;
            base[0] = base[size - 1] = static_cast<std::byte>(i + 1);
            CHECK(resource.allocate_calls == i + 1);
        }

        // 第 5 和第 9 个 Slab 均触发描述符扩容，已发出的字节地址仍然有效。
        for (std::size_t i = 0; i < sizes.size(); ++i)
        {
            CAPTURE(i);
            REQUIRE(resource.owns(bases[i], sizes[i], alignments[i]));
            CHECK(bases[i][0] == static_cast<std::byte>(i + 1));
            CHECK(bases[i][sizes[i] - 1] == static_cast<std::byte>(i + 1));
        }
        CHECK(resource.deallocate_calls == 0);
    }
    check_released(resource, sizes.size());
}

TEST_CASE("ArenaAllocator grows ordinary slabs for oversized requests without changing the base sequence",
          "[arena_allocator]")
{
    TrackingResource resource;
    {
        ArenaAllocator arena(8, resource);
        auto* first = arena.allocate(19, 1);
        CHECK(resource.owns(first, 19, 1));

        auto* second = arena.allocate(29, 8);
        CHECK(resource.owns(second, 29, 8));

        auto* third = arena.allocate(1, 1);
        CHECK(resource.owns(third, 32, 1));
        CHECK(resource.allocate_calls == 3);
    }
    check_released(resource, 3);
}

TEST_CASE("ArenaAllocator grows for padding and leaves the unused tail of older slabs alone",
          "[arena_allocator]")
{
    TrackingResource resource;
    {
        ArenaAllocator arena(16, resource);
        auto* first = static_cast<std::byte*>(arena.allocate(13, 16));
        REQUIRE(resource.owns(first, 16, 16));
        first[12] = std::byte{42};

        // 旧 Slab 剩 3 字节，2 字节请求能放下，但加上 3 字节 Padding 就放不下。
        auto* second = static_cast<std::byte*>(arena.allocate(2, 8));
        REQUIRE(resource.owns(second, 32, 8));
        REQUIRE(arena.allocate(30, 1) == second + 2);

        // 旧 Slab 的尾部能容纳请求，当前 Slab 耗尽后仍应申请第三个 Slab。
        auto* third = arena.allocate(2, 1);
        CHECK(resource.owns(third, 64, 1));
        CHECK(first[12] == std::byte{42});
        CHECK(resource.allocate_calls == 3);
    }
    check_released(resource, 3);
}

TEST_CASE("ArenaAllocator can retry failed upstream growth while expanding slab metadata",
          "[arena_allocator][exception]")
{
    constexpr std::array<std::size_t, 4> sizes{4, 8, 16, 32};
    TrackingResource resource;
    {
        ArenaAllocator arena(sizes.front(), resource);
        std::array<std::byte*, sizes.size()> bases{};
        for (std::size_t i = 0; i < sizes.size(); ++i)
        {
            auto* storage = static_cast<std::byte*>(arena.allocate(sizes[i] - 2, 1));
            REQUIRE(resource.owns(storage, sizes[i], 1));
            storage[0] = static_cast<std::byte>(i + 1);
            bases[i] = storage;
        }

        resource.fail_next_allocation();
        CHECK_THROWS_AS(arena.allocate(3, 32), std::bad_alloc);
        CHECK(resource.allocate_calls == 5);
        CHECK(resource.outstanding_allocations == 4);
        CHECK(resource.deallocate_calls == 0);

        CHECK(arena.allocate(2, 1) == bases.back() + sizes.back() - 2);
        auto* fifth = arena.allocate(1, 32);
        CHECK(resource.owns(fifth, 64, 32));
        CHECK(resource.allocate_calls == 6);

        for (std::size_t i = 0; i < bases.size(); ++i)
        {
            REQUIRE(resource.owns(bases[i], sizes[i], 1));
            CHECK(bases[i][0] == static_cast<std::byte>(i + 1));
        }
    }
    check_released(resource, 5);
}

TEST_CASE("ArenaAllocator passes the largest representable slab request to upstream",
          "[arena_allocator][exception]")
{
    RejectingResource resource;
    ArenaAllocator arena(8, resource);
    if constexpr (slabSizeLimit < std::numeric_limits<std::size_t>::max())
    {
        CHECK_THROWS_AS(arena.allocate(slabSizeLimit + 1, 64), std::bad_alloc);
        CHECK(resource.allocate_calls == 0);
    }
    CHECK_THROWS_AS(arena.allocate(slabSizeLimit, 64), std::bad_alloc);
    CHECK(resource.allocate_calls == 1);
    CHECK(resource.requested_bytes == slabSizeLimit);
    CHECK(resource.requested_alignment == 64);
    CHECK(resource.deallocate_calls == 0);
}
