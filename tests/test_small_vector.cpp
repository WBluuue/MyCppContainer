#include <mycppcontainer/small_vector.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <ranges>
#include <stdexcept>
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

struct OwnedSourceElement {
    int value;
    std::shared_ptr<void> owner;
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

// 容器的拷贝和移动操作使用元素构造，并在类型层面约束可用性。
static_assert(std::is_copy_constructible_v<EmptyVector>);
static_assert(!std::is_copy_constructible_v<SmallVector<std::unique_ptr<int>, 2>>);
static_assert(std::is_copy_assignable_v<EmptyVector>);
static_assert(!std::is_copy_assignable_v<SmallVector<std::unique_ptr<int>, 2>>);
static_assert(!std::is_nothrow_copy_assignable_v<EmptyVector>);
static_assert(std::is_same_v<decltype(std::declval<EmptyVector&>() = std::declval<const EmptyVector&>()),
                             EmptyVector&>);
static_assert(std::is_nothrow_move_constructible_v<EmptyVector>);
static_assert(std::is_nothrow_move_constructible_v<SmallVector<std::unique_ptr<int>, 2>>);
static_assert(std::is_nothrow_move_assignable_v<EmptyVector>);
static_assert(std::is_nothrow_move_assignable_v<SmallVector<std::unique_ptr<int>, 2>>);
static_assert(std::is_same_v<decltype(std::declval<EmptyVector&>() = std::declval<EmptyVector&&>()),
                             EmptyVector&>);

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

// 下标和首尾访问返回活元素的引用，并保留容器的 const 限定。
static_assert(std::is_same_v<decltype(std::declval<EmptyVector&>()[std::size_t{}]), int&>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>()[std::size_t{}]), const int&>);
static_assert(std::is_same_v<decltype(std::declval<EmptyVector&>().front()), int&>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().front()), const int&>);
static_assert(std::is_same_v<decltype(std::declval<EmptyVector&>().back()), int&>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().back()), const int&>);
static_assert(noexcept(std::declval<EmptyVector&>()[std::size_t{}]));
static_assert(noexcept(std::declval<const EmptyVector&>()[std::size_t{}]));
static_assert(noexcept(std::declval<EmptyVector&>().front()));
static_assert(noexcept(std::declval<const EmptyVector&>().front()));
static_assert(noexcept(std::declval<EmptyVector&>().back()));
static_assert(noexcept(std::declval<const EmptyVector&>().back()));

using Iterator = EmptyVector::iterator;
using ConstIterator = EmptyVector::const_iterator;

// 与 Vector 一样，两种迭代器直接使用同一数组中的指针。
static_assert(std::is_same_v<Iterator, int*>);
static_assert(std::is_same_v<ConstIterator, const int*>);
static_assert(std::contiguous_iterator<Iterator>);
static_assert(std::contiguous_iterator<ConstIterator>);
static_assert(std::ranges::contiguous_range<EmptyVector>);
static_assert(std::ranges::contiguous_range<const EmptyVector>);
static_assert(std::is_same_v<std::iter_reference_t<Iterator>, int&>);
static_assert(std::is_same_v<std::iter_reference_t<ConstIterator>, const int&>);
static_assert(std::is_same_v<decltype(std::declval<EmptyVector&>().begin()), Iterator>);
static_assert(std::is_same_v<decltype(std::declval<EmptyVector&>().end()), Iterator>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().begin()), ConstIterator>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().end()), ConstIterator>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().cbegin()), ConstIterator>);
static_assert(std::is_same_v<decltype(std::declval<const EmptyVector&>().cend()), ConstIterator>);
static_assert(noexcept(std::declval<EmptyVector&>().begin()));
static_assert(noexcept(std::declval<EmptyVector&>().end()));
static_assert(noexcept(std::declval<const EmptyVector&>().begin()));
static_assert(noexcept(std::declval<const EmptyVector&>().end()));
static_assert(noexcept(std::declval<const EmptyVector&>().cbegin()));
static_assert(noexcept(std::declval<const EmptyVector&>().cend()));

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

struct InlineCounts {
    int attempts = 0;
    int constructed = 0;
    int live = 0;
    int destroyed = 0;
};

// 不可拷贝或移动，确保 emplace_back 直接在槽位构造。失败的构造只计入尝试次数。
struct InlineElement {
    InlineCounts& counts;
    int value;

    InlineElement(InlineCounts& counts, int value, bool should_throw = false)
        : counts(counts), value(value)
    {
        ++counts.attempts;
        if (should_throw) { throw std::runtime_error("inline construction failed"); }
        ++counts.constructed;
        ++counts.live;
    }

    InlineElement(const InlineElement&) = delete;
    InlineElement(InlineElement&&) = delete;

    ~InlineElement() noexcept
    {
        --counts.live;
        ++counts.destroyed;
    }
};

using EmplaceVector = SmallVector<InlineElement, 3>;

static_assert(std::is_same_v<
    decltype(std::declval<EmplaceVector&>().emplace_back(std::declval<InlineCounts&>(), 7)),
    InlineElement&>);
static_assert(!noexcept(std::declval<EmplaceVector&>().emplace_back(
    std::declval<InlineCounts&>(), 7)));
static_assert(std::is_nothrow_destructible_v<EmplaceVector>);

// 通过复制构造的记录检查 push_back(const T&)，不通过 data() 读取元素。
struct PushCopyProbe {
    int& last_copied_value;
    int value;
    bool throw_on_copy;

    PushCopyProbe(int& last_copied_value, int value, bool throw_on_copy = false)
        : last_copied_value(last_copied_value), value(value), throw_on_copy(throw_on_copy)
    {}

    PushCopyProbe(const PushCopyProbe& other)
        : last_copied_value(other.last_copied_value),
          value(other.value),
          throw_on_copy(other.throw_on_copy)
    {
        last_copied_value = value;
        if (throw_on_copy) { throw std::runtime_error("inline copy failed"); }
    }

    PushCopyProbe(PushCopyProbe&&) = delete;
};

using CopyPushVector = SmallVector<PushCopyProbe, 2>;
using MovePushVector = SmallVector<std::unique_ptr<int>, 1>;

static_assert(!std::is_copy_assignable_v<PushCopyProbe>);
static_assert(std::is_copy_assignable_v<CopyPushVector>);
static_assert(std::is_same_v<decltype(std::declval<CopyPushVector&>().push_back(
                                 std::declval<const PushCopyProbe&>())), void>);
static_assert(std::is_same_v<decltype(std::declval<MovePushVector&>().push_back(
                                 std::declval<std::unique_ptr<int>&&>())), void>);
static_assert(std::is_same_v<decltype(std::declval<EmplaceVector&>().pop_back()), void>);
static_assert(std::is_same_v<decltype(std::declval<EmplaceVector&>().clear()), void>);
static_assert(noexcept(std::declval<EmplaceVector&>().pop_back()));
static_assert(noexcept(std::declval<EmplaceVector&>().clear()));

struct GrowthCounts {
    int live = 0;
    int destroyed = 0;
    int copy_attempts = 0;
    int moves = 0;
    int copies_before_throw = -1;
};

// 搬迁可选择复制或移动。移动会改写源值，因此也能检验自引用追加的顺序。
template<bool NoThrowMove>
struct GrowthProbe {
    GrowthCounts& counts;
    int value;

    GrowthProbe(GrowthCounts& counts, int value, bool throw_on_construct = false)
        : counts(counts), value(value)
    {
        if (throw_on_construct) { throw std::runtime_error("new tail failed"); }
        ++counts.live;
    }

    GrowthProbe(const GrowthProbe& other) : counts(other.counts), value(other.value)
    {
        ++counts.copy_attempts;
        if (counts.copies_before_throw == 0) { throw std::runtime_error("relocation copy failed"); }
        if (counts.copies_before_throw > 0) { --counts.copies_before_throw; }
        ++counts.live;
    }

    GrowthProbe(GrowthProbe&& other) noexcept(NoThrowMove)
        : counts(other.counts), value(other.value)
    {
        ++counts.moves;
        other.value = -1;
        ++counts.live;
    }

    ~GrowthProbe() noexcept
    {
        --counts.live;
        ++counts.destroyed;
    }
};

// 先越过内联边界，再填满第一块堆存储，使下一次追加只能走堆到堆扩容。
template<bool NoThrowMove>
void fill_first_heap(SmallVector<GrowthProbe<NoThrowMove>, 1>& vec, GrowthCounts& counts)
{
    (void)vec.emplace_back(counts, 0);
    (void)vec.emplace_back(counts, 1);
    REQUIRE_FALSE(vec.is_inline());
    const auto capacity = vec.capacity();
    for (std::size_t i = vec.size(); i < capacity; ++i)
    {
        (void)vec.emplace_back(counts, static_cast<int>(i));
    }
    REQUIRE(vec.size() == capacity);
    REQUIRE(vec.capacity() == capacity);
}

// 拷贝不可用，移动到第二个槽位时可抛异常，便于检查基本保证。
struct ThrowingMoveOnly {
    InlineCounts& counts;
    int value;
    bool throw_on_move;

    ThrowingMoveOnly(InlineCounts& counts, int value, bool throw_on_move = false) noexcept
        : counts(counts), value(value), throw_on_move(throw_on_move)
    {
        ++counts.attempts;
        ++counts.constructed;
        ++counts.live;
    }

    ThrowingMoveOnly(const ThrowingMoveOnly&) = delete;

    ThrowingMoveOnly(ThrowingMoveOnly&& other)
        : counts(other.counts), value(other.value), throw_on_move(other.throw_on_move)
    {
        ++counts.attempts;
        if (throw_on_move) { throw std::runtime_error("inline move failed"); }
        other.value = -1;
        ++counts.constructed;
        ++counts.live;
    }

    ~ThrowingMoveOnly() noexcept
    {
        --counts.live;
        ++counts.destroyed;
    }
};

struct NothrowCopyOnly {
    NothrowCopyOnly(const NothrowCopyOnly&) noexcept = default;
    NothrowCopyOnly(NothrowCopyOnly&&) = delete;
};

using ThrowingMoveVector = SmallVector<ThrowingMoveOnly, 2>;

static_assert(!std::is_move_constructible_v<EmplaceVector>);
static_assert(std::is_move_constructible_v<ThrowingMoveVector>);
static_assert(!std::is_nothrow_move_constructible_v<ThrowingMoveVector>);
static_assert(std::is_nothrow_move_constructible_v<SmallVector<NothrowCopyOnly, 2>>);
static_assert(!std::is_move_assignable_v<EmplaceVector>);
static_assert(std::is_move_assignable_v<ThrowingMoveVector>);
static_assert(!std::is_nothrow_move_assignable_v<ThrowingMoveVector>);
static_assert(std::is_nothrow_move_assignable_v<SmallVector<NothrowCopyOnly, 2>>);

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

