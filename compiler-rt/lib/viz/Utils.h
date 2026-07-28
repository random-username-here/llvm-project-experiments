//===-- Utils.h - some things to expand runtime library ---------*- C++ -*-===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//
///
/// \file
/// Here we have a couple of utility functions and a little json printer.
///
//===----------------------------------------------------------------------===//
#ifndef COMPILER_RT_LIB_VIZ_UTILS_H
#define COMPILER_RT_LIB_VIZ_UTILS_H

#include "../sanitizer_common/sanitizer_file.h"
#include "../sanitizer_common/sanitizer_array_ref.h"
#include <cstddef>
#include <cstdint>
#include <inttypes.h>

namespace {

using View = __sanitizer::ArrayRef<char>;

/// Allocate object using stack allocator from sanitizer runtime
template<typename T>
T *Create(const T &Value) {
    void *Place = __sanitizer::GetGlobalLowLevelAllocator().Allocate(sizeof(T));
    T *Ptr = new (Place) T(Value);
    return Ptr;
}

///
/// A little dumb json serializer into file, with no trees unlike llvm/support/JSON.h
/// TODO: add buffering
///
class JsonPrinter {
    __sanitizer::fd_t Fd;
    bool HadFirstElem = false, AfterName = false;
    size_t Indent = 0;
    size_t CompressAfter = -1;

    void write(View s) {
        __sanitizer::WriteToFile(Fd, s.data(), s.size());
    }
    void write(const char *s) {
        __sanitizer::WriteToFile(Fd, s, __sanitizer::internal_strlen(s));
    }
    void write(char ch) {
        __sanitizer::WriteToFile(Fd, &ch, 1);
    }

    void writeIndent() {
        if (Indent < CompressAfter)
            for (size_t i = 0; i < Indent; ++i)
                write("  ");
    }

    void writeQuoted(View str) {
        write('"');
        for (char ch : str) {
            switch (ch) {
                case '\n': write("\\n"); break;
                case '"': write("\\\""); break;
                default: write(ch); break;
            }
        }
        write('"');
    }

    void beforeValue() {
        if (HadFirstElem && !AfterName) {
            if (Indent < CompressAfter) { write(",\n"); writeIndent(); }
            else { write(", "); }
        }
        AfterName = false;
    }

    JsonPrinter &beginGroup(char ch, bool compress = false) {
        beforeValue();
        write(ch);
        if (compress) CompressAfter = Indent;
        if (Indent < CompressAfter) write('\n'); 
        ++Indent; writeIndent();
        HadFirstElem = false;
        return *this;
    }
    JsonPrinter &endGroup(char ch) {
        if (Indent < CompressAfter) write('\n'); 
        --Indent; writeIndent();
        if (Indent == CompressAfter) CompressAfter = -1;
        write(ch);
        HadFirstElem = true;
        return *this;
    }

public:

    JsonPrinter(__sanitizer::fd_t &fd) :Fd(fd) {}

    JsonPrinter &beginObject(bool compress = false) { return beginGroup('{', compress); }
    JsonPrinter &beginArray(bool compress = false) { return beginGroup('[', compress); }
    JsonPrinter &endObject() { return endGroup('}'); }
    JsonPrinter &endArray() { return endGroup(']'); }

    JsonPrinter &key(View key) {
        beforeValue();
        writeQuoted(key);
        write(": ");
        AfterName = true;
        return *this;
    }
    JsonPrinter &key(const char *str) {
        return key(View(str, str + __sanitizer::internal_strlen(str)));
    }

    JsonPrinter &string(View str) {
        beforeValue();
        writeQuoted(str);
        HadFirstElem = true;
        return *this;
    }
    JsonPrinter &string(const char *str) {
        return string(View(str, str + __sanitizer::internal_strlen(str)));
    }

    JsonPrinter &number(int64_t val) {
        beforeValue();
        char buf[64];
        __sanitizer::internal_snprintf(buf, 64, "%" PRId64, val);
        write(buf);
        HadFirstElem = true;
        return *this;
    }
    JsonPrinter &boolean(bool v) {
        beforeValue(); write(v ? "true" : "false"); HadFirstElem = true; return *this;
    }
    JsonPrinter &null() {
        beforeValue(); write("null"); HadFirstElem = true; return *this;
    }

    template<typename ...Args>
    JsonPrinter &pipe(void(*f)(JsonPrinter&, Args ...), Args ...args) {
        f(*this, args...);
        return *this;
    }
};

} // namespace
#endif


