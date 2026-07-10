//===-- llvm/RtData/Instrumentation/DataFlowViz.h ---------------*- C++ -*-===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//
///
/// \file
/// This contains data structures passed from data flow visualizer pass to rintime.
///
//===----------------------------------------------------------------------===//
#include "llvm/RtData/RtData.h"
#include <vector>
#include <string>

namespace llvm {
namespace rtdata {
namespace data_flow_viz {

// Runtime-created types

using Timestamp = uint64_t;

struct ValueRecord {
    Timestamp Time;
    std::string Value;
};
using ValueRecords = std::vector<ValueRecord>;

struct Instruction;
struct FunctionRun {
    Instruction *Caller;
    Timestamp Begin, End;
};

// Types which are in data recived from pass

struct Instruction;
struct BasicBlock;
struct FunctionArgument;
struct Function;
struct Module;

struct Instruction {
    uintptr_t Id;
    size_t Idx;
    Ref<BasicBlock> Parent;
    StringRef Repr;
    StringRef InstName;
    StringRef Vreg;
    SeqRef<Instruction> Uses;
    SeqRef<Instruction> InstArgs; // args referencing other instructions

    Runtime<ValueRecords> Vals;
};

struct BasicBlock {
    uintptr_t Id;
    size_t Idx;
    StringRef Name;
    Ref<Function> Parent;
    SeqRef<Instruction> Insts;
    SeqRef<Instruction> Uses;

    Runtime<std::vector<Timestamp>> EnterTimes;
};

struct FunctionArgument {
    uintptr_t Id;
    size_t Idx;
    Ref<Function> Parent;
    StringRef Name;
    SeqRef<Instruction> Uses;

    Runtime<ValueRecords> Vals;
};

struct Function {
    uintptr_t Id;
    StringRef Name;
    Ref<Module> Parent;
    SeqRef<FunctionArgument> Args;
    SeqRef<BasicBlock> Blocks;
    Ref<BasicBlock> Entry;

    Runtime<std::vector<FunctionRun>> Runs;
};

struct Module {
    char Magic[8]; // = "viz-rtdt"
    StringRef FormatVersion;
    StringRef FileName;
    SeqRef<Function> Funcs;
};

/// Version of this header, increment when changing anything here.
static const char *HeaderVersion = "data-flow-viz @ v0.0.1";

} // namespace data_flow_viz
} // namespace rtdata
} // namespace llvm
