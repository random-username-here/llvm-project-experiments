//===- DataFlowViz.cpp - Visualizing dataflow, ----------------------------===//
// Not part of LLVM project, this is an experimental file.
// SPDX-License-Identifier: WTFPL
//===----------------------------------------------------------------------===//
#include "llvm/Transforms/Instrumentation/DataFlowViz.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Demangle/Demangle.h"
#include "llvm/IR/Analysis.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Verifier.h"
#include "llvm/RtData/Instrumentation/DataFlowViz.h"
#include "llvm/RtData/RtData.h"
#include "llvm/Transforms/Utils/ModuleUtils.h"
#define DEBUG_TYPE "data-flow-viz"
using namespace llvm;

namespace {

namespace viz {
    using namespace rtdata::data_flow_viz;
} // namespace viz

struct Procedures {
    Module &Mod;
    LLVMContext &Ctx;
    rtdata::Builder Data;
    GlobalVariable *Buffer;

    Type *PtrTy;
    Type *VoidTy;
    Type *Int64Ty;

    FunctionCallee ModRegisterHook;
    FunctionCallee Int64ValueHook;
    FunctionCallee PtrValueHook;
    FunctionCallee BlockEntryHook;
    FunctionCallee FunctionEntryHook;
    FunctionCallee FunctionExitHook;
    FunctionCallee FunctionCallHook;

    Procedures(Module &M) :Mod(M), Ctx(M.getContext()), Data() {}

    Value *int64c(int64_t Val) { return ConstantInt::get(Int64Ty, Val); }

    template<typename T>
    Value *bufPtr(T *Val) {
        return ConstantExpr::getGetElementPtr(
            Type::getInt8Ty(Ctx),
            Buffer,
            {int64c(Data.offset(Val))}
        );
    }

    void generateBlocksAndOps(Function &Func, viz::Function *SFunc, DenseMap<Instruction*, viz::Instruction*> &InstMap) {
        auto *SBlockSeq = Data.sequence<viz::BasicBlock>(Func.size());
        for (auto [Idx, Block] : enumerate(Func)) {
            auto SBlock = SBlockSeq->at(Idx) = Data.write(viz::BasicBlock {
                .Id = (uintptr_t) &Block,
                .Idx = Idx,
                .Name = Data.string(Block.getNameOrAsOperand()),
                .Parent = SFunc,
                .Insts = Data.sequence<viz::Instruction>(Block.size()),
                .Uses = Data.sequence<viz::Instruction>(Block.getNumUses())
            });
            if (Block.isEntryBlock())
                SFunc->Entry = SBlock;
            for (auto [InstIdx, Inst] : enumerate(Block)) {
                std::string Str;
                raw_string_ostream OSS(Str);
                OSS << Inst;
                auto *SInst = Data.write(viz::Instruction {
                    .Id = (uintptr_t) &Inst,
                    .Idx = InstIdx,
                    .Parent = SBlock,
                    .Repr = Data.string(std::string_view(Str).substr(Str.find_first_not_of(" "))),
                    .InstName = Data.string(Inst.getOpcodeName()),
                    .Vreg = Data.string(Inst.getNameOrAsOperand()),
                    .Uses = Data.sequence<viz::Instruction>(Inst.getNumUses()),
                    .InstArgs = Data.sequence<viz::Instruction>(Inst.getNumOperands())
                });
                SBlock->Insts->at(InstIdx) = SInst;
                InstMap[&Inst] = SInst;
            }
            
        }
        SFunc->Blocks = SBlockSeq;
    }

    void generateDeps(Function &Func, viz::Function *SFunc, const DenseMap<Instruction*, viz::Instruction*> &InstMap) {
        for (auto [BlockIdx, Block] : enumerate(Func)) {
            for (auto [Idx, Dep] : enumerate(Block.uses())) {
                auto *User = dyn_cast_or_null<Instruction>(Dep.getUser());
                SFunc->Blocks->at(BlockIdx)->Uses->at(Idx) = User ? InstMap.at(User) : nullptr;
            }
            for (auto &Inst : Block) {
                auto *SInst = InstMap.at(&Inst);
                for (auto [Idx, Dep] : enumerate(Inst.uses())) {
                    auto *User = dyn_cast_or_null<Instruction>(Dep.getUser());
                    SInst->Uses->at(Idx) = User ? InstMap.lookup(User) : nullptr;
                }
                for (auto [Idx, Arg] : enumerate(Inst.operand_values())) {
                    auto *Ref = dyn_cast_or_null<Instruction>(Arg);
                    SInst->InstArgs->at(Idx) = Ref ? InstMap.lookup(Ref) : nullptr;
                }
            }
        }
    }

