#pragma once

#include<cstddef>
#include<limits>
#include<utility>
#include<memory>
#include<new>
#include<stdexcept>
#include<type_traits>

namespace mycppcontainer
{

template<typename T,std::size_t N>
    requires (N>0 && N<=std::numeric_limits<std::size_t>::max()/sizeof(T))
class SmallVector
{
private:
    using InlineArray=T[N];

    alignas(T) std::byte buffer[sizeof(T)*N];   
    T* data_{inline_data()};
    std::size_t size_{0};
    std::size_t capacity_{N};

    using Alloc=std::allocator<T>;
    using Trait=std::allocator_traits<Alloc>;

    [[no_unique_address]] Alloc alloc{};

    T* inline_data() noexcept
    {
        return *std::launder(reinterpret_cast<InlineArray*>(&buffer));
    }

    //return slot address if inline
    T* inline_slot(std::size_t i) noexcept
    {
        return reinterpret_cast<T*>(buffer+i*sizeof(T));
    }

    const T* inline_slot(std::size_t i) const noexcept
    {
        return reinterpret_cast<const T*>(buffer+i*sizeof(T));
    }   

    //return element pointer
    T* element_ptr(std::size_t i) noexcept
    {
        if(is_inline())
        {
            return std::launder(inline_slot(i));
        }
        return data_+i;
    }

    const T* element_ptr(std::size_t i) const noexcept
    {
        if(is_inline())
        {
            return std::launder(inline_slot(i));
        }
        return data_+i;
    }   

    //heap allocate
    template<typename... Args>
    T& grow(Args&&... args)
    {
        const std::size_t limit=Trait::max_size(alloc);
        if(capacity_>=limit)
        {
            throw std::length_error("SmallVector: emplace_back exceeds max_size");
        }

        const std::size_t newCapacity_=capacity_>limit/2?limit:capacity_*2;
        const std::size_t newSize_=size_+1;
        T* newData_=Trait::allocate(alloc,newCapacity_);

        try
        {
            Trait::construct(alloc,newData_+size_,std::forward<Args>(args)...);
        }
        catch(...)
        {
            Trait::deallocate(alloc,newData_,newCapacity_);
            throw;
        }

        for(std::size_t i=0;i<size_;i++)
        {
            try
            {
                Trait::construct(alloc,newData_+i,std::move_if_noexcept(*element_ptr(i)));
            }
            catch(...)
            {
                for(std::size_t j=0;j<i;j++)
                {
                    Trait::destroy(alloc,newData_+j);
                }
                Trait::destroy(alloc,newData_+size_);
                Trait::deallocate(alloc,newData_,newCapacity_);
                throw;
            }
        }

        clear();
        if(!is_inline())
        {
            Trait::deallocate(alloc,data_,capacity_);
        }

        data_=newData_;
        capacity_=newCapacity_;
        size_=newSize_;
        return *(newData_+size_-1);
    }

public:
    SmallVector() noexcept {}

    SmallVector(const SmallVector& other)
        requires std::is_copy_constructible_v<T>
    {
        //inline construct
        if(other.size_<=N)
        {
            for(std::size_t i=0;i<other.size_;i++)
            {
                try
                {
                    std::construct_at(inline_slot(i),*other.element_ptr(i));
                }
                catch(...)
                {
                    for(std::size_t j=0;j<i;j++)
                    {
                        std::destroy_at(element_ptr(j));
                    }
                    throw;
                }
            }
            size_=other.size_;
        }
        //heap construct
        else
        {
            data_=Trait::allocate(alloc,other.capacity_);
            for(std::size_t i=0;i<other.size_;i++)
            {
                try
                {
                    std::construct_at(data_+i,*other.element_ptr(i));
                }
                catch(...)
                {
                    for(std::size_t j=0;j<i;j++)
                    {
                        std::destroy_at(data_+j);
                    }
                    Trait::deallocate(alloc,data_,other.capacity_);
                    data_=inline_data();
                    throw;
                }
            }
            capacity_=other.capacity_;
            size_=other.size_;
        }
    }

    SmallVector& operator=(const SmallVector& other)
        requires std::is_copy_constructible_v<T>
    {
        if(this==(&other))
        {
            return *this;
        }
        
        auto newVector(other);
        *this=std::move(newVector);
        return *this;
    }

    SmallVector(SmallVector&& other) 
        noexcept (std::is_nothrow_move_constructible_v<T> || std::is_nothrow_copy_constructible_v<T>)
        requires (std::is_copy_constructible_v<T> || std::is_move_constructible_v<T>)
    {
        if(other.is_inline())
        {
            for(std::size_t i=0;i<other.size_;i++)
            {
                if constexpr(
                    std::is_nothrow_move_constructible_v<T> || std::is_nothrow_copy_constructible_v<T>)
                {
                    std::construct_at(inline_slot(i),std::move_if_noexcept(*other.element_ptr(i)));
                }   
                else
                {
                    try
                    {
                        std::construct_at(inline_slot(i),std::move_if_noexcept(*other.element_ptr(i)));
                    }
                    catch(...)
                    {
                        for(std::size_t j=0;j<i;j++)
                        {
                            std::destroy_at(element_ptr(j));
                        }
                        throw;
                    }
                } 
            }

            size_=other.size_;
            other.clear();
        }
        else
        {
            data_=other.data_;
            capacity_=other.capacity_;
            size_=other.size_;

            other.data_=other.inline_data();
            other.capacity_=N;
            other.size_=0;
        }
    }

