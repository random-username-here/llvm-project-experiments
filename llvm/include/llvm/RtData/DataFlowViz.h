//### specific:begin
//===-- llvm/RtData/Instrumentation/DataFlowViz.h ---------------*- C++ -*-===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//
///
/// \file
/// This contains data structures passed from data flow visualizer pass to rintime.
///
//===----------------------------------------------------------------------===//
#ifndef LLVM_RTDATA_DATAFLOWVIZ_H
#define LLVM_RTDATA_DATAFLOWVIZ_H

#include "llvm/RtData/RtData.h"

namespace llvm {
namespace rtdata {
namespace data_flow_viz {
//### specific:end

struct Instruction;
struct BasicBlock;
struct FunctionArgument;
struct Function;
struct Module;

struct Instruction {
    uintptr_t Id;
    size_t Idx;
    RelPtr<BasicBlock> Parent;
    RelString Repr;
    RelString InstName;
    RelString Vreg;
    RelPtrSeq<Instruction> Uses;
    RelPtrSeq<Instruction> InstArgs; // args referencing other instructions

    Runtime Vals; //### specific:line 
};

struct BasicBlock {
    uintptr_t Id;
    size_t Idx;
    RelString Name;
    RelPtr<Function> Parent;
    RelPtrSeq<Instruction> Insts;
    RelPtrSeq<Instruction> Uses;

    Runtime EnterTimes; //### specific:line 
};

struct FunctionArgument {
    uintptr_t Id;
    size_t Idx;
    RelPtr<Function> Parent;
    RelString Name;
    RelPtrSeq<Instruction> Uses;

    Runtime Vals; //### specific:line 
};

struct Function {
    uintptr_t Id;
    RelString Name;
    RelPtr<Module> Parent;
    RelPtrSeq<FunctionArgument> Args;
    RelPtrSeq<BasicBlock> Blocks;
    RelPtr<BasicBlock> Entry;

    Runtime Runs; //### specific:line 
};

struct Module {
    char Magic[8]; // = "viz-rtdt"
    RelString FormatVersion;
    RelString FileName;
    RelPtrSeq<Function> Funcs;
};

static const char *HeaderVersion = "data-flow-viz @ v0.0.1";

//### specific:begin
} // namespace data_flow_viz
} // namespace rtdata
} // namespace llvm
//### specific:end

#endif