TEST_CASE("SmallVector emplace_back constructs in place and destroys only the live elements",
          "[small_vector][inline_emplace][lifetime]")
{
    InlineCounts counts;
    {
        EmplaceVector vec;
        auto* inline_base = vec.data();
        auto& first = vec.emplace_back(counts, 7);
        CHECK(&first == inline_base);
        CHECK(vec.size() == 1);
        CHECK_FALSE(vec.empty());

        auto& second = vec.emplace_back(counts, 11);
        CHECK(first.value == 7);
        CHECK(second.value == 11);
        // 两个引用均来自成功构造。用数值地址验证槽位间距，避免假设存在 T 数组。
        CHECK(reinterpret_cast<std::uintptr_t>(&second) ==
              reinterpret_cast<std::uintptr_t>(&first) + sizeof(InlineElement));
        CHECK(vec.data() == inline_base);
        CHECK(vec.size() == 2);
        CHECK(vec.capacity() == 3);
        CHECK(vec.is_inline());
        CHECK(counts.constructed == 2);
        CHECK(counts.live == 2);
        CHECK(counts.destroyed == 0);
    }
    // 第三个槽位从未构造。容器退出作用域只应销毁前两个元素。
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 2);
}

TEST_CASE("SmallVector rejects overflow for an immovable element before constructing",
          "[small_vector][inline_emplace][full]")
{
    InlineCounts counts;
    SmallVector<InlineElement, 1> vec;
    auto& first = vec.emplace_back(counts, 7);
    auto* inline_base = vec.data();

    // 有剩余槽位时仍可原地构造。满容量后，既不能拷贝也不能移动的 T 无法搬迁。
    REQUIRE_THROWS_AS(vec.emplace_back(counts, 11), std::length_error);
    CHECK(counts.attempts == 1);
    CHECK(counts.live == 1);
    CHECK(counts.destroyed == 0);
    CHECK(vec.data() == inline_base);
    CHECK(vec.size() == 1);
    CHECK(vec.capacity() == 1);
    CHECK(vec.is_inline());
    CHECK(first.value == 7);
}

TEST_CASE("SmallVector can reuse an inline slot after its constructor throws",
          "[small_vector][inline_emplace][exception][lifetime]")
{
    InlineCounts counts;
    {
        EmplaceVector vec;
        auto& first = vec.emplace_back(counts, 7);
        auto* inline_base = vec.data();

        REQUIRE_THROWS_AS(vec.emplace_back(counts, 11, true), std::runtime_error);
        REQUIRE(vec.size() == 1);
        CHECK(vec.capacity() == 3);
        CHECK(vec.data() == inline_base);
        CHECK(vec.is_inline());
        CHECK(first.value == 7);
        CHECK(counts.attempts == 2);
        CHECK(counts.constructed == 1);
        CHECK(counts.live == 1);
        CHECK(counts.destroyed == 0);

        // 失败的对象从未存活，下次插入应使用同一个空槽位。
        auto& second = vec.emplace_back(counts, 13);
        CHECK(reinterpret_cast<std::uintptr_t>(&second) ==
              reinterpret_cast<std::uintptr_t>(&first) + sizeof(InlineElement));
        CHECK(second.value == 13);
        CHECK(vec.size() == 2);
        CHECK(counts.attempts == 3);
        CHECK(counts.constructed == 2);
        CHECK(counts.live == 2);
    }
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 2);
}

TEST_CASE("SmallVector emplace_back preserves alignment at successive inline slots",
          "[small_vector][inline_emplace][alignment]")
{
    SmallVector<OverAligned, 2> vec;
    auto& first = vec.emplace_back();
    auto& second = vec.emplace_back();
    const auto first_address = reinterpret_cast<std::uintptr_t>(&first);
    const auto second_address = reinterpret_cast<std::uintptr_t>(&second);

    // 检查实际已构造对象的地址。只有成功构造后才读写元素。
    CHECK(first_address % alignof(OverAligned) == 0);
    CHECK(second_address % alignof(OverAligned) == 0);
    CHECK(second_address == first_address + sizeof(OverAligned));
    first.value = 7;
    second.value = 11;
    CHECK(first.value == 7);
    CHECK(second.value == 11);
    CHECK(vec.size() == 2);
    CHECK(vec.is_inline());
}

TEST_CASE("SmallVector emplace_back forwards a move-only argument",
          "[small_vector][inline_emplace][forwarding]")
{
    SmallVector<std::unique_ptr<int>, 1> vec;
    auto source = std::make_unique<int>(42);
    auto* owned = source.get();

    // 这里的堆对象来自调用方，只验证转发后资源交给构造出的元素。
    auto& value = vec.emplace_back(std::move(source));
    CHECK(source == nullptr);
    CHECK(value.get() == owned);
    CHECK(vec.size() == 1);
    CHECK(vec.is_inline());
}

TEST_CASE("SmallVector push_back copies a const lvalue into inline storage",
          "[small_vector][inline_mutation][push_back]")
{
    int last_copied_value = -1;
    const PushCopyProbe source(last_copied_value, 7);
    CopyPushVector vec;
    auto* inline_base = vec.data();

    vec.push_back(source);
    CHECK(last_copied_value == 7);
    CHECK(vec.size() == 1);
    CHECK_FALSE(vec.empty());
    CHECK(vec.capacity() == 2);
    CHECK(vec.data() == inline_base);
    CHECK(vec.is_inline());
}

TEST_CASE("SmallVector push_back preserves the live prefix when copying throws",
          "[small_vector][inline_mutation][push_back][exception]")
{
    int last_copied_value = -1;
    const PushCopyProbe source(last_copied_value, 11, true);
    CopyPushVector vec;
    auto& first = vec.emplace_back(last_copied_value, 7);
    auto* inline_base = vec.data();

    // 复制失败不计入 size，原元素仍然存活，下次构造仍可使用尾端空槽。
    REQUIRE_THROWS_AS(vec.push_back(source), std::runtime_error);
    REQUIRE(vec.size() == 1);
    CHECK(last_copied_value == 11);
    CHECK(first.value == 7);
    CHECK(vec.capacity() == 2);
    CHECK(vec.data() == inline_base);
    CHECK(vec.is_inline());

    auto& second = vec.emplace_back(last_copied_value, 13);
    CHECK(second.value == 13);
    CHECK(vec.size() == 2);
}

TEST_CASE("SmallVector push_back preserves move-only resources across first overflow",
          "[small_vector][inline_to_heap][push_back]")
{
    MovePushVector vec;
    auto source = std::make_unique<int>(7);
    auto extra = std::make_unique<int>(11);
    auto* first_resource = source.get();
    auto* second_resource = extra.get();
    auto* inline_base = vec.data();

    vec.push_back(std::move(source));
    CHECK(source == nullptr);
    REQUIRE(vec.size() == 1);
    REQUIRE(vec.is_inline());

    // 堆上两项都已构造，此处只通过堆数组读取存活元素。
    vec.push_back(std::move(extra));
    CHECK(extra == nullptr);
    REQUIRE(vec.size() == 2);
    REQUIRE_FALSE(vec.is_inline());
    REQUIRE(vec.data() != nullptr);
    REQUIRE(vec.data() != inline_base);
    CHECK(vec.capacity() >= 2);
    CHECK(vec.data()[0].get() == first_resource);
    CHECK(vec.data()[1].get() == second_resource);
}

TEST_CASE("SmallVector pop_back destroys only the last inline element and reuses its slot",
          "[small_vector][inline_mutation][pop_back][lifetime]")
{
    InlineCounts first_counts;
    InlineCounts tail_counts;
    {
        EmplaceVector vec;
        auto* inline_base = vec.data();
        auto& first = vec.emplace_back(first_counts, 7);
        auto& tail = vec.emplace_back(tail_counts, 11);
        const auto tail_address = reinterpret_cast<std::uintptr_t>(&tail);

        vec.pop_back();
        REQUIRE(vec.size() == 1);
        REQUIRE(first_counts.live == 1);
        CHECK(first_counts.destroyed == 0);
        CHECK(first.value == 7);
        REQUIRE(tail_counts.live == 0);
        CHECK(tail_counts.destroyed == 1);
        CHECK(vec.capacity() == 3);
        CHECK(vec.data() == inline_base);
        CHECK(vec.is_inline());

        // tail 引用已经失效。只比较销毁前记录的地址，不访问被销毁的对象。
        auto& replacement = vec.emplace_back(tail_counts, 13);
        CHECK(reinterpret_cast<std::uintptr_t>(&replacement) == tail_address);
        CHECK(replacement.value == 13);
        REQUIRE(vec.size() == 2);
        vec.pop_back();
        REQUIRE(vec.size() == 1);
        vec.pop_back();
        CHECK(vec.empty());
        CHECK(vec.capacity() == 3);
        CHECK(vec.data() == inline_base);
        CHECK(vec.is_inline());
        CHECK(first_counts.destroyed == 1);
        CHECK(tail_counts.destroyed == 2);
    }
    CHECK(first_counts.live == 0);
    CHECK(tail_counts.live == 0);
    CHECK(first_counts.destroyed == 1);
    CHECK(tail_counts.destroyed == 2);
}

TEST_CASE("SmallVector clear destroys the live range and retains reusable inline storage",
          "[small_vector][inline_mutation][clear][lifetime]")
{
    InlineCounts counts;
    {
        EmplaceVector vec;
        auto* inline_base = vec.data();
        (void)vec.emplace_back(counts, 7);
        (void)vec.emplace_back(counts, 11);

        vec.clear();
        REQUIRE(vec.empty());
        CHECK(vec.size() == 0);
        REQUIRE(counts.live == 0);
        CHECK(counts.destroyed == 2);
        CHECK(vec.capacity() == 3);
        CHECK(vec.data() == inline_base);
        CHECK(vec.is_inline());

        // 重复清空不能再次销毁旧元素。下一次构造应从首槽位开始。
        vec.clear();
        CHECK(counts.destroyed == 2);
        auto& replacement = vec.emplace_back(counts, 13);
        CHECK(&replacement == inline_base);
        CHECK(replacement.value == 13);
        CHECK(vec.size() == 1);
    }
    CHECK(counts.live == 0);
    CHECK(counts.constructed == 3);
    CHECK(counts.destroyed == 3);
}

TEST_CASE("SmallVector first overflow copies when moving may throw and keeps heap storage on clear",
          "[small_vector][inline_to_heap][lifetime]")
{
    GrowthCounts counts;
    {
        SmallVector<GrowthProbe<false>, 2> vec;
        auto* inline_base = vec.data();
        (void)vec.emplace_back(counts, 7);
        (void)vec.emplace_back(counts, 11);
        REQUIRE(vec.is_inline());

        auto& tail = vec.emplace_back(counts, 13);
        REQUIRE(vec.size() == 3);
        REQUIRE_FALSE(vec.is_inline());
        auto* heap = vec.data();
        REQUIRE(heap != nullptr);
        REQUIRE(heap != inline_base);
        const auto heap_capacity = vec.capacity();
        CHECK(heap_capacity >= 3);
        CHECK(heap[0].value == 7);
        CHECK(heap[1].value == 11);
        CHECK(&tail == heap + 2);
        CHECK(tail.value == 13);
        CHECK(counts.copy_attempts == 2);
        CHECK(counts.moves == 0);
        CHECK(counts.live == 3);
        CHECK(counts.destroyed == 2); // 原内联元素在提交迁移前销毁。

        vec.pop_back();
        REQUIRE(vec.size() == 2);
        REQUIRE(counts.live == 2);
        CHECK(counts.destroyed == 3);
        CHECK(heap[1].value == 11);
        REQUIRE(vec.data() == heap);
        auto& replacement = vec.emplace_back(counts, 17);
        CHECK(&replacement == heap + 2);
        CHECK(replacement.value == 17);

        vec.clear();
        REQUIRE(vec.empty());
        REQUIRE(counts.live == 0);
        CHECK(counts.destroyed == 6);
        CHECK(vec.capacity() == heap_capacity);
        CHECK_FALSE(vec.is_inline());
        REQUIRE(vec.data() == heap);

        auto& first_after_clear = vec.emplace_back(counts, 19);
        CHECK(&first_after_clear == heap);
        CHECK(first_after_clear.value == 19);
        CHECK(counts.live == 1);
    }
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 7);
    // 计数只验证元素生命周期，堆存储有无泄漏由 ASan/LSan 补充检查。
}

