//===- DataFlowViz.h - Data flow visualizer ---------------------*- C++ -*-===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//

#ifndef LLVM_TRANSFORMS_INSTRUMENTATION_DATAFLOWVIZ_H
#define LLVM_TRANSFORMS_INSTRUMENTATION_DATAFLOWVIZ_H

#include "llvm/IR/PassManager.h"

namespace llvm {
class Function;

struct DataFlowViz : PassInfoMixin<DataFlowViz> {
    PreservedAnalyses run(Module &M, ModuleAnalysisManager &AM);
    static bool isRequired() { return true; }
};

} // end namespace llvm

#endif // LLVM_TRANSFORMS_INSTRUMENTATION_DATAFLOWVIZ_H