    void generateArgDeps(Function &Func, viz::Function *SFunc, const DenseMap<Instruction*, viz::Instruction*> &InstMap) {
        for (auto [Idx, Arg, SArg] : enumerate(Func.args(), *SFunc->Args)) {
            auto *SSeq = Data.sequence<viz::Instruction>(Arg.getNumUses());
            SArg->Uses = SSeq;
            for (auto [UseIdx, Dep] : enumerate(Arg.uses())) {
                auto *User = dyn_cast_or_null<Instruction>(Dep.getUser());
                SSeq->at(UseIdx) = User ? InstMap.lookup(User) : nullptr;
            }
        }
    }
    
    void generateTracking(IRBuilder<> *Ir, Value *Instr, rtdata::Runtime<viz::ValueRecords> *Vals) {
        if (Instr->getType()->isIntegerTy()) {
            auto *AsInt64 = Ir->CreateSExt(Instr, Int64Ty);
            Ir->CreateCall(Int64ValueHook, {bufPtr(Vals), AsInt64});
        } else if (Instr->getType()->isPointerTy()) {
            Ir->CreateCall(PtrValueHook, {bufPtr(Vals), Instr});
        }
    }

    void generateFunctionTracking(Function &Func, viz::Function *SFunc) {
        IRBuilder<> Ir(Ctx);
        std::vector<Instruction*> Insts; 
        Ir.SetInsertPoint(Func.getEntryBlock().getFirstInsertionPt());
        auto *FuncEntry = Ir.CreateCall(FunctionEntryHook, {bufPtr(SFunc)});

        for (auto [Block, SBlock] : zip(Func, *SFunc->Blocks)) {

            Insts.clear();
            Insts.reserve(Block.size());
            for (auto &Instr : Block)
                if (&Instr != FuncEntry)
                    Insts.push_back(&Instr);

            if (Block.isEntryBlock())
                Ir.SetInsertPoint(FuncEntry->getNextNode());
            else
                Ir.SetInsertPoint(Block.getFirstInsertionPt());
            Ir.CreateCall(BlockEntryHook, {bufPtr(SBlock.ptr())});

            for (auto [Instr, SInstr] : zip(Insts, *SBlock->Insts)) {
                if (isa<CallInst>(Instr)) {
                    Ir.SetInsertPoint(Instr);
                    Ir.CreateCall(FunctionCallHook, {bufPtr(SInstr.ptr())});
                }
                if (Instr->isTerminator() || Instr->getType()->isVoidTy())
                    continue;
                Ir.SetInsertPoint(Instr->getNextNode());
                generateTracking(&Ir, Instr, &SInstr->Vals);
            }

            if (auto *Ret = dyn_cast_or_null<ReturnInst>(Block.getTerminator())) {
                Ir.SetInsertPoint(Block.getTerminator());
                if (!Ret->operands().empty())
                    generateTracking(&Ir, Ret->getOperand(0), &SBlock->Insts->at(SBlock->Insts->size()-1)->Vals);
                Ir.CreateCall(FunctionExitHook, {bufPtr(SFunc), FuncEntry});
            }
        }
        Ir.SetInsertPoint(Func.getEntryBlock().begin());
        for (auto [Arg, SArg] : zip(Func.args(), *SFunc->Args))
            generateTracking(&Ir, &Arg, &SArg->Vals);
    }

    bool isStdFunc(Function &Func) {
        auto Name = demangle(Func.getName());
        auto Ref = StringRef(Name);
        return Ref.starts_with("std::") || Ref.starts_with("__clang");
    }

    viz::Function *handleFunction(Function &Func, viz::Module *SMod) {
        auto *SFunc = Data.write(viz::Function {
            .Id = (uintptr_t) &Func,
            .Name = Data.string(Func.getName()),
            .Parent = SMod,
            .Args = nullptr,
            .Blocks = nullptr,
            .Entry = nullptr,
        });

        auto *SArgSeq = Data.sequence<viz::FunctionArgument>(Func.arg_size());
        for (auto [Idx, Arg] : enumerate(Func.args())) {
            SArgSeq->at(Idx) = Data.write(viz::FunctionArgument {
                .Id = (uintptr_t) &Arg,
                .Idx = Idx,
                .Parent = SFunc,
                .Name = Data.string(Arg.getName()),
                .Uses = nullptr
            });
        }
        SFunc->Args = SArgSeq;

        if (!Func.isDeclaration() && !isStdFunc(Func)) {
            DenseMap<Instruction*, viz::Instruction*> InstMap;
            generateBlocksAndOps(Func, SFunc, InstMap);
            generateDeps(Func, SFunc, InstMap);
            generateArgDeps(Func, SFunc, InstMap);
            generateFunctionTracking(Func, SFunc);
        } else {
            generateArgDeps(Func, SFunc, DenseMap<Instruction*, viz::Instruction*>());
        }

        verifyFunction(Func);

        return SFunc;
    }