TEST_CASE("SmallVector first overflow reads a self-referenced value before moving the source",
          "[small_vector][inline_to_heap][aliasing]")
{
    GrowthCounts counts;
    {
        SmallVector<GrowthProbe<true>, 2> vec;
        auto& first = vec.emplace_back(counts, 7);
        (void)vec.emplace_back(counts, 11);
        REQUIRE(vec.is_inline());

        // 传入自己的首元素。迁移后旧引用失效，后面只读新堆上的元素。
        vec.push_back(first);
        REQUIRE(vec.size() == 3);
        REQUIRE_FALSE(vec.is_inline());
        auto* heap = vec.data();
        REQUIRE(heap != nullptr);
        CHECK(heap[0].value == 7);
        CHECK(heap[1].value == 11);
        CHECK(heap[2].value == 7);
        CHECK(counts.copy_attempts == 1); // 只复制用于追加的实参。
        CHECK(counts.moves == 2);
        CHECK(counts.destroyed == 2);
    }
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 5);
}

TEST_CASE("SmallVector first overflow leaves inline elements untouched when tail construction fails",
          "[small_vector][inline_to_heap][exception]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 2> vec;
    auto* inline_base = vec.data();
    auto& first = vec.emplace_back(counts, 7);
    auto& second = vec.emplace_back(counts, 11);

    REQUIRE_THROWS_AS(vec.emplace_back(counts, 13, true), std::runtime_error);
    REQUIRE(vec.is_inline());
    REQUIRE(vec.size() == 2);
    REQUIRE(counts.live == 2);
    CHECK(vec.data() == inline_base);
    CHECK(vec.capacity() == 2);
    CHECK(counts.copy_attempts == 0);
    CHECK(counts.moves == 0);
    CHECK(counts.destroyed == 0);
    CHECK(first.value == 7);
    CHECK(second.value == 11);
}

TEST_CASE("SmallVector first overflow rolls back a partially copied heap range",
          "[small_vector][inline_to_heap][exception][lifetime]")
{
    GrowthCounts counts;
    {
        SmallVector<GrowthProbe<false>, 2> vec;
        auto* inline_base = vec.data();
        auto& first = vec.emplace_back(counts, 7);
        auto& second = vec.emplace_back(counts, 11);
        counts.copies_before_throw = 1;

        // 尾元素和第一个搬迁副本已经构造，第二次复制失败。
        REQUIRE_THROWS_AS(vec.emplace_back(counts, 13), std::runtime_error);
        REQUIRE(vec.is_inline());
        REQUIRE(vec.size() == 2);
        REQUIRE(counts.live == 2);
        CHECK(vec.data() == inline_base);
        CHECK(vec.capacity() == 2);
        CHECK(counts.copy_attempts == 2);
        CHECK(counts.moves == 0);
        CHECK(counts.destroyed == 2);
        CHECK(first.value == 7);
        CHECK(second.value == 11);

        counts.copies_before_throw = -1;
        auto& tail = vec.emplace_back(counts, 17);
        CHECK(tail.value == 17);
        CHECK(vec.size() == 3);
        CHECK_FALSE(vec.is_inline());
        CHECK(counts.live == 3);
        CHECK(counts.destroyed == 4);
    }
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 7);
}

TEST_CASE("SmallVector first overflow keeps over-aligned elements aligned",
          "[small_vector][inline_to_heap][alignment]")
{
    SmallVector<OverAligned, 1> vec;
    auto* inline_base = vec.data();
    vec.emplace_back().value = 7;
    auto& tail = vec.emplace_back();
    tail.value = 11;

    REQUIRE(vec.size() == 2);
    REQUIRE_FALSE(vec.is_inline());
    auto* heap = vec.data();
    REQUIRE(heap != nullptr);
    REQUIRE(heap != inline_base);
    CHECK(reinterpret_cast<std::uintptr_t>(heap) % alignof(OverAligned) == 0);
    CHECK(reinterpret_cast<std::uintptr_t>(&tail) % alignof(OverAligned) == 0);
    CHECK(&tail == heap + 1);
    CHECK(heap[0].value == 7);
    CHECK(tail.value == 11);
}

TEST_CASE("SmallVector repeatedly grows a full heap without losing move-only elements",
          "[small_vector][heap_growth]")
{
    SmallVector<std::unique_ptr<int>, 1> vec;
    vec.push_back(std::make_unique<int>(0));
    vec.push_back(std::make_unique<int>(1));
    REQUIRE_FALSE(vec.is_inline());
    REQUIRE(vec.data() != nullptr);
    const auto first_resource = reinterpret_cast<std::uintptr_t>(vec.data()[0].get());

    for (int round = 0; round < 2; ++round)
    {
        const auto old_capacity = vec.capacity();
        for (std::size_t i = vec.size(); i < old_capacity; ++i)
        {
            auto* heap = vec.data();
            vec.push_back(std::make_unique<int>(static_cast<int>(i)));
            REQUIRE(vec.data() == heap); // 有空槽时不重新分配。
        }
        REQUIRE(vec.size() == old_capacity);
        // 提交后旧堆已释放，只保留数值地址用于比较。
        const auto old_address = reinterpret_cast<std::uintptr_t>(vec.data());
        auto& tail = vec.emplace_back(std::make_unique<int>(static_cast<int>(old_capacity)));

        REQUIRE(vec.size() == old_capacity + 1);
        REQUIRE(vec.capacity() == old_capacity * 2);
        REQUIRE_FALSE(vec.is_inline());
        auto* heap = vec.data();
        REQUIRE(heap != nullptr);
        CHECK(reinterpret_cast<std::uintptr_t>(heap) != old_address);
        CHECK(&tail == heap + old_capacity);
        for (std::size_t i = 0; i < vec.size(); ++i)
        {
            REQUIRE(heap[i] != nullptr);
            CHECK(*heap[i] == static_cast<int>(i));
        }
        CHECK(reinterpret_cast<std::uintptr_t>(heap[0].get()) == first_resource);
    }
    // 旧堆释放与当前堆最终释放由 ASan/LSan 补充检查。
}

TEST_CASE("SmallVector heap growth reads an aliased source before relocating it",
          "[small_vector][heap_growth][aliasing][lifetime]")
{
    GrowthCounts counts;
    {
        SmallVector<GrowthProbe<true>, 1> vec;
        fill_first_heap(vec, counts);
        const auto old_size = vec.size();
        const int moved_before = counts.moves;
        const int copied_before = counts.copy_attempts;
        const int destroyed_before = counts.destroyed;

        // 搬迁会改写旧元素，因此要先用旧堆上的首元素构造新尾。
        vec.push_back(vec.data()[0]);
        REQUIRE(vec.size() == old_size + 1);
        REQUIRE_FALSE(vec.is_inline());
        auto* heap = vec.data();
        REQUIRE(heap != nullptr);
        for (std::size_t i = 0; i < old_size; ++i)
        {
            CHECK(heap[i].value == static_cast<int>(i));
        }
        CHECK(heap[old_size].value == 0);
        CHECK(counts.copy_attempts == copied_before + 1);
        CHECK(counts.moves == moved_before + static_cast<int>(old_size));
        CHECK(counts.destroyed == destroyed_before + static_cast<int>(old_size));
    }
    CHECK(counts.live == 0);
}

TEST_CASE("SmallVector heap growth leaves the original heap untouched when the new tail throws",
          "[small_vector][heap_growth][exception]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 1> vec;
    fill_first_heap(vec, counts);
    const auto old_size = vec.size();
    const auto old_capacity = vec.capacity();
    auto* heap = vec.data();
    const auto before = counts;

    REQUIRE_THROWS_AS(vec.emplace_back(counts, 99, true), std::runtime_error);
    REQUIRE(vec.data() == heap);
    REQUIRE(vec.size() == old_size);
    REQUIRE(vec.capacity() == old_capacity);
    REQUIRE_FALSE(vec.is_inline());
    REQUIRE(counts.live == before.live);
    CHECK(counts.copy_attempts == before.copy_attempts);
    CHECK(counts.moves == before.moves);
    CHECK(counts.destroyed == before.destroyed);
    for (std::size_t i = 0; i < old_size; ++i)
    {
        CHECK(heap[i].value == static_cast<int>(i));
    }
}

TEST_CASE("SmallVector heap growth rolls back a failed copy and keeps the old heap usable",
          "[small_vector][heap_growth][exception][lifetime]")
{
    GrowthCounts counts;
    {
        SmallVector<GrowthProbe<false>, 1> vec;
        fill_first_heap(vec, counts);
        const auto old_size = vec.size();
        const auto old_capacity = vec.capacity();
        auto* old_heap = vec.data();
        const auto before = counts;
        counts.copies_before_throw = 1;

        // 第二次复制失败，新堆中只有尾元素和一个副本需要销毁。
        REQUIRE_THROWS_AS(vec.emplace_back(counts, 99), std::runtime_error);
        REQUIRE(vec.data() == old_heap);
        REQUIRE(vec.size() == old_size);
        REQUIRE(vec.capacity() == old_capacity);
        REQUIRE_FALSE(vec.is_inline());
        REQUIRE(counts.live == before.live);
        CHECK(counts.copy_attempts == before.copy_attempts + 2);
        CHECK(counts.moves == before.moves);
        CHECK(counts.destroyed == before.destroyed + 2);
        for (std::size_t i = 0; i < old_size; ++i)
        {
            CHECK(old_heap[i].value == static_cast<int>(i));
        }

        counts.copies_before_throw = -1;
        auto& tail = vec.emplace_back(counts, 101);
        REQUIRE(vec.size() == old_size + 1);
        CHECK(tail.value == 101);
        CHECK(counts.copy_attempts == before.copy_attempts + 2 + static_cast<int>(old_size));
        CHECK(counts.moves == before.moves);
        CHECK(counts.live == before.live + 1);
        CHECK(counts.destroyed == before.destroyed + 2 + static_cast<int>(old_size));
    }
    CHECK(counts.live == 0);
}

