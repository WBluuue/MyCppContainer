# Component contracts and examples

[Project overview](../README.md)

## `Vector<T>`

`mycppcontainer::Vector<T>` provides:

- Default construction, destruction, constrained copy construction/assignment,
  and `noexcept` move construction/assignment.
- `size()`, `capacity()`, `empty()`, and `reserve()` for empty or nonempty vectors.
- `push_back(const T&)`, `push_back(T&&)`, and forwarding `emplace_back()`
  with automatic growth; `emplace_back()` returns the new element by reference.
- Const-correct `operator[]`, `front()`, `back()`, and `data()`.
- `clear()` and `pop_back()` that retain allocated capacity.
- Pointer `iterator`/`const_iterator` aliases and
  `begin/end/cbegin/cend`, including range-for and standard algorithm use.
- Support for non-default-constructible, move-only, and over-aligned elements,
  subject to each operation's construction requirements.

## `UniquePtr<T, Deleter>`

`mycppcontainer::UniquePtr<T, Deleter>` provides:

- Default and explicit pointer construction, destruction, deleted copies,
  and `noexcept` move construction/assignment with self-move protection.
- `get()`, `operator*`, `operator->`, and explicit `operator bool`.
- `release()`, `reset()`, and member `swap()` with self-swap protection.
- A default `std::default_delete<T>` policy, custom value deleters, and
  const/mutable `get_deleter()` access.
- Stateful, stateless, move-only, and non-default-constructible deleters,
  with construction constrained by the policy's capabilities.
- `[[no_unique_address]]` storage for the policy and a forwarding
  `mycppcontainer::make_unique<T>(args...)` factory for single objects.

## `SmallVector<T, N>`

`mycppcontainer::SmallVector<T, N>` provides contiguous storage with `N > 0`
inline slots, plus heap growth, `reserve`, append, element access, pointer
iterators, and copy/move operations. See the header for type constraints and
storage-mode and exception-safety details.

## FixedBlockPool

Include `<mycppcontainer/fixed_block_pool.hpp>` to use
`mycppcontainer::FixedBlockPool`. Construct it with a positive Block size,
a power-of-two alignment, and a positive Block count per Chunk. The optional
PMR upstream defaults to `std::pmr::new_delete_resource()`. Keep it alive
until the pool is destroyed. The pool computes a stride and effective
alignment that accommodate both the requested layout and its free-list node.

- `allocate()` returns one Block of raw storage. It reuses a returned Block
  before using the current Chunk's unused storage.
- `deallocate(ptr) noexcept` returns a live allocation to the pool. Pass the
  start of a Block still checked out from this pool, or `nullptr` for a no-op.
  Finish any required object destruction before returning the Block.
- `reserve_blocks(n)` prepares capacity for at least `n` total Blocks when
  needed, rounding up to whole Chunks. Existing allocations stay valid.
- `release() noexcept` returns every Chunk, invalidates previous allocations,
  and leaves the pool ready for lazy reuse. Destroy user objects before
  releasing or destroying the pool.

`CapacityPolicy::Fixed` is the default. It can acquire its first Chunk on
demand and accepts explicit reserves. Once held capacity is exhausted, it
throws `std::bad_alloc`. `CapacityPolicy::Growable` can acquire additional
Chunks on demand. `capacity_blocks()` and `chunk_count()` report held storage.
`block_size()`, `alignment()`, `stride()`, `blocks_per_chunk()` and
`chunk_bytes()` report the layout.

```cpp
#include <mycppcontainer/fixed_block_pool.hpp>
#include <memory>
#include <memory_resource>

int main()
{
    mycppcontainer::FixedBlockPool pool(
        sizeof(int), alignof(int), 16, *std::pmr::new_delete_resource(),
        mycppcontainer::CapacityPolicy::Growable
    );
    pool.reserve_blocks(32);
    void* block = pool.allocate();
    auto* value = std::construct_at(static_cast<int*>(block), 42);
    std::destroy_at(value);
    pool.deallocate(block);
}
```

## ObjectPool V0