    SmallVector& operator=(SmallVector&& other)
        noexcept (std::is_nothrow_move_constructible_v<T> || std::is_nothrow_copy_constructible_v<T>)
        requires (std::is_copy_constructible_v<T> || std::is_move_constructible_v<T>)
    {
        if(this==(&other))
        {
            return *this;
        }

        //delete old data
        clear();
        if(!is_inline())
        {
            Trait::deallocate(alloc,data_,capacity_);
            data_=inline_data();
            capacity_=N;
        }

        //process new data
        if(other.is_inline())
        {
            for(std::size_t i=0;i<other.size_;i++)
            {
                if constexpr(
                    std::is_nothrow_move_constructible_v<T> || std::is_nothrow_copy_constructible_v<T>)
                {
                    std::construct_at(inline_slot(i),std::move_if_noexcept(*other.element_ptr(i)));
                }
                else
                {
                    try
                    {
                        std::construct_at(inline_slot(i),std::move_if_noexcept(*other.element_ptr(i)));
                    }
                    catch(...)
                    {
                        for(std::size_t j=0;j<i;j++)
                        {
                            std::destroy_at(element_ptr(j));
                        }
                        throw;
                    }
                } 
            }

            size_=other.size_;
            other.clear();
        }
        else
        {
            data_=other.data_;
            capacity_=other.capacity_;
            size_=other.size_;

            other.data_=other.inline_data();
            other.capacity_=N;
            other.size_=0;
        }
        return *this;
    }

    ~SmallVector()
    {
        clear();
        if(!is_inline())
        {
            Trait::deallocate(alloc,data_,capacity_);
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

    T& operator[](std::size_t i) noexcept { return *element_ptr(i); }

    const T& operator[](std::size_t i) const noexcept { return *element_ptr(i); }

    T& front() noexcept { return *element_ptr(0); }

    const T& front() const noexcept { return *element_ptr(0); }

    T& back() noexcept { return *element_ptr(size_-1); }

    const T& back() const noexcept { return *element_ptr(size_-1); }

    using iterator=T*;
    using const_iterator=const T*;

    iterator begin() noexcept { return data_; }

    const_iterator begin() const noexcept { return data_; }

    iterator end() noexcept { return data_+size_; }

    const_iterator end() const noexcept { return data_+size_; }

    const_iterator cbegin() const noexcept { return data_; }

    const_iterator cend() const noexcept { return data_+size_; }

public:
    void reserve(std::size_t n)
    {
        //more than limit
        if(n>Trait::max_size(alloc))
        {
            throw std::length_error("Vector: reserve exceeds max_size");
        }

        //not enough -> allocate
        if(n>capacity_)
        {
            if constexpr(std::is_copy_constructible_v<T> || std::is_nothrow_move_constructible_v<T>)
            {
                T* newData_=Trait::allocate(alloc,n);
                std::size_t oldSize_=size_;

                for(std::size_t i=0;i<size_;i++)
                {
                    try
                    {
                        Trait::construct(alloc,newData_+i,std::move_if_noexcept(*(element_ptr(i))));   
                    }
                    catch(...)
                    {
                        for(std::size_t j=0;j<i;j++)
                        {
                            Trait::destroy(alloc,newData_+j);
                        }
                        Trait::deallocate(alloc,newData_,n);
                        throw;
                    }
                }
                
                clear();
                if(!is_inline())
                {
                    Trait::deallocate(alloc,data_,capacity_);
                }

                data_=newData_;
                size_=oldSize_;
                capacity_=n;
            }
            else if(empty())
            {
                T* newData_=Trait::allocate(alloc,n);

                if(!is_inline())
                {
                    Trait::deallocate(alloc,data_,capacity_);
                }

                data_=newData_;
                capacity_=n;
            }
            else
            {
                throw std::length_error("SmallVector: inline capacity exceeded for this element type");
            }
        }
    }

    template<typename... Args>
    T& emplace_back(Args&&... args)
    {
        if(size_==capacity_)
        {
            if constexpr(std::is_copy_constructible_v<T> || std::is_nothrow_move_constructible_v<T>)
            {
                return grow(std::forward<Args>(args)...);
            }
            else
            {
                throw std::length_error("SmallVector: inline capacity exceeded for this element type");
            }
        }

        T* slot=is_inline()?inline_slot(size_):data_+size_;
        auto* ptr=std::construct_at(slot,std::forward<Args>(args)...);
        size_++;
        return *ptr;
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
        std::destroy_at(element_ptr(--size_));
    }

    void clear() noexcept
    {
        for(std::size_t i=0;i<size_;i++)
        {
            std::destroy_at(element_ptr(i));
        }
        size_=0;
    }
};

}
