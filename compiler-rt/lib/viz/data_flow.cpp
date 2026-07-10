#include "llvm/RtData/Instrumentation/DataFlowViz.h"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

using namespace llvm::rtdata;
using namespace llvm::rtdata::data_flow_viz;

//----------------------------------------------------------------------------//
// Runtime data collection
//----------------------------------------------------------------------------//

static std::vector<Module*> &Modules() {
    static std::vector<Module*> mods;
    return mods;
}

static Instruction *caller = nullptr;

static void setup();
extern "C" void __viz_registerModule(Module *Mod) {
    setup();
    Modules().push_back(Mod);
}

static Timestamp getTimestamp() {
    static Timestamp time = 0;
    return ++time;
}

extern "C" void __viz_logValue_int64(Runtime<ValueRecords> *recs, int64_t v) {
    recs->getAndMaybeInit()->push_back({ getTimestamp(), std::to_string(v) });
}

extern "C" void __viz_logValue_ptr(Runtime<ValueRecords> *recs, const void *v) {
    std::ostringstream oss;
    oss << v;
    recs->getAndMaybeInit()->push_back({ getTimestamp(), oss.str() });
}

extern "C" void __viz_callFunction(Instruction *instr) {
    caller = instr;
}

extern "C" int64_t __viz_enterFunction(Function *func) {
    func->Runs.getAndMaybeInit()->push_back({ caller, getTimestamp(), 0 });
    return func->Runs.getAndMaybeInit()->size()-1;
}

extern "C" void __viz_exitFunction(Function *func, int64_t run) {
    func->Runs.getAndMaybeInit()->at(run).End = getTimestamp();
    caller = nullptr;
}

extern "C" void __viz_enterBlock(BasicBlock *block) {
    block->EnterTimes.getAndMaybeInit()->push_back(getTimestamp());
}

//----------------------------------------------------------------------------//
// Logging
//----------------------------------------------------------------------------//

namespace __cxxabiv1 {
  extern "C" __attribute__((weak))
  char *__cxa_demangle(const char *mangled, char *buffer, size_t *length, int *status);
} // namespace __cxxabiv1

static std::string demangle(std::string_view name) {
    std::string str(name);
    if (&__cxxabiv1::__cxa_demangle) {
        if (char *demangled_name = __cxxabiv1::__cxa_demangle(str.c_str(), 0, 0, 0)) {
            std::string result(demangled_name);
            free(demangled_name);
            return result;
        }
    }
    return str;
}

namespace {

/// A little dumb json serializer, with no trees unlike llvm/support/JSON.h
class JsonPrinter {
    std::ostream &Os;
    bool HadFirstElem = false, AfterName = false;
    size_t Indent = 0;
    size_t CompressAfter = -1;

    void writeIndent() {
        if (Indent < CompressAfter)
            for (size_t i = 0; i < Indent; ++i) Os << "  ";
    }

    void beforeValue() {
        if (HadFirstElem && !AfterName) {
            if (Indent < CompressAfter) { Os << ",\n"; writeIndent(); }
            else { Os << ", "; }
        }
        AfterName = false;
    }

    JsonPrinter &beginGroup(char ch, bool compress = false) {
        beforeValue();
        Os << ch;
        if (compress) CompressAfter = Indent;
        if (Indent < CompressAfter) Os << '\n'; 
        ++Indent; writeIndent();
        HadFirstElem = false;
        return *this;
    }
    JsonPrinter &endGroup(char ch) {
        if (Indent < CompressAfter) Os << '\n'; 
        --Indent; writeIndent();
        if (Indent == CompressAfter) CompressAfter = -1;
        Os << ch;
        HadFirstElem = true;
        return *this;
    }

public:

    JsonPrinter(std::ostream &os) :Os(os) {}

    JsonPrinter &beginObject(bool compress = false) { return beginGroup('{', compress); }
    JsonPrinter &beginArray(bool compress = false) { return beginGroup('[', compress); }
    JsonPrinter &endObject() { return endGroup('}'); }
    JsonPrinter &endArray() { return endGroup(']'); }

    JsonPrinter &key(std::string_view key) {
        beforeValue();
        Os << std::quoted(key) << ": ";
        AfterName = true;
        return *this;
    }

    JsonPrinter &string(std::string_view str) {
        beforeValue();
        Os << '"';
        for (char ch : str) {
            switch (ch) {
                case '\n': Os << "\\n"; break;
                case '"': Os << "\\\""; break;
                default: Os << ch; break;
            }
        }
        Os << '"';
        HadFirstElem = true;
        return *this;
    }
    JsonPrinter &number(int64_t val) {
        beforeValue(); Os << val; HadFirstElem = true; return *this;
    }
    JsonPrinter &boolean(bool v) {
        beforeValue(); Os << (v ? "true" : "false"); HadFirstElem = true; return *this;
    }
    JsonPrinter &null() {
        beforeValue(); Os << "null"; HadFirstElem = true; return *this;
    }

