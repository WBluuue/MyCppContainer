#pragma once

#include<cstddef>
#include<limits>

namespace mycppcontainer
{

template<typename T,std::size_t N>
    requires (N>0 && N<=std::numeric_limits<std::size_t>::max()/sizeof(T))
class SmallVector
{
private:
    alignas(T) std::byte buffer[sizeof(T)*N]{};   
    T* data_{reinterpret_cast<T*>(buffer)};
    std::size_t size_{0};
    std::size_t capacity_{N};

public:
    SmallVector() noexcept = default;

    SmallVector(const SmallVector& other) noexcept = delete;

    SmallVector(SmallVector&& other) noexcept = delete;

public:
    std::size_t size() const noexcept { return size_; }

    std::size_t capacity() const noexcept { return capacity_; }

    bool empty() const noexcept { return size_==0; }

    T* data() noexcept { return data_; }

    const T* data() const noexcept { return data_; }

    bool is_inline() const noexcept 
    { return static_cast<const void*>(data_)==static_cast<const void*>(buffer); }
};

}