TEST_CASE("SmallVector reserve within capacity preserves storage and live elements",
          "[small_vector][reserve][lifetime]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<false>, 2> vec;
    (void)vec.emplace_back(counts, 10);
    static_assert(std::is_same_v<decltype(vec.reserve(0)), void>);

    SECTION("inline storage")
    {
        REQUIRE(vec.is_inline());
    }
    SECTION("heap storage")
    {
        (void)vec.emplace_back(counts, 20);
        (void)vec.emplace_back(counts, 30);
        REQUIRE_FALSE(vec.is_inline());
    }

    const auto address = reinterpret_cast<std::uintptr_t>(vec.data());
    const auto size = vec.size();
    const auto capacity = vec.capacity();
    const auto inline_mode = vec.is_inline();
    const auto before = counts;
    counts.copies_before_throw = 0;

    // 小于或等于现有容量时，连一次可能抛异常的复制都不应发生。
    vec.reserve(0);
    vec.reserve(capacity - 1);
    vec.reserve(capacity);

    CHECK(reinterpret_cast<std::uintptr_t>(vec.data()) == address);
    CHECK(vec.size() == size);
    CHECK(vec.capacity() == capacity);
    CHECK(vec.is_inline() == inline_mode);
    CHECK(counts.live == before.live);
    CHECK(counts.copy_attempts == before.copy_attempts);
    CHECK(counts.moves == before.moves);
    CHECK(counts.destroyed == before.destroyed);
}

TEST_CASE("SmallVector reserve can prepare raw slots for an empty immovable type",
          "[small_vector][reserve][lifetime]")
{
    InlineCounts counts;
    {
        SmallVector<InlineElement, 2> vec;

        // 空容器无需搬迁元素，即使 T 无法默认构造、复制或移动。
        vec.reserve(9);
        CHECK(vec.empty());
        CHECK(vec.size() == 0);
        REQUIRE(vec.capacity() >= 9);
        REQUIRE_FALSE(vec.is_inline());
        CHECK(counts.attempts == 0);
        CHECK(counts.live == 0);
        CHECK(counts.destroyed == 0);

        auto* heap = vec.data();
        auto& element = vec.emplace_back(counts, 42);
        CHECK(&element == heap);
        CHECK(element.value == 42);
        CHECK(counts.attempts == 1);

        // 有活对象后，超出现有容量的 reserve 需要搬迁，应拒绝本次请求。
        const auto capacity = vec.capacity();
        REQUIRE_THROWS_AS(vec.reserve(capacity + 1), std::length_error);
        REQUIRE(vec.data() == heap);
        CHECK(vec.size() == 1);
        CHECK(vec.capacity() == capacity);
        CHECK(element.value == 42);
        CHECK(counts.attempts == 1);
        CHECK(counts.live == 1);
        CHECK(counts.destroyed == 0);
    }
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 1);
}

TEST_CASE("SmallVector reserve moves inline resources to the requested heap capacity",
          "[small_vector][reserve]")
{
    SmallVector<std::unique_ptr<int>, 3> vec;
    auto& first = vec.emplace_back(std::make_unique<int>(10));
    (void)vec.emplace_back(std::make_unique<int>(20));
    const auto resource = reinterpret_cast<std::uintptr_t>(first.get());
    REQUIRE(vec.is_inline());

    // 请求超过自动翻倍的容量，且当前内联缓冲区仍有空位。
    vec.reserve(9);

    REQUIRE(vec.size() == 2);
    CHECK(vec.capacity() >= 9);
    REQUIRE_FALSE(vec.is_inline());
    auto* heap = vec.data();
    REQUIRE(heap != nullptr);
    REQUIRE(heap[0] != nullptr);
    REQUIRE(heap[1] != nullptr);
    CHECK(*heap[0] == 10);
    CHECK(*heap[1] == 20);
    CHECK(reinterpret_cast<std::uintptr_t>(heap[0].get()) == resource);
}

TEST_CASE("SmallVector reserve grows a heap with spare capacity without appending",
          "[small_vector][reserve][lifetime]")
{
    GrowthCounts counts;
    {
        SmallVector<GrowthProbe<true>, 2> vec;
        (void)vec.emplace_back(counts, 10);
        (void)vec.emplace_back(counts, 20);
        (void)vec.emplace_back(counts, 30);
        REQUIRE_FALSE(vec.is_inline());
        REQUIRE(vec.size() == 3);
        REQUIRE(vec.size() < vec.capacity());
        const auto size = vec.size();
        const auto requested = vec.capacity() + 5;
        const auto old_address = reinterpret_cast<std::uintptr_t>(vec.data());
        const auto before = counts;

        vec.reserve(requested);

        REQUIRE(vec.size() == size);
        CHECK(vec.capacity() >= requested);
        REQUIRE_FALSE(vec.is_inline());
        auto* heap = vec.data();
        REQUIRE(heap != nullptr);
        CHECK(reinterpret_cast<std::uintptr_t>(heap) != old_address);
        CHECK(heap[0].value == 10);
        CHECK(heap[1].value == 20);
        CHECK(heap[2].value == 30);
        // 只搬迁现存元素，旧堆块由泄漏检测补充验证。
        CHECK(counts.live == before.live);
        CHECK(counts.moves == before.moves + static_cast<int>(size));
        CHECK(counts.copy_attempts == before.copy_attempts);
        CHECK(counts.destroyed == before.destroyed + static_cast<int>(size));
    }
    CHECK(counts.live == 0);
}

TEST_CASE("SmallVector reserve rolls back a partial copy and can retry",
          "[small_vector][reserve][exception][lifetime]")
{
    GrowthCounts counts;
    {
        SmallVector<GrowthProbe<false>, 3> vec;
        auto& first = vec.emplace_back(counts, 10);
        auto& second = vec.emplace_back(counts, 20);
        const auto* address = vec.data();
        const auto capacity = vec.capacity();
        const auto before = counts;
        counts.copies_before_throw = 1;

        // 第二次复制抛出后，只有第一个副本需要销毁。
        REQUIRE_THROWS_AS(vec.reserve(9), std::runtime_error);
        REQUIRE(vec.data() == address);
        REQUIRE(vec.size() == 2);
        REQUIRE(vec.capacity() == capacity);
        REQUIRE(vec.is_inline());
        CHECK(first.value == 10);
        CHECK(second.value == 20);
        CHECK(counts.live == before.live);
        CHECK(counts.copy_attempts == before.copy_attempts + 2);
        CHECK(counts.moves == before.moves);
        CHECK(counts.destroyed == before.destroyed + 1);

        counts.copies_before_throw = -1;
        vec.reserve(9);
        REQUIRE(vec.size() == 2);
        CHECK(vec.capacity() >= 9);
        REQUIRE_FALSE(vec.is_inline());
        auto* heap = vec.data();
        REQUIRE(heap != nullptr);
        CHECK(heap[0].value == 10);
        CHECK(heap[1].value == 20);
        CHECK(counts.live == before.live);
        CHECK(counts.copy_attempts == before.copy_attempts + 4);
        CHECK(counts.moves == before.moves);
        CHECK(counts.destroyed == before.destroyed + 3);
    }
    CHECK(counts.live == 0);
}

TEST_CASE("SmallVector reserve rejects a request beyond the allocator limit",
          "[small_vector][reserve][exception]")
{
    SmallVector<OverAligned, 2> vec;
    auto& element = vec.emplace_back(OverAligned{42});
    const auto* address = vec.data();

    // 元素占用多个字节，size_t 的最大值一定超出 allocator 的元素数量上限。
    REQUIRE_THROWS_AS(vec.reserve(std::numeric_limits<std::size_t>::max()), std::length_error);

    REQUIRE(vec.data() == address);
    REQUIRE(vec.size() == 1);
    CHECK(vec.capacity() == 2);
    CHECK(vec.is_inline());
    CHECK(element.value == 42);
}

TEST_CASE("SmallVector reserve replaces an empty heap for an immovable type",
          "[small_vector][reserve][lifetime]")
{
    InlineCounts counts;
    SmallVector<InlineElement, 2> vec;
    vec.reserve(9);
    REQUIRE_FALSE(vec.is_inline());
    REQUIRE(vec.empty());
    REQUIRE(vec.capacity() >= 9);

    // 两次预留之间没有活对象，但旧堆块仍归容器所有，由泄漏检测检查它是否释放。
    const auto requested = vec.capacity() + 1;
    vec.reserve(requested);

    CHECK(vec.capacity() >= requested);
    CHECK(vec.empty());
    CHECK_FALSE(vec.is_inline());
    CHECK(counts.attempts == 0);
    CHECK(counts.destroyed == 0);
}

TEST_CASE("SmallVector copy construction of an empty source uses local inline storage",
          "[small_vector][copy_construction][lifetime]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 2> source;

    SECTION("inline source")
    {
        REQUIRE(source.is_inline());
    }
    SECTION("empty source retaining a heap allocation")
    {
        source.reserve(9);
        REQUIRE_FALSE(source.is_inline());
    }

    const auto* source_address = source.data();
    const auto source_capacity = source.capacity();
    const auto source_inline = source.is_inline();
    REQUIRE(source.empty());

    // 容量是源对象的存储状态，拷贝空容器无需拷贝其备用空间或构造 T。
    const auto copy = std::as_const(source);
    check_default_state(copy);
    CHECK(copy.data() != source_address);
    CHECK(source.data() == source_address);
    CHECK(source.capacity() == source_capacity);
    CHECK(source.is_inline() == source_inline);
    CHECK(source.empty());
    CHECK(counts.live == 0);
    CHECK(counts.copy_attempts == 0);
    CHECK(counts.moves == 0);
    CHECK(counts.destroyed == 0);
}

TEST_CASE("SmallVector copy construction copies inline elements with deleted move constructors",
          "[small_vector][copy_construction]")
{
    int first_copied = -1;
    int second_copied = -1;
    SmallVector<PushCopyProbe, 3> source;
    auto& first = source.emplace_back(first_copied, 10);
    auto& second = source.emplace_back(second_copied, 20);
    REQUIRE(source.is_inline());

    // 通过两个复制记录验证源值，避免把内联 data() 当作元素数组访问。
    const auto copy = std::as_const(source);
    CHECK(copy.size() == 2);
    CHECK(copy.capacity() == 3);
    CHECK(copy.is_inline());
    CHECK(copy.data() != source.data());
    CHECK(first_copied == 10);
    CHECK(second_copied == 20);
    CHECK(first.value == 10);
    CHECK(second.value == 20);
    CHECK(source.size() == 2);
}

TEST_CASE("SmallVector copy construction fits a small heap-backed source into inline storage",
          "[small_vector][copy_construction][lifetime]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 2> source;
    source.reserve(9);
    (void)source.emplace_back(counts, 10);
    (void)source.emplace_back(counts, 20);
    REQUIRE_FALSE(source.is_inline());
    auto* source_heap = source.data();
    const auto source_capacity = source.capacity();

    {
        // size == N 时目标可以用自己的内联槽，源容器继续持有原来的堆块。
        const auto copy = std::as_const(source);
        CHECK(copy.size() == 2);
        CHECK(copy.capacity() == 2);
        CHECK(copy.is_inline());
        CHECK(copy.data() != source_heap);
        CHECK(counts.copy_attempts == 2);
        CHECK(counts.moves == 0);
        CHECK(counts.live == 4);
    }

    REQUIRE(source.data() == source_heap);
    REQUIRE(source.size() == 2);
    CHECK(source.capacity() == source_capacity);
    CHECK_FALSE(source.is_inline());
    CHECK(source_heap[0].value == 10);
    CHECK(source_heap[1].value == 20);
    CHECK(counts.live == 2);
    CHECK(counts.destroyed == 2);
}

