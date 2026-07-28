//### specific:begin
//===-- RtData.h - pass to runtime data passing -----------------*- C++ -*-===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//
///
/// \file
/// This file contains a little zero-copy data format to pass complex 
/// structures from a pass to runtime.
///
//===----------------------------------------------------------------------===//
#ifndef COMPILER_RT_LIB_VIZ_RTDATA_H
#define COMPILER_RT_LIB_VIZ_RTDATA_H

#include "../sanitizer_common/sanitizer_array_ref.h"
#include "./Utils.h"
#include <cstddef>
#include <cstdint>

// Here rtdata is in anonymous namespace
namespace {
//### specific:end

///
/// \brief "pointers" using relative offsets
/// 
template<typename T>
class RelPtr {
    int64_t Off;
    static const int64_t NullOffset = 1; // pointer shouldn't point into the middle of itself

public:
    
    //### specific:begin

    RelPtr() = default;

    // No movement allowed in runtime
    RelPtr(const RelPtr &O) = delete;
    RelPtr &operator=(const RelPtr &O) = delete;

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

    // Strings should not be constructed in runtime,
    // but for it to be POD class it must have trivial ctor
    String() = default;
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
    Sequence() = default;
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
///
/// \brief Runtime data inside static data
/// This is essentialy unique_ptr which creates object on first access.
/// Raw memory management here to not put any "smart" classes into
/// static data, which could be.
/// This does not free runtime data for now, runtime data is created
/// once and then lives untill program's death.
///
template<typename T>
class Runtime {
    T *Value = nullptr;
public:
    T* getAndMaybeInit() {
        if (Value == nullptr)
            Value = Create<T>({});
        return Value;
    }
};

} // namespace
//### specific:end

#endif
