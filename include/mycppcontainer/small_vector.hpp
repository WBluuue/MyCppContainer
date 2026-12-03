#pragma once

#include<cstddef>
#include<limits>
#include<utility>
#include<memory>
#include<new>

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

    ~SmallVector()
    {
        for(std::size_t i=0;i<size_;i++)
        {
            std::destroy_at(
                std::launder(reinterpret_cast<T*>(buffer+i*sizeof(T)))
            );
        }
    }

public:
    std::size_t size() const noexcept { return size_; }

    std::size_t capacity() const noexcept { return capacity_; }

    bool empty() const noexcept { return size_==0; }

    T* data() noexcept { return data_; }

    const T* data() const noexcept { return data_; }

    bool is_inline() const noexcept 
    { return static_cast<const void*>(data_)==static_cast<const void*>(buffer); }

public:
    template<typename... Args>
    T& emplace_back(Args&&... args)
    {
        if(size_==capacity_)
        {
            throw std::length_error("SmallVector capacity exceeded");
        }

        try
        {
            auto* ptr=std::construct_at(
                reinterpret_cast<T*>(buffer+size_*sizeof(T)),std::forward<Args>(args)...
            );
            size_++;
            return *ptr;
        }
        catch(...)
        {
            throw;
        }
    }

    void push_back(const T& value)
    {
        try
        {
            this->emplace_back(value);
        }
        catch(...)
        {
            throw;
        }
    }

    void push_back(T&& value)
    {
        try
        {
            this->emplace_back(std::move(value));
        }
        catch(...)
        {
            throw;
        }
    }

    void pop_back() noexcept
    {
        std::destroy_at(
            std::launder(reinterpret_cast<T*>(buffer+(size_-1)*sizeof(T)))
        );
        size_--;
    }

    void clear() noexcept
    {
        for(std::size_t i=0;i<size_;i++)
        {
            std::destroy_at(
                std::launder(reinterpret_cast<T*>(buffer+i*sizeof(T)))
            );
        }
        size_=0;
    }
};

}