TEST_CASE("SmallVector copy construction gives a large copy its own heap",
          "[small_vector][copy_construction][lifetime]")
{
    GrowthCounts counts;
    {
        SmallVector<GrowthProbe<true>, 2> source;
        source.reserve(9);
        (void)source.emplace_back(counts, 10);
        (void)source.emplace_back(counts, 20);
        (void)source.emplace_back(counts, 30);
        REQUIRE_FALSE(source.is_inline());
        REQUIRE(source.size() == 3);
        auto* source_heap = source.data();

        {
            auto copy = std::as_const(source);
            REQUIRE(copy.size() == 3);
            CHECK(copy.capacity() >= copy.size());
            REQUIRE_FALSE(copy.is_inline());
            auto* copy_heap = copy.data();
            REQUIRE(copy_heap != nullptr);
            REQUIRE(copy_heap != source_heap);
            CHECK(copy_heap[0].value == 10);
            CHECK(copy_heap[1].value == 20);
            CHECK(copy_heap[2].value == 30);
            CHECK(counts.copy_attempts == 3);
            CHECK(counts.moves == 0);
            CHECK(counts.live == 6);

            // 修改目标元素只能影响目标，源元素的生命周期也独立。
            copy_heap[0].value = 99;
            CHECK(source_heap[0].value == 10);
        }

        REQUIRE(source.data() == source_heap);
        REQUIRE(source.size() == 3);
        CHECK(source_heap[0].value == 10);
        CHECK(counts.live == 3);
        CHECK(counts.destroyed == 3);
    }
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 6);
}

TEST_CASE("SmallVector copy construction destroys only the successful prefix if copying throws",
          "[small_vector][copy_construction][exception][lifetime]")
{
    using ProbeVector = SmallVector<GrowthProbe<true>, 2>;
    GrowthCounts counts;
    {
        ProbeVector source;

        SECTION("inline destination")
        {
            REQUIRE(source.is_inline());
        }
        SECTION("heap destination")
        {
            source.reserve(9);
            (void)source.emplace_back(counts, 5);
            REQUIRE_FALSE(source.is_inline());
        }

        auto& first = source.emplace_back(counts, 10);
        auto& second = source.emplace_back(counts, 20);
        const auto* source_address = source.data();
        const auto source_size = source.size();
        const auto source_capacity = source.capacity();
        counts.copies_before_throw = 1;

        // 第二次复制抛出。只销毁第一个目标对象，堆分支还需要释放目标块。
        REQUIRE_THROWS_AS(ProbeVector(std::as_const(source)), std::runtime_error);

        REQUIRE(source.data() == source_address);
        REQUIRE(source.size() == source_size);
        CHECK(source.capacity() == source_capacity);
        CHECK(first.value == 10);
        CHECK(second.value == 20);
        CHECK(counts.copy_attempts == 2);
        CHECK(counts.moves == 0);
        CHECK(counts.live == static_cast<int>(source_size));
        CHECK(counts.destroyed == 1);
    }
    CHECK(counts.live == 0);
}

TEST_CASE("SmallVector move construction of an empty inline source keeps separate inline storage",
          "[small_vector][move_construction]")
{
    SmallVector<NoDefault, 3> source;
    const auto* source_buffer = source.data();

    const auto target = std::move(source);

    // 两个空容器各有自己的内联缓冲区，也不需要默认构造元素。
    check_default_state(target);
    check_default_state(source);
    CHECK(source.data() == source_buffer);
    CHECK(target.data() != source_buffer);
}

TEST_CASE("SmallVector move construction transfers inline move-only elements",
          "[small_vector][move_construction]")
{
    SmallVector<std::unique_ptr<int>, 2> source;
    auto& first = source.emplace_back(std::make_unique<int>(10));
    (void)source.emplace_back(std::make_unique<int>(20));
    const auto resource = reinterpret_cast<std::uintptr_t>(first.get());
    const auto* source_buffer = source.data();

    auto target = std::move(source);

    REQUIRE(target.size() == 2);
    CHECK(target.capacity() == 2);
    REQUIRE(target.is_inline());
    CHECK(target.data() != source_buffer);
    REQUIRE(source.empty());
    REQUIRE(source.is_inline());
    REQUIRE(source.data() == source_buffer);
    auto& new_element = source.emplace_back(std::make_unique<int>(99));
    REQUIRE(new_element != nullptr);
    CHECK(*new_element == 99);

    // 使用已经验收的 reserve 把目标元素搬到堆上再读，避免依赖内联数组访问。
    target.reserve(9);
    REQUIRE_FALSE(target.is_inline());
    auto* heap = target.data();
    REQUIRE(heap != nullptr);
    REQUIRE(heap[0] != nullptr);
    REQUIRE(heap[1] != nullptr);
    CHECK(*heap[0] == 10);
    CHECK(*heap[1] == 20);
    CHECK(reinterpret_cast<std::uintptr_t>(heap[0].get()) == resource);
}

TEST_CASE("SmallVector move construction falls back to copying inline elements when moves may throw",
          "[small_vector][move_construction][exception][lifetime]")
{
    using ProbeVector = SmallVector<GrowthProbe<false>, 2>;
    GrowthCounts counts;
    ProbeVector source;
    auto& first = source.emplace_back(counts, 10);
    auto& second = source.emplace_back(counts, 20);
    const auto* source_buffer = source.data();

    SECTION("successful fallback destroys the source elements")
    {
        const auto target = std::move(source);
        CHECK(target.size() == 2);
        CHECK(target.capacity() == 2);
        CHECK(target.is_inline());
        CHECK(target.data() != source_buffer);
        check_default_state(source);
        CHECK(source.data() == source_buffer);
        CHECK(counts.copy_attempts == 2);
        CHECK(counts.moves == 0);
        CHECK(counts.live == 2);
        CHECK(counts.destroyed == 2);
    }
    SECTION("failed fallback preserves the source elements")
    {
        counts.copies_before_throw = 1;
        REQUIRE_THROWS_AS(ProbeVector(std::move(source)), std::runtime_error);
        REQUIRE(source.size() == 2);
        CHECK(source.is_inline());
        REQUIRE(source.data() == source_buffer);
        CHECK(first.value == 10);
        CHECK(second.value == 20);
        CHECK(counts.copy_attempts == 2);
        CHECK(counts.moves == 0);
        CHECK(counts.live == 2);
        CHECK(counts.destroyed == 1);
    }
}

TEST_CASE("SmallVector move construction supports inline elements with deleted moves",
          "[small_vector][move_construction]")
{
    int copied_value = -1;
    SmallVector<PushCopyProbe, 2> source;
    (void)source.emplace_back(copied_value, 42);

    // 元素只有复制构造。容器移动成功后仍然要清空源容器。
    const auto target = std::move(source);
    CHECK(target.size() == 1);
    CHECK(target.is_inline());
    CHECK(copied_value == 42);
    check_default_state(source);
}

TEST_CASE("SmallVector move construction takes ownership of the source heap",
          "[small_vector][move_construction][lifetime]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 2> source;
    source.reserve(9);
    REQUIRE_FALSE(source.is_inline());

    SECTION("only one element lives in the source heap")
    {
        (void)source.emplace_back(counts, 10);
    }
    SECTION("the source heap has no live elements")
    {
        REQUIRE(source.empty());
    }

    auto* source_heap = source.data();
    const auto size = source.size();
    const auto capacity = source.capacity();
    const auto before = counts;

    {
        // 空堆和小堆都可以直接接管，按存储模式分支，不按元素数量分支。
        const auto target = std::move(source);
        REQUIRE_FALSE(target.is_inline());
        REQUIRE(target.data() == source_heap);
        REQUIRE(target.size() == size);
        CHECK(target.capacity() == capacity);
        CHECK(counts.live == before.live);
        CHECK(counts.copy_attempts == before.copy_attempts);
        CHECK(counts.moves == before.moves);
        CHECK(counts.destroyed == before.destroyed);
        check_default_state(source);
        REQUIRE(source.data() != source_heap);
        if (size != 0) { CHECK(target.data()->value == 10); }
    }

    CHECK(counts.live == 0);
    CHECK(counts.destroyed == before.destroyed + static_cast<int>(size));
    auto& new_element = source.emplace_back(counts, 99);
    CHECK(source.is_inline());
    CHECK(new_element.value == 99);
}

TEST_CASE("SmallVector failed inline move destroys the target prefix and leaves the source valid",
          "[small_vector][move_construction][exception][lifetime]")
{
    InlineCounts counts;
    {
        ThrowingMoveVector source;
        auto& first = source.emplace_back(counts, 10);
        auto& second = source.emplace_back(counts, 20, true);
        const auto* source_buffer = source.data();

        // 第二次移动抛出，源保留两个活对象，第一个的值已经被移动改变。
        REQUIRE_THROWS_AS(ThrowingMoveVector(std::move(source)), std::runtime_error);

        REQUIRE(source.size() == 2);
        CHECK(source.capacity() == 2);
        CHECK(source.is_inline());
        REQUIRE(source.data() == source_buffer);
        CHECK(first.value == -1);
        CHECK(second.value == 20);
        CHECK(counts.attempts == 4);
        CHECK(counts.constructed == 3);
        CHECK(counts.live == 2);
        CHECK(counts.destroyed == 1);
    }
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 3);
}

TEST_CASE("SmallVector move assignment releases the old target and takes ownership of a heap",
          "[small_vector][move_assignment][lifetime]")
{
    GrowthCounts source_counts;
    GrowthCounts target_counts;
    {
        SmallVector<GrowthProbe<true>, 2> source;
        source.reserve(9);
        (void)source.emplace_back(source_counts, 10);
        REQUIRE_FALSE(source.is_inline());

        SmallVector<GrowthProbe<true>, 2> target;
        SECTION("target starts inline")
        {
            REQUIRE(target.is_inline());
        }
        SECTION("target already owns its own heap")
        {
            target.reserve(7);
            REQUIRE_FALSE(target.is_inline());
        }
        (void)target.emplace_back(target_counts, 20);

        auto* source_heap = source.data();
        const auto source_capacity = source.capacity();

        // 源虽只有一个元素，仍直接接管它的堆。旧目标堆的释放由泄漏检测补充验证。
        auto& result = (target = std::move(source));

        CHECK(&result == &target);
        REQUIRE_FALSE(target.is_inline());
        REQUIRE(target.data() == source_heap);
        REQUIRE(target.size() == 1);
        CHECK(target.capacity() == source_capacity);
        CHECK(target.data()->value == 10);
        check_default_state(source);
        CHECK(source_counts.live == 1);
        CHECK(source_counts.copy_attempts == 0);
        CHECK(source_counts.moves == 0);
        CHECK(source_counts.destroyed == 0);
        CHECK(target_counts.live == 0);
        CHECK(target_counts.destroyed == 1);
    }
    CHECK(source_counts.live == 0);
    CHECK(source_counts.destroyed == 1);
    CHECK(target_counts.destroyed == 1);
}

