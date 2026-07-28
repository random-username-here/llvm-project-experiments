//### specific:begin
//===-- DataFlowViz.h ---------------*- C++ -*-===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//
///
/// \file
/// This contains data structures passed from data flow visualizer pass to rintime.
///
//===----------------------------------------------------------------------===//
#ifndef COMPILER_RT_LIB_VIZ_DATAFLOWVIZ_H
#define COMPILER_RT_LIB_VIZ_DATAFLOWVIZ_H

#include "./RtData.h"
#include "../sanitizer_common/sanitizer_list.h"

namespace {
//### specific:end

struct Instruction;
struct BasicBlock;
struct FunctionArgument;
struct Function;
struct Module;

//### specific:begin
// Runtime data types

using Timestamp = uint64_t;

struct ValueRecord {
    Timestamp Time;
    char *Value;
    ValueRecord *next = nullptr;
};
using ValueRecords = __sanitizer::IntrusiveList<ValueRecord>;

struct TimeRecord {
    Timestamp Time;
    TimeRecord *next = nullptr;
};

struct FunctionRun {
    Instruction *Caller;
    Timestamp Begin;
    Timestamp End;
    FunctionRun *next = nullptr;
};

//### specific:end

struct Instruction {
    uintptr_t Id;
    size_t Idx;
    RelPtr<BasicBlock> Parent;
    RelString Repr;
    RelString InstName;
    RelString Vreg;
    RelPtrSeq<Instruction> Uses;
    RelPtrSeq<Instruction> InstArgs; // args referencing other instructions

    Runtime<ValueRecords> Vals; //### specific:line
};

struct BasicBlock {
    uintptr_t Id;
    size_t Idx;
    RelString Name;
    RelPtr<Function> Parent;
    RelPtrSeq<Instruction> Insts;
    RelPtrSeq<Instruction> Uses;

    Runtime<__sanitizer::IntrusiveList<TimeRecord>> EnterTimes; //### specific:line
};

struct FunctionArgument {
    uintptr_t Id;
    size_t Idx;
    RelPtr<Function> Parent;
    RelString Name;
    RelPtrSeq<Instruction> Uses;

    Runtime<ValueRecords> Vals; //### specific:line
};

struct Function {
    uintptr_t Id;
    RelString Name;
    RelPtr<Module> Parent;
    RelPtrSeq<FunctionArgument> Args;
    RelPtrSeq<BasicBlock> Blocks;
    RelPtr<BasicBlock> Entry;

    Runtime<__sanitizer::IntrusiveList<FunctionRun>> Runs; //### specific:line
};

struct Module {
    char Magic[8]; // = "viz-rtdt"
    RelString FormatVersion;
    RelString FileName;
    RelPtrSeq<Function> Funcs;
};

static const char *HeaderVersion = "data-flow-viz @ v0.0.1";

//### specific:begin
} // namespace
//### specific:end


#endif