Include `<mycppcontainer/object_pool.hpp>` to use
`mycppcontainer::ObjectPool<T>`. The pool takes a Block count per Chunk, a
borrowed PMR upstream that defaults to `std::pmr::new_delete_resource()`, and a
`mycppcontainer::CapacityPolicy` that defaults to `Fixed`. Keep the upstream
alive for the pool's lifetime. `T` must be a complete, non-array object type
without const or volatile qualification and with a nonthrowing destructor.
The pool is single-threaded, noncopyable and nonmovable.

- `create(args...)` forwards arguments to `T` and returns a live `T*`. If
  construction throws, the pool returns the Block to its free list and
  propagates the exception. Chunk capacity acquired during the call may remain.
- `destroy(ptr) noexcept` requires a live object from `create` on the same
  pool. It ends the object's lifetime and makes its Block available for reuse.
- `reserve_objects(n)` requests total object storage capacity, rounded up to
  whole Chunks. It constructs zero objects and makes no page-prefault guarantee.
- `release() noexcept` returns held Chunks and leaves the pool reusable.
  Pair every successful `create` with `destroy`, and finish all such calls
  before releasing or destroying the pool.

`Fixed` acquires a first Chunk on demand and accepts explicit reservations.
Once that capacity is exhausted, a request without a returned Block throws
`std::bad_alloc`. `Growable` can acquire another Chunk on demand.

```cpp
#include <mycppcontainer/object_pool.hpp>
#include <string>

int main()
{
    mycppcontainer::ObjectPool<std::string> pool(8);
    pool.reserve_objects(8);
    auto* message = pool.create("hello");
    pool.destroy(message);
    pool.release();
}
```

## ArenaAllocator

Include `<mycppcontainer/arena_allocator.hpp>` to use
`mycppcontainer::ArenaAllocator`. It acquires raw storage lazily from a
borrowed PMR upstream that defaults to `std::pmr::new_delete_resource()`.
Use it from one thread and keep upstream callbacks non-reentrant. The
upstream must outlive the arena and satisfy the PMR resource contract.
The initial ordinary Slab size defaults to 4096 bytes.

- `allocate(bytes, alignment)` returns raw storage. Use a positive byte count
  and a nonzero power-of-two alignment. The default is
  `alignof(std::max_align_t)`. Ordinary allocations advance a bump pointer in
  the active Slab. Each new ordinary Slab doubles the planned size for the next
  refill, saturating at the Slab size limit.
- Requests larger than the next planned ordinary Slab size get a dedicated
  Slab using the requested size and alignment. The request leaves the ordinary
  cursor and growth state intact. Allocations keep their addresses across Slab
  growth.
- `reset() noexcept` returns every Large Slab and all ordinary Slabs after the
  first. It rewinds the retained Slab and restores the next ordinary Slab size
  and large-allocation threshold to the saturated double of the initial size.
  With zero ordinary Slabs, `reset()` has the same effect as `release()`.
- `release() noexcept` returns all Slabs and restores the initial Slab size as
  the next ordinary Slab size and large-allocation threshold. Allocation remains
  lazy on reuse.

Both operations invalidate all previous allocations, including those in a
retained Slab. They keep the existing metadata capacity and acquire no new
storage. The caller manages object lifetimes and must finish any required
destruction and resource cleanup before `reset()`, `release()` or arena
destruction.

```cpp
#include <mycppcontainer/arena_allocator.hpp>

int main()
{
    mycppcontainer::ArenaAllocator arena(1024);
    (void)arena.allocate(64, 16);
    arena.reset();
    (void)arena.allocate(8192, 64);
    arena.release();
}
```

## Allocator limits

Use the three allocators from one thread with non-reentrant upstream
resources. They are noncopyable and nonmovable. Their upstream resources
determine supported alignments and when returned storage is reclaimed. Arena
allocations are reclaimed in bulk. Its alignment arithmetic assumes the
pointer representation of the validated Linux x86-64 target. Access to a
returned Block violates the contract even while its backing Chunk is live.
The allocators provide focused storage policies. Standard STL allocator and
`std::pmr::memory_resource` adapters are outside their scope.

## Design Highlights

Vector separates raw storage from element lifetime through `allocator_traits`.

- **Storage and lifetime:** `std::allocator<T>` and `std::allocator_traits`
  allocate raw storage separately from constructing elements. Only
  `[0, size())` contains live objects; `size() <= capacity()` is maintained.