TEST_CASE("SmallVector move assignment constructs inline elements over an existing target",
          "[small_vector][move_assignment][lifetime]")
{
    GrowthCounts source_counts;
    GrowthCounts target_counts;
    SmallVector<GrowthProbe<true>, 2> source;
    (void)source.emplace_back(source_counts, 10);
    (void)source.emplace_back(source_counts, 20);
    REQUIRE(source.is_inline());
    const auto* source_buffer = source.data();

    SmallVector<GrowthProbe<true>, 2> target;
    int expected_relocations = 2;
    SECTION("target starts inline")
    {
        REQUIRE(target.is_inline());
        expected_relocations = 4; // 双方的内联槽都有活元素，需要临时缓冲。
    }
    SECTION("target starts on the heap")
    {
        target.reserve(7);
        REQUIRE_FALSE(target.is_inline());
    }
    (void)target.emplace_back(target_counts, 30);

    target = std::move(source);

    // 目标在自己的内联槽构造；每个被搬迁的源元素和临时元素各析构一次。
    REQUIRE(target.is_inline());
    REQUIRE(target.size() == 2);
    CHECK(target.capacity() == 2);
    CHECK(target.data() != source_buffer);
    check_default_state(source);
    CHECK(source.data() == source_buffer);
    CHECK(source_counts.live == 2);
    CHECK(source_counts.moves == expected_relocations);
    CHECK(source_counts.copy_attempts == 0);
    CHECK(source_counts.destroyed == expected_relocations);
    CHECK(target_counts.live == 0);
    CHECK(target_counts.destroyed == 1);

    // 借助已验收的 reserve 验证值和顺序，避免把内联 data() 当作 T 数组使用。
    target.reserve(9);
    REQUIRE_FALSE(target.is_inline());
    auto* heap = target.data();
    REQUIRE(heap != nullptr);
    CHECK(heap[0].value == 10);
    CHECK(heap[1].value == 20);

    auto& reused = source.emplace_back(source_counts, 99);
    CHECK(source.is_inline());
    CHECK(reused.value == 99);
}

TEST_CASE("SmallVector move assignment handles both storage modes of an empty source",
          "[small_vector][move_assignment][lifetime]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 2> source;
    SECTION("empty inline source")
    {
        REQUIRE(source.is_inline());
    }
    SECTION("empty source retaining a heap allocation")
    {
        source.reserve(9);
        REQUIRE_FALSE(source.is_inline());
    }
    REQUIRE(source.empty());
    const auto source_was_inline = source.is_inline();
    const auto source_capacity = source.capacity();
    const auto* source_address = source.data();

    SmallVector<GrowthProbe<true>, 2> target;
    target.reserve(7);
    (void)target.emplace_back(counts, 10);

    // size 为 0 的源仍可能拥有堆。赋值后目标必须释放旧块并接管该堆。
    target = std::move(source);

    CHECK(target.empty());
    CHECK(target.is_inline() == source_was_inline);
    CHECK(target.capacity() == source_capacity);
    if (source_was_inline) { CHECK(target.data() != source_address); }
    else { CHECK(target.data() == source_address); }
    check_default_state(source);
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 1);
    CHECK(counts.moves == 0);
    CHECK(counts.copy_attempts == 0);
}

TEST_CASE("SmallVector self move assignment preserves its storage and elements",
          "[small_vector][move_assignment][lifetime]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 2> vec;
    SECTION("inline storage")
    {
        REQUIRE(vec.is_inline());
    }
    SECTION("heap storage")
    {
        vec.reserve(9);
        REQUIRE_FALSE(vec.is_inline());
    }
    auto& element = vec.emplace_back(counts, 42);
    const auto* address = vec.data();
    const auto capacity = vec.capacity();
    const auto inline_mode = vec.is_inline();

    // 通过引用别名触发自移动。自移动检查必须早于任何销毁或释放。
    auto& alias = vec;
    auto& result = (vec = std::move(alias));

    CHECK(&result == &vec);
    REQUIRE(vec.data() == address);
    REQUIRE(vec.size() == 1);
    CHECK(vec.capacity() == capacity);
    CHECK(vec.is_inline() == inline_mode);
    CHECK(counts.live == 1);
    REQUIRE(counts.destroyed == 0);
    CHECK(counts.moves == 0);
    CHECK(counts.copy_attempts == 0);
    CHECK(element.value == 42);
}

TEST_CASE("SmallVector failed inline move assignment leaves a valid source and an empty target",
          "[small_vector][move_assignment][exception][lifetime]")
{
    InlineCounts source_counts;
    InlineCounts target_counts;
    {
        ThrowingMoveVector source;
        auto& first = source.emplace_back(source_counts, 10);
        auto& second = source.emplace_back(source_counts, 20, true);
        const auto* source_buffer = source.data();

        ThrowingMoveVector target;
        target.reserve(9);
        REQUIRE_FALSE(target.is_inline());
        (void)target.emplace_back(target_counts, 30);

        // 第二次移动抛出。旧目标和目标中已构造的前缀各析构一次，源仍拥有两个元素。
        REQUIRE_THROWS_AS(target = std::move(source), std::runtime_error);

        check_default_state(target);
        CHECK(target_counts.live == 0);
        CHECK(target_counts.destroyed == 1);
        REQUIRE(source.size() == 2);
        CHECK(source.capacity() == 2);
        CHECK(source.is_inline());
        REQUIRE(source.data() == source_buffer);
        CHECK(first.value == -1);
        CHECK(second.value == 20);
        CHECK(source_counts.live == 2);
        CHECK(source_counts.destroyed == 1);

        auto& reused = target.emplace_back(target_counts, 99);
        CHECK(target.is_inline());
        CHECK(reused.value == 99);
    }
    CHECK(source_counts.live == 0);
    CHECK(source_counts.destroyed == 3);
    CHECK(target_counts.live == 0);
    CHECK(target_counts.destroyed == 2);
}

TEST_CASE("SmallVector inline move assignment falls back to copying elements whose moves may throw",
          "[small_vector][move_assignment][exception][lifetime]")
{
    GrowthCounts source_counts;
    GrowthCounts target_counts;
    SmallVector<GrowthProbe<false>, 2> source;
    auto& first = source.emplace_back(source_counts, 10);
    auto& second = source.emplace_back(source_counts, 20);

    SmallVector<GrowthProbe<false>, 2> target;
    (void)target.emplace_back(target_counts, 30);

    SECTION("successful copies replace the target")
    {
        target = std::move(source);
        CHECK(target.size() == 2);
        CHECK(target.is_inline());
        check_default_state(source);
        CHECK(source_counts.copy_attempts == 4);
        CHECK(source_counts.live == 2);
        CHECK(source_counts.destroyed == 4);
    }
    SECTION("failure while staging leaves source values intact")
    {
        source_counts.copies_before_throw = 1;
        REQUIRE_THROWS_AS(target = std::move(source), std::runtime_error);
        check_default_state(target);
        REQUIRE(source.size() == 2);
        CHECK(first.value == 10);
        CHECK(second.value == 20);
        CHECK(source_counts.copy_attempts == 2);
        CHECK(source_counts.live == 2);
        CHECK(source_counts.destroyed == 1);
    }
    SECTION("failure while committing leaves both containers reusable")
    {
        // 两次暂存和一次提交成功，第二个提交槽抛出。
        source_counts.copies_before_throw = 3;
        REQUIRE_THROWS_AS(target = std::move(source), std::runtime_error);
        check_default_state(target);
        check_default_state(source);
        CHECK(source_counts.copy_attempts == 4);
        CHECK(source_counts.live == 0);
        CHECK(source_counts.destroyed == 5);
    }

    // 所有路径都使用复制回退，并清理目标的旧元素。
    CHECK(source_counts.moves == 0);
    CHECK(target_counts.live == 0);
    CHECK(target_counts.destroyed == 1);
}

TEST_CASE("SmallVector copy assignment replaces an existing target with independent inline elements",
          "[small_vector][copy_assignment][lifetime]")
{
    GrowthCounts source_counts;
    GrowthCounts target_counts;
    SmallVector<GrowthProbe<true>, 2> source;
    auto& first = source.emplace_back(source_counts, 10);
    auto& second = source.emplace_back(source_counts, 20);
    const auto* source_buffer = source.data();

    SmallVector<GrowthProbe<true>, 2> target;
    SECTION("target starts inline")
    {
        REQUIRE(target.is_inline());
    }
    SECTION("target starts on the heap")
    {
        target.reserve(7);
        REQUIRE_FALSE(target.is_inline());
    }
    (void)target.emplace_back(target_counts, 30);

    // 元素不能赋值。容器从 const 源复制构造新元素，释放目标原来的内容。
    auto& result = (target = std::as_const(source));

    CHECK(&result == &target);
    REQUIRE(target.size() == 2);
    REQUIRE(target.is_inline());
    CHECK(target.capacity() == 2);
    CHECK(target.data() != source_buffer);
    CHECK(target_counts.live == 0);
    CHECK(target_counts.destroyed == 1);
    CHECK(source_counts.live == 4);
    REQUIRE(source.size() == 2);
    REQUIRE(source.data() == source_buffer);
    CHECK(source.is_inline());
    CHECK(first.value == 10);
    CHECK(second.value == 20);

    // 将目标搬到堆上读值，内联槽仍通过已验证的生命周期接口访问。
    target.reserve(9);
    REQUIRE_FALSE(target.is_inline());
    auto* heap = target.data();
    REQUIRE(heap != nullptr);
    CHECK(heap[0].value == 10);
    CHECK(heap[1].value == 20);
    heap[0].value = 99;
    CHECK(first.value == 10);
}

TEST_CASE("SmallVector copy assignment fits a small heap-backed source into target inline storage",
          "[small_vector][copy_assignment]")
{
    SmallVector<int, 2> source;
    source.reserve(9);
    source.push_back(10);
    source.push_back(20);
    REQUIRE_FALSE(source.is_inline());
    auto* source_heap = source.data();
    const auto source_capacity = source.capacity();

    SmallVector<int, 2> target;
    SECTION("target starts inline")
    {
        REQUIRE(target.is_inline());
    }
    SECTION("target starts on the heap and has spare capacity")
    {
        target.reserve(7);
        REQUIRE_FALSE(target.is_inline());
    }
    target.push_back(30);
    target = std::as_const(source);

    // 源持有堆也按活元素的个数选目标存储，size == N 仍然可以放进内联槽。
    REQUIRE(target.size() == 2);
    REQUIRE(target.is_inline());
    CHECK(target.capacity() == 2);
    CHECK(target.data() != source_heap);
    REQUIRE(source.data() == source_heap);
    REQUIRE(source.size() == 2);
    CHECK(source.capacity() == source_capacity);
    CHECK_FALSE(source.is_inline());
    CHECK(source_heap[0] == 10);
    CHECK(source_heap[1] == 20);

    target.reserve(7);
    REQUIRE_FALSE(target.is_inline());
    REQUIRE(target.data() != nullptr);
    CHECK(target.data()[0] == 10);
    CHECK(target.data()[1] == 20);
}

