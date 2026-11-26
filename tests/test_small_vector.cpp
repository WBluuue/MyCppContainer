#include <mycppcontainer/small_vector.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace {

using mycppcontainer::SmallVector;
using EmptyVector = SmallVector<int, 4>;

struct NoDefault {
    NoDefault() = delete;
    explicit NoDefault(int value) : value(value) {}

    int value;
};

struct alignas(64) OverAligned {
    int value;
};

struct LifetimeProbe {
    inline static int constructed = 0;
    inline static int destroyed = 0;

    LifetimeProbe() noexcept { ++constructed; }
    LifetimeProbe(const LifetimeProbe&) = delete;
    LifetimeProbe(LifetimeProbe&&) = delete;
    ~LifetimeProbe() { ++destroyed; }
};

static_assert(std::is_nothrow_default_constructible_v<SmallVector<NoDefault, 3>>);
static_assert(alignof(SmallVector<OverAligned, 3>) >= alignof(OverAligned));

// 本轮显式禁用拷贝和移动，避免成员级操作把内联指针留在源对象中。
static_assert(!std::is_copy_constructible_v<EmptyVector>);
static_assert(!std::is_copy_assignable_v<EmptyVector>);
static_assert(!std::is_move_constructible_v<EmptyVector>);
static_assert(!std::is_move_assignable_v<EmptyVector>);

static_assert(std::is_same_v<decltype(std::declval<EmptyVector&>().data()), int*>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().data()), const int*>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().size()), std::size_t>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().capacity()), std::size_t>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().empty()), bool>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().is_inline()), bool>);
static_assert(noexcept(std::declval<EmptyVector&>().data()));
static_assert(noexcept(std::declval<const EmptyVector&>().data()));
static_assert(noexcept(std::declval<const EmptyVector&>().size()));
static_assert(noexcept(std::declval<const EmptyVector&>().capacity()));
static_assert(noexcept(std::declval<const EmptyVector&>().empty()));
static_assert(noexcept(std::declval<const EmptyVector&>().is_inline()));

template<class T, std::size_t N>
void check_default_state(const SmallVector<T, N>& vec)
{
    CHECK(vec.size() == 0);
    CHECK(vec.capacity() == N);
    CHECK(vec.empty());
    CHECK(vec.is_inline());

    const T* data = vec.data();
    REQUIRE(data != nullptr);

    // 在本项目的平坦地址平台检查对象内地址与对齐。只观察地址，不解引用，
    // 不在 T* 上做算术，也不对来自不同对象的指针做减法。
    const auto base = reinterpret_cast<std::uintptr_t>(&vec);
    const auto address = reinterpret_cast<std::uintptr_t>(data);
    CHECK(address % alignof(T) == 0);
    REQUIRE(address >= base);
    const auto offset = address - base;
    REQUIRE(offset < sizeof(vec));
    CHECK(sizeof(vec) - offset >= N * sizeof(T));
}

} // namespace

TEST_CASE("SmallVector starts empty and inline for different inline capacities",
          "[small_vector][inline_storage]")
{
    SmallVector<int, 1> one;
    SmallVector<int, 4> four;
    SmallVector<int, 16> sixteen;
    check_default_state(one);
    check_default_state(four);
    check_default_state(sixteen);
}

TEST_CASE("SmallVector default construction supports non-default-constructible elements",
          "[small_vector][inline_storage]")
{
    SmallVector<NoDefault, 3> vec;
    check_default_state(vec);
}

TEST_CASE("SmallVector inline storage meets the alignment of over-aligned elements",
          "[small_vector][inline_storage][alignment]")
{
    SmallVector<OverAligned, 3> vec;
    check_default_state(vec);
}

TEST_CASE("SmallVector empty lifetime leaves the element lifetime counts unchanged",
          "[small_vector][inline_storage][lifetime]")
{
    const auto constructed_before = LifetimeProbe::constructed;
    const auto destroyed_before = LifetimeProbe::destroyed;
    {
        SmallVector<LifetimeProbe, 5> vec;
        check_default_state(vec);
        CHECK(LifetimeProbe::constructed == constructed_before);
        CHECK(LifetimeProbe::destroyed == destroyed_before);
    }
    // 为空容器留出存储不会构造 T，离开作用域也没有 T 需要销毁。
    CHECK(LifetimeProbe::constructed == constructed_before);
    CHECK(LifetimeProbe::destroyed == destroyed_before);
}

TEST_CASE("SmallVector const and mutable observers refer to the same inline storage",
          "[small_vector][inline_storage][const]")
{
    const EmptyVector const_vec;
    check_default_state(const_vec);

    EmptyVector vec;
    const auto& view = vec;
    check_default_state(view);
    CHECK(vec.data() == view.data());
}
