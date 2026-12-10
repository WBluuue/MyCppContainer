#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <new>
#include <stdexcept>
#include <vector>

#include <sys/mman.h>
#include <unistd.h>

namespace allocator_lab
{

inline std::size_t page_size()
{
    const auto page = ::sysconf(_SC_PAGESIZE);
    if (page <= 0)
        throw std::runtime_error("sysconf could not determine page size");
    return static_cast<std::size_t>(page);
}

struct AllocationEvent
{
    std::uintptr_t address;
    std::size_t bytes;
    std::size_t alignment;
};

class CountingMemoryResource final : public std::pmr::memory_resource
{
    std::pmr::memory_resource& upstream_;
    bool trace_;

public:
    std::size_t allocation_count = 0;
    std::size_t deallocation_count = 0;
    std::size_t total_allocated_bytes = 0;
    std::size_t current_allocated_bytes = 0;
    std::size_t peak_allocated_bytes = 0;
    std::vector<AllocationEvent> events;

    explicit CountingMemoryResource(std::pmr::memory_resource& upstream = *std::pmr::new_delete_resource(),
                                    bool trace = false)
        : upstream_(upstream), trace_(trace) {}

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override
    {
        void* ptr = upstream_.allocate(bytes, alignment);
        if (trace_)
        {
            try
            {
                events.push_back({reinterpret_cast<std::uintptr_t>(ptr), bytes, alignment});
            }
            catch (...)
            {
                upstream_.deallocate(ptr, bytes, alignment);
                throw;
            }
        }
        ++allocation_count;
        total_allocated_bytes += bytes;
        current_allocated_bytes += bytes;
        peak_allocated_bytes = std::max(peak_allocated_bytes, current_allocated_bytes);
        return ptr;
    }

    void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override
    {
        ++deallocation_count;
        current_allocated_bytes -= bytes;
        upstream_.deallocate(ptr, bytes, alignment);
    }

    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override
    {
        return this == &other;
    }
};

inline std::size_t write_pages(void* raw, std::size_t bytes, std::size_t page)
{
    if (bytes == 0)
        return 0;
    auto* storage = ::new (raw) std::byte[bytes];
    if (storage == nullptr)
        throw std::bad_alloc{};
    volatile std::byte* data = storage;
    data[0] = std::byte{0};
    std::size_t pages = 1;
    std::size_t offset = page - reinterpret_cast<std::uintptr_t>(raw) % page;
    while (offset < bytes)
    {
        data[offset] = std::byte{0};
        ++pages;
        if (bytes - offset <= page)
            break;
        offset += page;
    }
    return pages;
}

template<bool PreTouch, bool Measure = false>
class PretouchMemoryResource final : public std::pmr::memory_resource
{
    std::pmr::memory_resource& upstream_;
    std::size_t page_;

public:
    std::size_t touched_pages = 0;
    std::int64_t touch_ns = 0;

    explicit PretouchMemoryResource(std::pmr::memory_resource& upstream =
                                   *std::pmr::new_delete_resource())
        : upstream_(upstream), page_(page_size()) {}

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override
    {
        void* ptr = upstream_.allocate(bytes, alignment);
        if constexpr (PreTouch)
        {
            try
            {
                if constexpr (Measure)
                {
                    const auto start = std::chrono::steady_clock::now();
                    touched_pages += write_pages(ptr, bytes, page_);
                    touch_ns += std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now() - start).count();
                }
                else
                    write_pages(ptr, bytes, page_);
            }
            catch (...)
            {
                upstream_.deallocate(ptr, bytes, alignment);
                throw;
            }
        }
        return ptr;
    }

    void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override
    {
        upstream_.deallocate(ptr, bytes, alignment);
    }

    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override
    {
        return this == &other;
    }
};

class MmapResource final : public std::pmr::memory_resource
{
    const std::size_t page_ = page_size();

    void* do_allocate(std::size_t bytes, std::size_t alignment) override
    {
        if (bytes == 0 || alignment > page_)
            throw std::bad_alloc{};
        void* ptr = ::mmap(nullptr, bytes, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (ptr == MAP_FAILED)
            throw std::bad_alloc{};
        return ptr;
    }

    void do_deallocate(void* ptr, std::size_t bytes, std::size_t) override
    {
        ::munmap(ptr, bytes);
    }

    bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override
    {
        return this == &other;
    }
};

}