    void setupTypes() {
        VoidTy = Type::getVoidTy(Ctx);
        Int64Ty = Type::getInt64Ty(Ctx);
        PtrTy = PointerType::getUnqual(Ctx);
    }

    void setupHooks() {
        ModRegisterHook = Mod.getOrInsertFunction(
            "__viz_registerModule",
            FunctionType::get(VoidTy, {PtrTy}, false) // Module*
        );
        Int64ValueHook = Mod.getOrInsertFunction(
            "__viz_logValue_int64",
            FunctionType::get(VoidTy, {PtrTy, Int64Ty}, false) // Runtime<ValueRecords>*
        );
        PtrValueHook = Mod.getOrInsertFunction(
            "__viz_logValue_ptr",
            FunctionType::get(VoidTy, {PtrTy, PtrTy}, false) // Runtime<ValueRecords>*
        );

        FunctionEntryHook = Mod.getOrInsertFunction(
            "__viz_enterFunction",
            FunctionType::get(Int64Ty, {PtrTy}, false) // Function* -> an id for this run
        );
        FunctionExitHook = Mod.getOrInsertFunction(
            "__viz_exitFunction",
            FunctionType::get(VoidTy, {PtrTy, Int64Ty}, false) // Function*, id by enterFunction
        );
        BlockEntryHook = Mod.getOrInsertFunction(
            "__viz_enterBlock",
            FunctionType::get(VoidTy, {PtrTy}, false) // BasicBlock*
        );
        FunctionCallHook = Mod.getOrInsertFunction(
            "__viz_callFunction", // called before `call` instruction, to track caller
            FunctionType::get(VoidTy, {PtrTy}, false) // Instruction*
        );
    }

    void run() {
        //Mod.print(errs(), nullptr);
        //errs() << "\n-------------------------------\n\n";
        
        setupTypes();
        setupHooks();
    
        // empty buffer, to have references to it
        Buffer = new GlobalVariable(
            Mod, ArrayType::get(Type::getInt8Ty(Ctx), 0),
            false, GlobalValue::InternalLinkage, 
            nullptr
        );

        auto *SMod = Data.alloc<viz::Module>(); // must be created, to be first in buffer
        SMod->FormatVersion = Data.string(viz::HeaderVersion);
        SMod->FileName = Data.string(Mod.getSourceFileName());
        memcpy(SMod->Magic, "viz-rtdt", 8);

        auto *SFuncsSeq = Data.sequence<viz::Function>(Mod.size());
        for (auto [Idx, Func] : enumerate(Mod.functions()))
            SFuncsSeq->at(Idx) = handleFunction(Func, SMod);
        SMod->Funcs = SFuncsSeq; 

        auto *FilledBuffer = new GlobalVariable(
            Mod, ArrayType::get(Type::getInt8Ty(Ctx), Data.size()),
            false, GlobalValue::InternalLinkage, 
            ConstantDataArray::get(Ctx, ArrayRef(Data.data(), Data.size()))
        );
        Buffer->replaceAllUsesWith(FilledBuffer);
        Buffer->eraseFromParent();

        auto *InitFunc = Function::Create(
            FunctionType::get(VoidTy, {}, false),
            Function::InternalLinkage, "", Mod
        );
        auto *Block = BasicBlock::Create(Ctx, "entry", InitFunc);
        IRBuilder<> Ir(Ctx);
        Ir.SetInsertPoint(Block);
        Ir.CreateCall(ModRegisterHook, { FilledBuffer });
        Ir.CreateRetVoid();
        appendToGlobalCtors(Mod, InitFunc, 65535);

        //Mod.print(errs(), nullptr);
    }
};

} // namespace

PreservedAnalyses DataFlowViz::run(Module &Module, ModuleAnalysisManager &AN) {
    Procedures Proc(Module);
    Proc.run();
    return PreservedAnalyses::none();    
}
