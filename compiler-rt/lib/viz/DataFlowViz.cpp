#include "../sanitizer_common/sanitizer_common.h"
#include "../sanitizer_common/sanitizer_symbolizer.h"
#include "./DataFlowViz.h"
#include "./Utils.h"
#include <inttypes.h>
#include <new>

// kInvalidFd is a macro, which expands to ((fd_t) ...),
// which doesn't work outside of namespace.
namespace __sanitizer {
static const fd_t InvalidFd = kInvalidFd;
} // namespace __sanitizer

namespace {

struct ModuleRecord {
    Module *Module;
    ModuleRecord *next = nullptr;
};

static void LogResults();

struct RuntimeState {
    __sanitizer::IntrusiveList<ModuleRecord> Mods;
    Timestamp Time;
    Instruction *Caller = nullptr;

    Timestamp getTimestamp() {
        return ++Time;
    }

    RuntimeState() = default;
    RuntimeState(const RuntimeState &rs) = delete;
    RuntimeState &operator=(const RuntimeState &rs) = delete;
    ~RuntimeState() {
        LogResults();
    }
};

static RuntimeState RT;

//----------------------------------------------------------------------------//
// Data collection hooks
//----------------------------------------------------------------------------//

extern "C" void __viz_registerModule(Module *Mod) {
    RT.Mods.push_back(Create<ModuleRecord>({ Mod }));
}

extern "C" void __viz_logValue_int64(Runtime<ValueRecords> *Recs, int64_t Val) {
    char buf[64];
    __sanitizer::internal_snprintf(buf, sizeof(buf), "%" PRId64, Val);
    Recs->getAndMaybeInit()->push_back(Create<ValueRecord>({
        RT.getTimestamp(),  __sanitizer::internal_strdup(buf)
    }));
}

extern "C" void __viz_logValue_ptr(Runtime<ValueRecords> *Recs, const void *Val) {
    char buf[64];
    __sanitizer::internal_snprintf(buf, sizeof(buf), "%p", Val);
    Recs->getAndMaybeInit()->push_back(Create<ValueRecord>({
        RT.getTimestamp(),  __sanitizer::internal_strdup(buf)
    }));
}

extern "C" void __viz_callFunction(Instruction *Instr) {
    RT.Caller = Instr;
}

extern "C" FunctionRun *__viz_enterFunction(Function *Func) {
    auto *Run = Create<FunctionRun>({
        RT.Caller, RT.getTimestamp(), 0
    });
    Func->Runs.getAndMaybeInit()->push_back(Run);
    return Run;
}

extern "C" void __viz_exitFunction(Function *Func, FunctionRun *Run) {
    Run->End = RT.getTimestamp();
    RT.Caller = nullptr;
}

extern "C" void __viz_enterBlock(BasicBlock *Block) {
    Block->EnterTimes.getAndMaybeInit()->push_back(Create<TimeRecord>({
        RT.getTimestamp()
    }));
}

//----------------------------------------------------------------------------//
// Logging
//----------------------------------------------------------------------------//


template<typename T>
static void LogUses(JsonPrinter &Json, T *Obj) {
    Json.beginArray(true);
    for (const auto &User : *Obj->Uses)
        if (User) Json.number(User->Id);
    Json.endArray();
}

template<typename T>
static void LogVals(JsonPrinter &Json, T *Obj) {
    Json.beginArray(true);
    for (const auto &Val : *Obj->Vals.getAndMaybeInit())
        Json.beginObject()
            .key("value").string(Val.Value)
            .key("time").number(Val.Time)
            .endObject();
    Json.endArray();
}

static void LogFuncRuns(JsonPrinter &Json, Function *Func) {
    Json.beginArray();
    for (const auto &Run : *Func->Runs.getAndMaybeInit()) {
        Json.beginObject(true)
            .key("begin").number(Run.Begin)
            .key("end").number(Run.End);
        if (Run.Caller) {
            Json.key("caller").number(Run.Caller->Id)
                .key("callerFunction").string(*Run.Caller->Parent->Parent->Name);
        } else {
            Json.key("caller").null().key("callerFunction").null();
        }
        Json.endObject();
    }
    Json.endArray();
}

static void LogFuncArgs(JsonPrinter &Json, Function *Func) {
    Json.beginArray();
    for (const auto &Arg : *Func->Args) {
        Json.beginObject()
            .key("id").number(Arg->Id)
            .key("idx").number(Arg->Idx)
            .key("name").string(*Arg->Name)
            .key("uses").pipe(LogUses<FunctionArgument>, Arg.ptr())
            .key("vals").pipe(LogVals<FunctionArgument>, Arg.ptr())
            .endObject();
    }
    Json.endArray();
}

static void LogFuncInternals(JsonPrinter &Json, Function *Func) {
    Json.key("entry").number(Func->Entry->Id)
        .key("blocks").beginArray();
    for (const auto &Block : *Func->Blocks) {
        Json.beginObject()
            .key("id").number(Block->Id)
            .key("idx").number(Block->Idx)
            .key("name").string(*Block->Name)
            .key("uses").pipe(LogUses<BasicBlock>, Block.ptr())
            .key("enteredAt").beginArray(true);
        for (auto i : *Block->EnterTimes.getAndMaybeInit())
            Json.number(i.Time);
        Json.endArray();
        Json.key("instructions").beginArray();
        for (const auto &Inst : *Block->Insts) {
            Json.beginObject()
                .key("id").number(Inst->Id)
                .key("idx").number(Inst->Idx)
                .key("vreg").string(*Inst->Vreg)
                .key("instName").string(*Inst->InstName)
                .key("repr").string(*Inst->Repr)
                .key("uses").pipe(LogUses<Instruction>, Inst.ptr())
                .key("vals").pipe(LogVals<Instruction>, Inst.ptr())
                .key("instArgs").beginArray();
            for (const auto &Arg : *Inst->InstArgs) {
                if (Arg) Json.number(Arg->Id);
                else Json.null();
            }
            Json.endArray().endObject();
        }
        Json.endArray().endObject();
    }
    Json.endArray();
}

static void LogJson(__sanitizer::fd_t Fd) {
    JsonPrinter Json(Fd);
    Json.beginObject()
        .key("modules").beginArray();
    for (const auto &ModEnt : RT.Mods) {
        auto *Mod = ModEnt.Module;
        Json.beginObject()
            .key("name").string(*Mod->FileName)
            .key("functions").beginArray();
        for (const auto &Func : *Mod->Funcs) {
            auto *Symbolizer = __sanitizer::Symbolizer::GetOrInit();
            Json.beginObject()
                .key("id").number(Func->Id)
                .key("name").string(*Func->Name)
                .key("demangled").string(Symbolizer->Demangle(Func->Name->data()))
                .key("implemented").boolean(Func->Blocks)
                .key("runs").pipe(LogFuncRuns, Func.ptr())
                .key("args").pipe(LogFuncArgs, Func.ptr());
            if (Func->Blocks)
                LogFuncInternals(Json, Func.ptr());
            Json.endObject();
        }
        Json.endArray().endObject();
    }
    Json.endArray().endObject();
}

static void LogResults() {
    const char *Filename = __sanitizer::GetEnv("VIZ_DATAFLOW");
    if (!Filename) return;
    auto Fd = __sanitizer::OpenFile(Filename, __sanitizer::WrOnly);
    if (Fd == __sanitizer::InvalidFd) return;
    LogJson(Fd);
}

} // namespace