    template<typename ...Args>
    JsonPrinter &pipe(void(*f)(JsonPrinter&, Args ...), Args ...args) {
        f(*this, args...);
        return *this;
    }
};

} // namespace

template<typename T>
static void logUses(JsonPrinter &Json, T *Obj) {
    Json.beginArray(true);
    for (auto User : *Obj->Uses)
        if (User) Json.number(User->Id);
    Json.endArray();
}

template<typename T>
static void logVals(JsonPrinter &Json, T *Obj) {
    Json.beginArray(true);
    for (const auto &Val : *Obj->Vals.getAndMaybeInit())
        Json.beginObject()
            .key("value").string(Val.Value)
            .key("time").number(Val.Time)
            .endObject();
    Json.endArray();
}

static void logFuncRuns(JsonPrinter &Json, Function *Func) {
    Json.beginArray();
    for (auto Run : *Func->Runs.getAndMaybeInit()) {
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

static void logFuncArgs(JsonPrinter &Json, Function *Func) {
    Json.beginArray();
    for (auto Arg : *Func->Args) {
        Json.beginObject()
            .key("id").number(Arg->Id)
            .key("idx").number(Arg->Idx)
            .key("name").string(*Arg->Name)
            .key("uses").pipe(logUses<FunctionArgument>, Arg.ptr())
            .key("vals").pipe(logVals<FunctionArgument>, Arg.ptr())
            .endObject();
    }
    Json.endArray();
}

static void logFuncInternals(JsonPrinter &Json, Function *Func) {
    Json.key("entry").number(Func->Entry->Id)
        .key("blocks").beginArray();
    for (auto Block : *Func->Blocks) {
        Json.beginObject()
            .key("id").number(Block->Id)
            .key("idx").number(Block->Idx)
            .key("name").string(*Block->Name)
            .key("uses").pipe(logUses<BasicBlock>, Block.ptr())
            .key("enteredAt").beginArray(true);
        for (auto i : *Block->EnterTimes.getAndMaybeInit())
            Json.number(i);
        Json.endArray();
        Json.key("instructions").beginArray();
        for (auto Inst : *Block->Insts) {
            Json.beginObject()
                .key("id").number(Inst->Id)
                .key("idx").number(Inst->Idx)
                .key("vreg").string(*Inst->Vreg)
                .key("instName").string(*Inst->InstName)
                .key("repr").string(*Inst->Repr)
                .key("uses").pipe(logUses<Instruction>, Inst.ptr())
                .key("vals").pipe(logVals<Instruction>, Inst.ptr())
                .key("instArgs").beginArray();
            for (auto Arg : *Inst->InstArgs) {
                if (Arg) Json.number(Arg->Id);
                else Json.null();
            }
            Json.endArray().endObject();
        }
        Json.endArray().endObject();
    }
    Json.endArray();
}

static void logJson(std::ostream &os) {
    JsonPrinter Json(os);
    Json.beginObject()
        .key("modules").beginArray();
    for (auto *Mod : Modules()) {
        Json.beginObject()
            .key("name").string(*Mod->FileName)
            .key("functions").beginArray();
        for (auto Func : *Mod->Funcs) {
            Json.beginObject()
                .key("id").number(Func->Id)
                .key("name").string(*Func->Name)
                .key("demangled").string(demangle(*Func->Name))
                .key("implemented").boolean(Func->Blocks)
                .key("runs").pipe(logFuncRuns, Func.ptr())
                .key("args").pipe(logFuncArgs, Func.ptr());
            if (Func->Blocks)
                logFuncInternals(Json, Func.ptr());
            Json.endObject();
        }
        Json.endArray().endObject();
    }
    Json.endArray().endObject();
}

static void finish() {
    const char *file = getenv("VIZ_DATAFLOW");
    if (file) {
        std::ofstream ofs(file);
        logJson(ofs);
    }
}

static void setup() {
    static bool setup_done = false;
    if (setup_done) return;
    setup_done = true;
    // HACK: this constructs static modules object before,
    //       so it's destructor (which is registered internally
    //       via atexit-like api executes AFTER we log results.
    //       Sadly we cannot specify order of atexit manually.
    //
    //       There also could be ways to do that via some class,
    //       which contains that modules array & has finish()
    //       in dtor, but this is more whacky.
    Modules();
    atexit(finish);
}

