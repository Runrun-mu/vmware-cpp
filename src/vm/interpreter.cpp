#include "hotvm/interpreter.h"

#include <stdexcept>
#include <utility>

#include "hotvm/exception_bridge.h"
#include "hotvm/runtime.h"

namespace hotvm {

namespace {

struct VmRaised {
  std::uint32_t type_id;
  Value payload;
};

struct TryNode {
  std::uint32_t type_id;
  std::size_t catch_pc;
};

inline std::int64_t AsI64(const Value& v) { return static_cast<std::int64_t>(v.bits); }

}  // namespace

Interpreter::Interpreter(Runtime& runtime) : runtime_(runtime) {}

void Interpreter::RegisterFunction(VmFunction fn) { functions_[fn.id] = std::move(fn); }

const VmFunction* Interpreter::FindFunction(FuncId id) const {
  auto it = functions_.find(id);
  if (it == functions_.end()) {
    return nullptr;
  }
  return &it->second;
}

VmFrame Interpreter::Exec(FuncId id, const std::vector<Value>& args) const {
  const VmFunction* fn = FindFunction(id);
  if (fn == nullptr) {
    throw std::runtime_error("VM function not found");
  }

  VmFrame frame;
  frame.regs.resize(fn->reg_count);
  frame.ret_kind = fn->ret_kind;
  for (std::size_t i = 0; i < args.size() && i < frame.regs.size(); ++i) {
    frame.regs[i] = args[i];
  }

  std::vector<TryNode> trys;
  std::size_t pc = 0;
  while (pc < fn->code.size()) {
    const Instruction& in = fn->code[pc];
    try {
      switch (in.op) {
        case OpCode::kNop:
          ++pc;
          break;
        case OpCode::kLdiI64:
          frame.regs[in.a] = MakeI64(in.imm);
          ++pc;
          break;
        case OpCode::kMov:
          frame.regs[in.a] = frame.regs[in.b];
          ++pc;
          break;
        case OpCode::kAddI64:
          frame.regs[in.a] = MakeI64(AsI64(frame.regs[in.b]) + AsI64(frame.regs[in.c]));
          ++pc;
          break;
        case OpCode::kSubI64:
          frame.regs[in.a] = MakeI64(AsI64(frame.regs[in.b]) - AsI64(frame.regs[in.c]));
          ++pc;
          break;
        case OpCode::kJmp:
          pc = static_cast<std::size_t>(in.imm);
          break;
        case OpCode::kJz:
          if (frame.regs[in.a].bits == 0) {
            pc = static_cast<std::size_t>(in.imm);
          } else {
            ++pc;
          }
          break;
        case OpCode::kCall: {
          std::vector<Value> call_args;
          call_args.reserve(in.c);
          for (std::size_t i = 0; i < in.c; ++i) {
            call_args.push_back(frame.regs[in.b + i]);
          }

          Value ret;
          if (FindFunction(static_cast<FuncId>(in.imm)) != nullptr) {
            ret = Exec(static_cast<FuncId>(in.imm), call_args).ret;
          } else {
            ret = runtime_.CallNative(static_cast<FuncId>(in.imm), call_args);
          }
          frame.regs[in.a] = ret;
          ++pc;
          break;
        }
        case OpCode::kRet:
          frame.ret = frame.regs[in.a];
          return frame;
        case OpCode::kThrow: {
          ExceptionBridge::Instance().Throw(static_cast<std::uint32_t>(in.imm),
                                            reinterpret_cast<void*>(frame.regs[in.a].bits));
          break;
        }
        case OpCode::kTryEnter:
          trys.push_back(TryNode{static_cast<std::uint32_t>(in.a), static_cast<std::size_t>(in.imm)});
          ++pc;
          break;
        case OpCode::kTryExit:
          if (!trys.empty()) {
            trys.pop_back();
          }
          ++pc;
          break;
      }
    } catch (...) {
      for (const UnwindEntry& uw : fn->unwind_entries) {
        if (pc >= uw.pc_begin && pc < uw.pc_end) {
          void* obj = reinterpret_cast<void*>(frame.regs[uw.obj_reg].bits);
          ExceptionBridge::Instance().RunDtor(uw.dtor_func_id, obj);
        }
      }

      if (trys.empty()) {
        throw;
      }
      const TryNode node = trys.back();
      trys.pop_back();
      (void)node.type_id;
      pc = node.catch_pc;
    }
  }

  frame.ret = MakeI64(0);
  return frame;
}

}  // namespace hotvm

