//### specific:begin
//===-- llvm/RtData/RtData.h - pass to runtime data passing ----*- C++ -*-===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//
///
/// \file
/// This file contains a little zero-copy data format to pass complex 
/// structures from a pass to runtime.
///
/// specific:... tags are for diff script in corresponding compiler-rt,
/// which make it ignore some things when testing for equivalence of this
/// and compiler-rt version.
///
//===----------------------------------------------------------------------===//
#ifndef LLVM_RTDATA_RTDATA_H
#define LLVM_RTDATA_RTDATA_H

#include "llvm/Support/Memory.h"
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>

namespace llvm {
namespace rtdata {
//###specific:end

///
/// \brief "pointers" using relative offsets
/// 
template<typename T>
class RelPtr {
    int64_t Off;
    static const int64_t NullOffset = 1; // pointer shouldn't point into the middle of itself

public:

    //### specific:begin
    // only runtime has all the offset-adjusting stuff
    RelPtr() :Off(NullOffset) {}

    RelPtr &operator=(T *To) {
        Off = To == nullptr ? NullOffset 
            : reinterpret_cast<intptr_t>(To) - reinterpret_cast<intptr_t>(this);
        return *this;
    }

    RelPtr(T *To) { operator=(To); }
    RelPtr &operator=(const RelPtr &P) { operator=(P.ptr()); return *this; }
    RelPtr(const RelPtr &P) { operator=(P); }
    //### specific:end

    T *ptr() const {
        return Off == NullOffset ? nullptr 
            : reinterpret_cast<T*>(const_cast<unsigned char*>(
                reinterpret_cast<const unsigned char*>(this)) + Off
        );
    }

    T *operator->() const { return ptr(); }
    T &operator*() const { return *ptr(); }

    int64_t off() const { return Off; }
    operator bool() const { return Off != NullOffset; }
};

///
/// \brief Serialized strings
///
class String {
    size_t Size;
    char Data[];
public:

    //### specific:begin
    static size_t trailingSize(std::string_view Str) { return Str.size() + 1; }

    String(std::string_view Str) :Size(Str.size()) {
        memcpy(Data, Str.data(), Str.size());
        Data[Str.size()] = '\0';
    }

    operator std::string_view() const {
        return std::string_view(Data, Size);
    }
    //### specific:end

    const char *data() const { return Data; }
    size_t size() const { return Size; }
};

using RelString = RelPtr<String>;

///
/// \brief Simple sequence of refs
///
template<typename T>
class Sequence {
    size_t Size;
    T Vals[];
public:

    //### specific:begin
    friend class Builder;
    static size_t trailingSize(size_t Count) { return Count * sizeof(T); }
    Sequence(size_t Count) :Size(Count) {}
    //### specific:end

    size_t size() const { return Size; }
    T *begin() { return Vals; }
    const T *begin() const { return Vals; }
    T *end() { return Vals + Size; }
    T *end() const { return Vals + Size; }
    T &operator[](size_t I) { return Vals[I]; }
    const T &operator[](size_t I) const { return Vals[I]; }
    T &at(size_t I) { return Vals[I]; }
    const T &at(size_t I) const { return Vals[I]; }

};

template<typename T>
using RelSeq = RelPtr<Sequence<T>>;

template<typename T>
using RelPtrSeq = RelPtr<Sequence<RelPtr<T>>>;


//### specific:begin
// Buffer builder part

template<typename T, typename = void>
struct HasTrailingElems : std::false_type {};

template<typename T>
struct HasTrailingElems<T, std::void_t<decltype(&T::trailingSize)>> : std::true_type {};

template<typename T, std::enable_if_t<HasTrailingElems<T>::value, bool> = true, typename ...Args>
size_t dynamicSize(const Args &...A) {
    return sizeof(T) + T::trailingSize(A...);
}

template<typename T, std::enable_if_t<!HasTrailingElems<T>::value, bool> = true, typename ...Args>
size_t dynamicSize(const Args &...A) {
    return sizeof(T);
}

///
/// \brief Object into which everything is serialized
///
class Builder {

    sys::OwningMemoryBlock Buffer;
    size_t Pos;
    static const size_t DefaultBufferSize = 1024 * 1024 * 1024; // 1gig

public:
    
    Builder(size_t BufferSize = DefaultBufferSize) {
        std::error_code Err;
        Buffer = sys::OwningMemoryBlock(sys::Memory::allocateMappedMemory(
            BufferSize, nullptr, sys::Memory::MF_READ | sys::Memory::MF_WRITE, Err
        ));
        Pos = 0;
    }

    template<typename T, typename ...ArgTypes>
    T *create(const ArgTypes &...Args) {
        // std::is_implicit_lifetime is added only in C++23, so no check for now
        if (Pos % alignof(T) != 0)
            Pos += alignof(T) - Pos % alignof(T);
        assert(Pos + dynamicSize<T>(Args...) < Buffer.allocatedSize());
        auto *Loc = static_cast<unsigned char*>(Buffer.base()) + Pos;
        T *Ptr = new (Loc) T(Args...);
        Pos += dynamicSize<T>(Args...);
        return Ptr;
    }

    template<typename T>
    T* write(const T &Value) {
        return create<T>(Value);
    }

    String* string(std::string_view Str) {
        return create<rtdata::String>(Str);
    }

    template<typename T>
    Sequence<T>* sequence(size_t Count) {
        return create<rtdata::Sequence<T>>(Count);
    }

    template<typename T>
    Sequence<RelPtr<T>>* ptrSequence(size_t Count) {
        return create<rtdata::Sequence<rtdata::RelPtr<T>>>(Count);
    }

    size_t offset(const void *Ptr) const {
        return reinterpret_cast<uintptr_t>(Ptr) - reinterpret_cast<uintptr_t>(Buffer.base());
    }

    const char *data() const { return static_cast<const char*>(Buffer.base()); }
    size_t size() const { return Pos; }
};


///
/// \brief Runtime data inside static data
///
/// This is essentialy unique_ptr which creates object on first access.
/// Raw memory management here to not put any "smart" classes into
/// static data, which could be.
///
/// Pass sees this as just a struct with some nondescript pointer inside.
///
class Runtime {
    [[maybe_unused]] void *Value = nullptr;
};

} // namespace rtdata
} // namespace llvm
//### specific:end

#endif
