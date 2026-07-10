//===-- llvm/RtData/RtData.h - pass to runtime data passing ----*- C++ -*-===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//
///
/// \file
/// This file contains a little zero-copy data format to pass complex 
/// structures from a pass to runtime.
///
//===----------------------------------------------------------------------===//
#ifndef LLVM_RTDATA_RTDATA_H
#define LLVM_RTDATA_RTDATA_H

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <string_view>

namespace llvm {
namespace rtdata {

///
/// \brief Size of buffer allocated for generating data inside of a pass.
///
/// After we start writting things, buffer cannot be re-allocated
/// (due to Ref-s requiring objects they are referencing to having
/// known offset relative to them).
///
/// So, we allocated 16Gb (allocation is lazy, address space is big, so no worries).
///
static const std::size_t DefaultDataBufferSize = 1ll * 1024 * 1024 * 1024 * 16; 

using Offset = int64_t;
static const Offset NullOffset = INT64_MAX;

///
/// \brief "pointers" using relative offsets
///
/// This object allways has offset from itself to target object, even when
/// not in the buffer. It retains it while being moved around.
/// Finally, it ends up in buffer with correct relative offset.
///
template<typename T>
class Ref {
    Offset Off;

public:
    Ref() :Off(NullOffset) {}
    Ref(T* To) :Off(To == nullptr ? NullOffset : ((intptr_t) To - (intptr_t) this)) {}
    explicit Ref(Offset Off) :Off(Off) {}

    // correct offsets when moving
    // this is one time when rule of 3 can be rightfully ignored (no dtor)
    Ref& operator=(const Ref &Ref) {
        if (Ref.Off != NullOffset)
            Off = Ref.Off + (intptr_t) &Ref - (intptr_t) this;
        else
            Off = NullOffset;
        return *this;
    }
    Ref(const Ref &Ref) { (*this) = Ref; }

    T *ptr() { return (T*) (((intptr_t) this) + Off); }
    const T *ptr() const { return (const T*) (((intptr_t) this) + Off); }

    T *operator->() { return ptr(); }
    const T *operator->() const { return ptr(); }
    T &operator*() { return *ptr(); }
    const T &operator*() const { return *ptr(); }

    Offset off() const { return Off; }
    
    operator bool() const { return Off != NullOffset; }
};

///
/// \brief Serialized string's
///
class String {
    size_t Size;
    char Data[];
    friend class Builder;
    String(size_t Size) :Size(Size) {}
public:

    operator std::string_view() const {
        return std::string_view(Data, Size);
    }
    operator const char*() const {
        return Data;
    }
};

using StringRef = Ref<String>;

///
/// \brief Single linked list
///
/// This IS NOT a STL-compatible container! This just has begin()/end()
/// for simple for (auto &i : chain).
///
template<typename T>
class Chain {
    Ref<Chain<T>> Prev;
    Ref<T> Val;
public:

    Chain(Ref<Chain<T>> Prev, Ref<T> Val) :Prev(Prev), Val(Val) {}

    Ref<Chain<T>> &prev() { return Prev; }
    const Ref<Chain<T>> &prev() const { return Prev; }
    Ref<T>       &value() { return Val; }
    const Ref<T> &value() const { return Val; }

    // TODO: make this iterator fully stl-compatible
    class Iterator {
        Chain *Current;
    public:
        Iterator(Chain *Chain) :Current(Chain) {}
        T &operator*() { return *Current->Val; }
        const T &operator*() const { return *Current->Val; }
        Iterator &operator++() { if (Current) Current = Current->Prev; return *this; }
        bool operator==(const Iterator &Other) const { return Current == Other.Current; }
        bool operator!=(const Iterator &Other) const { return Current != Other.Current; }
    };

    Iterator begin() { return Iterator(this); }
    Iterator end() { return Iterator(nullptr); }
};

template<typename T>
using ChainRef = Ref<Chain<T>>;

///
/// \brief Simple sequence of refs
///
template<typename T>
class Sequence {
    size_t Size;
    Ref<T> Vals[];
    friend class Builder;
public:
    Sequence(size_t Count) :Size(Count) {}
    size_t size() const { return Size; }
    Ref<T> *begin() { return Vals; }
    const Ref<T> *begin() const { return Vals; }
    Ref<T> *end() { return Vals + Size; }
    Ref<T> *end() const { return Vals + Size; }
    Ref<T> &operator[](size_t I) { return Vals[I]; }
    const Ref<T> &operator[](size_t I) const { return Vals[I]; }
    Ref<T> &at(size_t I) { return Vals[I]; }
    const Ref<T> &at(size_t I) const { return Vals[I]; }

};

template<typename T>
using SeqRef = Ref<Sequence<T>>;

///
/// \brief Object into which everything is serialized
///
class Builder {
    char *Buffer;
    size_t Pos, Size;
public:

    Builder(size_t Size = DefaultDataBufferSize)
        :Buffer(new (std::align_val_t(alignof(std::max_align_t))) char[Size]), Pos(0), Size(Size) {}
    Builder(const Builder &) = delete;
    Builder &operator=(const Builder &) = delete;
    ~Builder() { delete []Buffer; }

    template<typename T>
    T* alloc() {
        static_assert(__builtin_popcount(alignof(T)) == 1, "Alignment must be power of 2");
        Pos = (Pos + alignof(T) - 1) & ~(alignof(T) - 1);
        assert(Pos + sizeof(T) <= Size);
        T *Ptr = (T*) (Buffer + Pos);
        Pos += sizeof(T);
        return Ptr;
    }

    template<typename T>
    T* write(const T &Value) {
        auto Ptr = alloc<T>();
        *Ptr = Value;
        return Ptr;
    }

    String* string(std::string_view Str) {
        assert(Pos + sizeof(rtdata::String) + Str.size() + 1 <= Size);
        auto *SString = alloc<rtdata::String>();
        Pos += Str.size() + 1;
        SString->Size = Str.size();
        memcpy(SString->Data, Str.data(), Str.size());
        SString->Data[Str.size()] = '\0';
        return SString;
    }

    template<typename T>
    void chain(Ref<Chain<T>> &CurChain, Ref<T> Next) {
        CurChain = write(Chain(CurChain, Next));
    }

    template<typename T>
    Sequence<T>* sequence(size_t Count) {
        size_t ArrSize = Count * sizeof(Ref<T>);
        assert(Pos + sizeof(rtdata::Sequence<T>) + ArrSize <= Size);
        auto *SSeq = alloc<rtdata::Sequence<T>>();
        Pos += ArrSize;
        SSeq->Size = Count;
        for (size_t I = 0; I < Count; ++I)
            SSeq->Vals[I] = nullptr;
        return SSeq;
    }

    size_t offset(const void *Ptr) const { return (const char*) Ptr - Buffer; }

    const char *data() const { return Buffer; }
    size_t size() const { return Pos; }
};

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
            Value = new T;
        return Value;
    }
};

} // namespace rtdata
} // namespace llvm

#endif