TEST_CASE("SmallVector copy assignment replaces a heap target with its own heap copy",
          "[small_vector][copy_assignment][lifetime]")
{
    GrowthCounts source_counts;
    GrowthCounts target_counts;
    {
        SmallVector<GrowthProbe<true>, 2> source;
        source.reserve(9);
        (void)source.emplace_back(source_counts, 10);
        (void)source.emplace_back(source_counts, 20);
        (void)source.emplace_back(source_counts, 30);
        REQUIRE_FALSE(source.is_inline());
        auto* source_heap = source.data();
        const auto source_capacity = source.capacity();

        {
            SmallVector<GrowthProbe<true>, 2> target;
            target.reserve(7);
            (void)target.emplace_back(target_counts, 40);

            target = std::as_const(source);

            REQUIRE(target.size() == 3);
            CHECK(target.capacity() >= target.size());
            REQUIRE_FALSE(target.is_inline());
            auto* target_heap = target.data();
            REQUIRE(target_heap != nullptr);
            REQUIRE(target_heap != source_heap);
            CHECK(target_heap[0].value == 10);
            CHECK(target_heap[1].value == 20);
            CHECK(target_heap[2].value == 30);
            CHECK(source_counts.live == 6);
            CHECK(target_counts.live == 0);
            CHECK(target_counts.destroyed == 1);
            target_heap[0].value = 99;
            CHECK(source_heap[0].value == 10);
        }

        // 目标先析构。源的堆和元素应仍可使用，旧目标块由泄漏检测补充检查。
        REQUIRE(source.data() == source_heap);
        REQUIRE(source.size() == 3);
        CHECK(source.capacity() == source_capacity);
        CHECK(source_heap[0].value == 10);
        CHECK(source_counts.live == 3);
        CHECK(source_counts.destroyed == 3);
    }
    CHECK(source_counts.live == 0);
    CHECK(source_counts.destroyed == 6);
    CHECK(target_counts.destroyed == 1);
}

TEST_CASE("SmallVector copy assignment from an empty source clears the old target",
          "[small_vector][copy_assignment][lifetime]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 2> source;
    SECTION("empty inline source")
    {
        REQUIRE(source.is_inline());
    }
    SECTION("empty source retaining a heap allocation")
    {
        source.reserve(9);
        REQUIRE_FALSE(source.is_inline());
    }
    REQUIRE(source.empty());
    const auto* source_address = source.data();
    const auto source_capacity = source.capacity();
    const auto source_inline = source.is_inline();

    SmallVector<GrowthProbe<true>, 2> target;
    target.reserve(7);
    (void)target.emplace_back(counts, 10);

    // 空副本使用目标自己的内联缓冲区，源即使持有备用堆也继续由自己管理。
    target = std::as_const(source);

    check_default_state(target);
    CHECK(target.data() != source_address);
    CHECK(source.empty());
    CHECK(source.data() == source_address);
    CHECK(source.capacity() == source_capacity);
    CHECK(source.is_inline() == source_inline);
    CHECK(counts.live == 0);
    CHECK(counts.destroyed == 1);
    CHECK(counts.copy_attempts == 0);
    CHECK(counts.moves == 0);
}

TEST_CASE("SmallVector self copy assignment preserves its storage and elements",
          "[small_vector][copy_assignment][lifetime]")
{
    GrowthCounts counts;
    SmallVector<GrowthProbe<true>, 2> vec;
    SECTION("inline storage")
    {
        REQUIRE(vec.is_inline());
    }
    SECTION("heap storage")
    {
        vec.reserve(9);
        REQUIRE_FALSE(vec.is_inline());
    }
    auto& element = vec.emplace_back(counts, 42);
    const auto* address = vec.data();
    const auto capacity = vec.capacity();
    const auto inline_mode = vec.is_inline();
    counts.copies_before_throw = 0;

    // 通过 const 引用别名触发自拷贝。启用异常注入可以验证没有尝试复制。
    const auto& alias = vec;
    auto& result = (vec = alias);

    CHECK(&result == &vec);
    REQUIRE(vec.data() == address);
    REQUIRE(vec.size() == 1);
    CHECK(vec.capacity() == capacity);
    CHECK(vec.is_inline() == inline_mode);
    REQUIRE(counts.destroyed == 0);
    CHECK(counts.live == 1);
    CHECK(counts.copy_attempts == 0);
    CHECK(counts.moves == 0);
    CHECK(element.value == 42);
}

TEST_CASE("SmallVector copy assignment preserves the old target when preparing a copy throws",
          "[small_vector][copy_assignment][exception][lifetime]")
{
    GrowthCounts source_counts;
    GrowthCounts target_counts;
    SmallVector<GrowthProbe<true>, 2> source;
    SECTION("a small source needs an inline temporary")
    {
        REQUIRE(source.is_inline());
    }
    SECTION("a larger source needs a heap temporary")
    {
        source.reserve(9);
        (void)source.emplace_back(source_counts, 5);
        REQUIRE_FALSE(source.is_inline());
    }
    auto& first = source.emplace_back(source_counts, 10);
    auto& second = source.emplace_back(source_counts, 20);
    const auto* source_address = source.data();
    const auto source_size = source.size();
    const auto source_capacity = source.capacity();
    const auto source_inline = source.is_inline();

    SmallVector<GrowthProbe<true>, 2> target;
    target.reserve(7);
    auto& old_element = target.emplace_back(target_counts, 30);
    const auto* target_heap = target.data();
    const auto target_capacity = target.capacity();
    source_counts.copies_before_throw = 1;

    // 准备独立副本时第二次复制失败，只有临时副本中的一个元素需要销毁。
    REQUIRE_THROWS_AS(target = std::as_const(source), std::runtime_error);

    REQUIRE(target.data() == target_heap);
    REQUIRE(target.size() == 1);
    CHECK(target.capacity() == target_capacity);
    CHECK_FALSE(target.is_inline());
    REQUIRE(target_counts.destroyed == 0);
    CHECK(target_counts.live == 1);
    CHECK(old_element.value == 30);
    REQUIRE(source.data() == source_address);
    REQUIRE(source.size() == source_size);
    CHECK(source.capacity() == source_capacity);
    CHECK(source.is_inline() == source_inline);
    CHECK(first.value == 10);
    CHECK(second.value == 20);
    CHECK(source_counts.live == static_cast<int>(source_size));
    CHECK(source_counts.copy_attempts == 2);
    CHECK(source_counts.moves == 0);
    CHECK(source_counts.destroyed == 1);
}

TEST_CASE("SmallVector copy assignment can read a source owned by an old target element",
          "[small_vector][copy_assignment][lifetime]")
{
    static_assert(std::is_nothrow_copy_constructible_v<OwnedSourceElement>);
    using ProbeVector = SmallVector<OwnedSourceElement, 2>;

    ProbeVector target;
    auto owned_source = std::make_shared<ProbeVector>();
    const auto* source = owned_source.get();
    (void)owned_source->emplace_back(OwnedSourceElement{42, {}});

    // 源容器只由目标的旧元素持有。清理旧目标前必须完成对源的读取。
    (void)target.emplace_back(OwnedSourceElement{10, std::move(owned_source)});
    target = *source;

    REQUIRE(target.size() == 1);
    REQUIRE(target.is_inline());
    target.reserve(7);
    REQUIRE_FALSE(target.is_inline());
    REQUIRE(target.data() != nullptr);
    CHECK(target.data()->value == 42);
    CHECK(target.data()->owner == nullptr);
}

TEST_CASE("SmallVector accessors refer to the live inline objects",
          "[small_vector][element_access][lifetime]")
{
    InlineCounts counts;
    SmallVector<InlineElement, 3> vec;
    auto& first = vec.emplace_back(counts, 10);
    auto& middle = vec.emplace_back(counts, 20);
    auto& last = vec.emplace_back(counts, 30);
    REQUIRE(vec.is_inline());
    REQUIRE(vec.size() == 3);
    const auto& view = vec;

    // 用 emplace_back 返回的引用确认对象身份，避免把内联 data() 当作 T 数组。
    CHECK(&vec[0] == &first);
    CHECK(&vec[1] == &middle);
    CHECK(&vec[2] == &last);
    CHECK(&vec.front() == &first);
    CHECK(&vec.back() == &last);
    CHECK(&view.front() == &first);
    CHECK(&view[1] == &middle);
    CHECK(&view.back() == &last);

    vec.front().value = 11;
    vec[1].value = 21;
    vec.back().value = 31;
    CHECK(view[0].value == 11);
    CHECK(view[1].value == 21);
    CHECK(view[2].value == 31);
    CHECK(counts.attempts == 3);
    CHECK(counts.live == 3);
    CHECK(counts.destroyed == 0);
}

TEST_CASE("SmallVector accessors find aligned heap elements after inline overflow",
          "[small_vector][element_access][alignment]")
{
    SmallVector<OverAligned, 2> vec;
    (void)vec.emplace_back(OverAligned{10});
    auto& inline_second = vec.emplace_back(OverAligned{20});
    REQUIRE(vec.is_inline());
    CHECK(&vec[1] == &inline_second);
    CHECK(reinterpret_cast<std::uintptr_t>(&vec[1]) % alignof(OverAligned) == 0);

    // 溢出后只从容器重新取得引用，检查访问器已切换到堆模式。
    auto& tail = vec.emplace_back(OverAligned{30});
    REQUIRE_FALSE(vec.is_inline());
    REQUIRE(vec.size() == 3);
    auto* heap = vec.data();
    REQUIRE(heap != nullptr);
    const auto& view = vec;
    CHECK(&vec.front() == heap);
    CHECK(&vec.back() == &tail);
    CHECK(&view.front() == heap);
    CHECK(&view[1] == heap + 1);
    CHECK(&view.back() == heap + 2);
    CHECK(reinterpret_cast<std::uintptr_t>(&view[1]) % alignof(OverAligned) == 0);
    CHECK(view[0].value == 10);
    CHECK(view[1].value == 20);
    CHECK(view[2].value == 30);

    vec[1].value = 21;
    CHECK(view[1].value == 21);
}

TEST_CASE("SmallVector front and back follow the live range after pop and reuse",
          "[small_vector][element_access][lifetime]")
{
    SmallVector<NoDefault, 3> vec;
    SECTION("inline storage")
    {
        REQUIRE(vec.is_inline());
    }
    SECTION("reserved heap storage")
    {
        vec.reserve(9);
        REQUIRE_FALSE(vec.is_inline());
    }

    const auto& view = vec;
    auto& first = vec.emplace_back(10);
    REQUIRE(vec.size() == 1);
    CHECK(&vec.front() == &first);
    CHECK(&vec.back() == &first);
    CHECK(&view.front() == &view.back());

    auto& second = vec.emplace_back(20);
    REQUIRE(vec.size() == 2);
    CHECK(&view.front() == &first);
    CHECK(&view.back() == &second);

    // 尾端由 size 决定，pop 后只访问剩下的对象。
    vec.pop_back();
    REQUIRE(vec.size() == 1);
    CHECK(&vec.back() == &first);
    CHECK(view.back().value == 10);

    vec.clear();
    auto& replacement = vec.emplace_back(30);
    REQUIRE(vec.size() == 1);
    CHECK(&view.front() == &replacement);
    CHECK(&view.back() == &replacement);
    CHECK(view[0].value == 30);
}