- **Ownership:** the Rule of Five gives copies independent storage and transfers
  storage on moves. Moved-from vectors become empty with null storage and zero
  capacity. Self-copy and self-move assignment preserve the object.
- **Growth:** automatic append starts at capacity one, then doubles with an
  overflow guard and saturation at the allocator limit. `reserve(n)` never
  shrinks and leaves size unchanged.
- **Forwarding and aliasing:** emplacement forwards arguments directly into
  storage. During growth, the new tail is constructed before relocating old
  elements so arguments such as `v[0]` are consumed while still valid.
- **Exception safety:** relocation uses `std::move_if_noexcept`; failure cleans
  up completed objects and the new allocation before propagating the exception.
  Copy assignment prepares a complete copy before replacing the target.
  The limits of these guarantees are described below.

Copying allocates capacity equal to the source size; copying an empty vector
produces null storage and zero capacity. Copy assignment does not reuse spare
target capacity. These are deliberate policies of this implementation.

UniquePtr stores a pointer and its deletion policy as one ownership unit.
Moves and swaps transfer both. Move assignment releases the old destination
resource with its old policy before replacing the policy. `reset()` publishes
the replacement pointer before cleaning up the old resource. Empty ownership
does not invoke the deleter. `release()` transfers deletion responsibility to
the caller and retains the stored policy.

The factory forwards arguments directly into the new object, allowing T itself
to be immovable. Construction failures propagate, and the new expression
reclaims its allocation if initialization throws. Empty policy storage may
overlap other storage through `[[no_unique_address]]`; exact object size depends
on the implementation and ABI.

SmallVector keeps an aligned raw buffer inside the container and uses the heap
after overflow. Its Rule of Five distinguishes inline element transfer from
heap ownership transfer. Conditional `noexcept` and constraints reflect the
element operations available on each path. The assignment paths prepare
independent storage before destroying elements that could own the source
container. Both vector types expose contiguous pointer iterators. Failed
construction cleans up the completed destination prefix.

## Limitations

- Vector provides a subset of the STL interface: no `at()`, `insert()`, `erase()`,
  `resize()`, range/initializer-list constructors, or reverse iterators.
  `at()` is intentionally outside the current core scope.
- Allocation is fixed to `std::allocator<T>`; allocator customization and
  propagation policies are not implemented. Element destructors must not throw.
- `operator[](i)` requires `i < size()`. `front()`, `back()`, and
  `pop_back()` require a nonempty vector. These operations perform no checks.
- A non-null `data()` does not imply live elements. Spare capacity must not be
  accessed as constructed objects, and `end()` must not be dereferenced.
- Reallocation invalidates element pointers, references, and iterators.
  Capacity-preserving append keeps existing element addresses, but changes the
  end boundary. Removal invalidates references to destroyed elements; reacquire
  endpoints after size changes.
- Strong rollback for `reserve()` and growth relies on copying being available
  or moving being nonthrowing. If a move-only element's move throws, old values
  may change; cleanup and storage/lifetime validity are retained, assuming the
  element remains safely destructible. Constructor side effects on arguments,
  including an internal element passed as a move source, are not rolled back.

UniquePtr contracts and limits:

- Only single-object ownership with `T*` and ordinary value deleters is supported.
  Arrays, fancy pointers, reference deleters, converting moves, and complete
  constexpr/STL interface compatibility are outside the current scope.
- A pointer must have one deleting owner and be compatible with its policy.
  The default policy requires scalar-delete-compatible storage and a complete T
  at deletion. Destruction and all policy operations used by the owner must not
  throw. Default and pointer-only construction require a nothrow
  default-constructible policy.
- Dereference and member access require a non-null pointer. `get()` borrows
  access. `release()` leaves the caller responsible for arranging compatible
  cleanup. A replacement passed to `reset()` must be independently adoptable;
  nonempty `p.reset(p.get())` is outside the contract.
- A moved-from owner has a null pointer and its policy's moved-from state.
  Before adopting a new resource, ensure that policy remains compatible or
  assign another complete owner. Changes through `get_deleter()` must also
  preserve resource compatibility.
- The factory uses the default deleter. Array and custom-deleter factories are
  outside the current scope. Constructor effects on forwarded arguments are
  not rolled back after failure.