TEST_CASE("SmallVector empty forward ranges have equal endpoints in either storage mode",
          "[small_vector][forward_iterator]")
{
    SmallVector<NoDefault, 2> vec;
    SECTION("inline storage")
    {
        REQUIRE(vec.is_inline());
    }
    SECTION("reserved heap storage")
    {
        vec.reserve(7);
        REQUIRE_FALSE(vec.is_inline());
    }
    REQUIRE(vec.empty());
    const auto& view = vec;

    // 只比较边界，空缓冲区没有可解引用的元素。
    CHECK(vec.begin() == vec.end());
    CHECK(view.begin() == view.end());
    CHECK(view.cbegin() == view.cend());
    CHECK(vec.cbegin() == view.begin());
    CHECK(vec.cend() == view.end());
    CHECK(std::ranges::distance(view.cbegin(), view.cend()) == 0);

    using EmptyIterator = SmallVector<NoDefault, 2>::iterator;
    using EmptyConstIterator = SmallVector<NoDefault, 2>::const_iterator;
    CHECK(EmptyIterator{} == EmptyIterator{});
    CHECK(EmptyConstIterator{} == EmptyConstIterator{});
}

TEST_CASE("SmallVector inline forward iterators visit live objects and advance independently",
          "[small_vector][forward_iterator][lifetime]")
{
    InlineCounts counts;
    SmallVector<InlineElement, 3> vec;
    auto& first = vec.emplace_back(counts, 10);
    auto& second = vec.emplace_back(counts, 20);
    auto& third = vec.emplace_back(counts, 30);
    REQUIRE(vec.is_inline());

    auto pos = vec.begin();
    auto saved = pos;
    REQUIRE(pos != vec.end());
    CHECK(std::addressof(*pos) == &first);
    CHECK(std::to_address(pos) == &first);
    CHECK(vec.begin() + 1 == &second);
    CHECK(vec.end() - vec.begin() == 3);

    // 后置递增返回旧位置，保存的迭代器仍能访问第一个对象。
    auto previous = pos++;
    CHECK(previous == saved);
    CHECK(pos != saved);
    REQUIRE(saved != vec.end());
    CHECK(std::addressof(*saved) == &first);
    REQUIRE(pos != vec.end());
    CHECK(std::addressof(*pos) == &second);
    pos->value = 21;
    CHECK(second.value == 21);

    auto& advanced = ++pos;
    CHECK(std::addressof(advanced) == std::addressof(pos));
    REQUIRE(pos != vec.end());
    CHECK(std::addressof(*pos) == &third);
    ++pos;
    CHECK(pos == vec.end());
    CHECK(counts.live == 3);
    CHECK(counts.attempts == 3);
}

TEST_CASE("SmallVector const forward iterators work with range-for and ranges algorithms",
          "[small_vector][forward_iterator]")
{
    SmallVector<NoDefault, 3> vec;
    (void)vec.emplace_back(10);
    auto& second = vec.emplace_back(20);
    (void)vec.emplace_back(30);
    const auto& view = vec;

    // 通过 const 范围得到只读引用，ranges::find 使用成员指针作为投影。
    auto found = std::ranges::find(view, 20, &NoDefault::value);
    static_assert(std::is_same_v<decltype(*found), const NoDefault&>);
    REQUIRE(found != view.end());
    CHECK(std::to_address(found) == &second);
    CHECK(found->value == 20);
    CHECK(std::ranges::find(view, 99, &NoDefault::value) == view.end());
    CHECK(std::ranges::distance(view.begin(), view.end()) == 3);

    int visited = 0;
    for (const auto& element : view)
    {
        REQUIRE(visited < 3);
        ++visited;
        CHECK(element.value == 10 * visited);
    }
    CHECK(visited == 3);
}

TEST_CASE("SmallVector forward ranges visit heap elements after overflow and reserve",
          "[small_vector][forward_iterator]")
{
    SmallVector<OverAligned, 2> vec;
    (void)vec.emplace_back(OverAligned{10});
    (void)vec.emplace_back(OverAligned{20});
    (void)vec.emplace_back(OverAligned{30});
    REQUIRE_FALSE(vec.is_inline());
    REQUIRE(vec.size() == 3);

    std::size_t visited = 0;
    for (auto& element : vec)
    {
        REQUIRE(visited < vec.size());
        CHECK(&element == &vec[visited]);
        CHECK(element.value == 10 * static_cast<int>(visited + 1));
        ++element.value;
        ++visited;
    }
    CHECK(visited == vec.size());
    CHECK(vec[0].value == 11);

    // 扩容后重新从容器取得迭代器，原范围不再使用。
    vec.reserve(9);
    const auto& view = vec;
    CHECK(view.cbegin() == view.data());
    CHECK(view.cend() - view.cbegin() == 3);
    auto tail = std::ranges::find(view.cbegin(), view.cend(), 31, &OverAligned::value);
    REQUIRE(tail != view.cend());
    CHECK(std::addressof(*tail) == &view[2]);
    ++tail;
    CHECK(tail == view.cend());

    auto* heap = vec.begin();
    SmallVector moved(std::move(vec));
    CHECK(moved.begin() == heap);
    REQUIRE(vec.is_inline());
    CHECK(vec.begin() == vec.end());

    // 堆移走后，源重新使用本对象的内联数组。
    (void)vec.emplace_back(OverAligned{40});
    auto& second = vec.emplace_back(OverAligned{50});
    CHECK(vec.begin() + 1 == &second);
    CHECK(vec.end() - vec.begin() == 2);
}

TEST_CASE("SmallVector keeps live prefix pointers until storage is replaced",
          "[small_vector][integrated][iterator]")
{
    SmallVector<int, 2> vec;
    vec.push_back(10);
    auto* first = vec.begin();

    // 不扩容的 reserve、追加和尾删都保留第一个活元素。
    vec.reserve(vec.capacity());
    vec.push_back(20);
    REQUIRE(vec.begin() == first);
    vec.pop_back();
    REQUIRE(vec.size() == 1);
    REQUIRE(vec.begin() == first);
    CHECK(*first == 10);

    vec.push_back(20);
    const auto inline_address = reinterpret_cast<std::uintptr_t>(vec.begin());
    vec.push_back(30);
    REQUIRE_FALSE(vec.is_inline());
    CHECK(reinterpret_cast<std::uintptr_t>(vec.begin()) != inline_address);

    // 两次扩容前只保存数值地址，扩容后从新范围重新获取迭代器。
    const auto heap_address = reinterpret_cast<std::uintptr_t>(vec.begin());
    vec.reserve(vec.capacity() + 1);
    CHECK(reinterpret_cast<std::uintptr_t>(vec.begin()) != heap_address);
    const int expected[]{10, 20, 30};
    CHECK(std::ranges::equal(vec, expected));

    const auto retained_address = reinterpret_cast<std::uintptr_t>(vec.begin());
    const auto retained_capacity = vec.capacity();
    vec.clear();
    REQUIRE(vec.empty());
    CHECK(vec.begin() == vec.end());
    CHECK_FALSE(vec.is_inline());
    CHECK(vec.capacity() == retained_capacity);
    CHECK(reinterpret_cast<std::uintptr_t>(vec.begin()) == retained_address);

    vec.push_back(40);
    REQUIRE(vec.size() == 1);
    CHECK(*vec.begin() == 40);
}

TEST_CASE("SmallVector preserves independent ranges when a heap source is copied and then moved",
          "[small_vector][integrated][lifetime]")
{
    SmallVector<NoDefault, 2> source;
    source.reserve(9);
    (void)source.emplace_back(10);
    (void)source.emplace_back(20);
    REQUIRE_FALSE(source.is_inline());
    auto* source_heap = source.begin();

    // 拷贝按元素个数选内联，随后移动赋值仍接管源已经拥有的堆。
    auto copy = std::as_const(source);
    REQUIRE(copy.is_inline());
    REQUIRE(copy.size() == 2);
    CHECK(copy.begin() != source_heap);

    SmallVector<NoDefault, 2> target;
    (void)target.emplace_back(30);
    target = std::move(source);
    REQUIRE_FALSE(target.is_inline());
    REQUIRE(target.begin() == source_heap);
    REQUIRE(target.size() == 2);
    check_default_state(source);

    copy.front().value = 11;
    (void)source.emplace_back(40);
    const int copied_values[]{11, 20};
    const int moved_values[]{10, 20};
    const int reused_values[]{40};
    CHECK(std::ranges::equal(copy, copied_values, {}, &NoDefault::value));
    CHECK(std::ranges::equal(target, moved_values, {}, &NoDefault::value));
    CHECK(std::ranges::equal(source, reused_values, {}, &NoDefault::value));
}

TEST_CASE("SmallVector cleans up when committing an inline copy assignment throws",
          "[small_vector][integrated][exception][lifetime]")
{
    GrowthCounts source_counts;
    GrowthCounts target_counts;
    {
        SmallVector<GrowthProbe<false>, 2> source;
        (void)source.emplace_back(source_counts, 10);
        (void)source.emplace_back(source_counts, 20);
        SmallVector<GrowthProbe<false>, 2> target;
        target.reserve(9);
        (void)target.emplace_back(target_counts, 30);
        REQUIRE_FALSE(target.is_inline());

        // 临时副本的两次复制成功，提交时第一次成功、第二次抛出。
        source_counts.copies_before_throw = 3;
        REQUIRE_THROWS_AS(target = std::as_const(source), std::runtime_error);

        check_default_state(target);
        CHECK(target_counts.live == 0);
        CHECK(target_counts.destroyed == 1);
        REQUIRE(source.size() == 2);
        REQUIRE(source.is_inline());
        CHECK(source[0].value == 10);
        CHECK(source[1].value == 20);
        CHECK(source_counts.live == 2);
        CHECK(source_counts.copy_attempts == 4);
        CHECK(source_counts.moves == 0);
        CHECK(source_counts.destroyed == 3); // 临时副本的两个元素和目标已构造的前缀。

        (void)target.emplace_back(target_counts, 40);
        REQUIRE(target.size() == 1);
        CHECK(target.begin()->value == 40);
    }
    CHECK(source_counts.live == 0);
    CHECK(source_counts.destroyed == 5);
    CHECK(target_counts.live == 0);
    CHECK(target_counts.destroyed == 2);
}

TEST_CASE("SmallVector move assignment can take a source owned by an old target element",
          "[small_vector][integrated][move_assignment][lifetime]")
{
    using ProbeVector = SmallVector<OwnedSourceElement, 2>;
    ProbeVector target;
    auto owned_source = std::make_shared<ProbeVector>();
    SECTION("inline source")
    {
        REQUIRE(owned_source->is_inline());
    }
    SECTION("heap source")
    {
        owned_source->reserve(9);
        REQUIRE_FALSE(owned_source->is_inline());
    }
    SECTION("inline source replacing a heap target")
    {
        target.reserve(9);
        REQUIRE(owned_source->is_inline());
        REQUIRE_FALSE(target.is_inline());
    }
    (void)owned_source->emplace_back(OwnedSourceElement{42, {}});
    const bool source_inline = owned_source->is_inline();
    auto* source = owned_source.get();

    // 销毁目标的旧元素会释放源容器，移动必须先取得所需的元素或堆块。
    (void)target.emplace_back(OwnedSourceElement{10, std::move(owned_source)});
    auto& result = (target = std::move(*source));

    CHECK(&result == &target);
    CHECK(target.is_inline() == source_inline);
    REQUIRE(target.size() == 1);
    CHECK(target.front().value == 42);
    CHECK(target.front().owner == nullptr);
}
