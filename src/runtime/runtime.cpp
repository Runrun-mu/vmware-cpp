#include "hotvm/runtime.h"

#include <stdexcept>

#include "hotvm/exception_bridge.h"
#include "hotvm/interpreter.h"
#include "hotvm/wrapper_table.h"

namespace hotvm {

Runtime& Runtime::Instance() {
  static Runtime runtime;
  return runtime;
}

Runtime::Runtime() : interpreter_(new Interpreter(*this)) {}

Runtime::~Runtime() { delete interpreter_; }

void Runtime::RegisterVmFunction(VmFunction fn) { interpreter_->RegisterFunction(std::move(fn)); }

void Runtime::RegisterNativeCallable(FuncId id, NativeCallable callable) {
  native_callables_[id] = std::move(callable);
}

VmFrame Runtime::ExecVm(FuncId id, const std::vector<Value>& args) const {
  return interpreter_->Exec(id, args);
}

Value Runtime::CallNative(FuncId id, const std::vector<Value>& args) const {
  auto it = native_callables_.find(id);
  if (it == native_callables_.end()) {
    throw std::runtime_error("native callable not found");
  }
  return it->second.fn(args);
}

void Runtime::AdapterDispatch(AdapterFrame* frame) const {
  const WrapperId wrapper_id = static_cast<WrapperId>(frame->wrapper_id);
  const WrapperMeta* meta = WrapperTable::Instance().GetMeta(wrapper_id);
  if (meta == nullptr || meta->bind_info == nullptr) {
    throw std::runtime_error("wrapper is not bound");
  }

  const BindInfo& bind = *meta->bind_info;
  if (bind.call_conv != CallConv::kAapcs64) {
    throw std::runtime_error("unsupported calling convention");
  }

  if (meta->this_adjust != 0) {
    frame->x[0] = static_cast<std::uint64_t>(static_cast<std::int64_t>(frame->x[0]) + meta->this_adjust);
  }

  std::vector<Value> args;
  args.reserve(bind.arg_count);

  std::size_t gpr = 0;
  std::size_t fpr = 0;
  std::size_t stack_off = 0;
  const auto* stack_base = reinterpret_cast<const std::uint8_t*>(frame->caller_sp);
  for (std::uint32_t i = 0; i < bind.arg_count; ++i) {
    switch (bind.arg_layout[i]) {
      case ArgKind::kI64:
      case ArgKind::kPtr:
        if (gpr < 8) {
          args.push_back(Value{bind.arg_layout[i], frame->x[gpr++]});
        } else {
          std::uint64_t bits = 0;
          __builtin_memcpy(&bits, stack_base + stack_off, sizeof(bits));
          args.push_back(Value{bind.arg_layout[i], bits});
          stack_off += sizeof(std::uint64_t);
        }
        break;
      case ArgKind::kF64: {
        if (fpr < 8) {
          std::uint64_t bits = 0;
          __builtin_memcpy(&bits, frame->v[fpr], sizeof(bits));
          args.push_back(Value{ArgKind::kF64, bits});
          ++fpr;
        } else {
          std::uint64_t bits = 0;
          __builtin_memcpy(&bits, stack_base + stack_off, sizeof(bits));
          args.push_back(Value{ArgKind::kF64, bits});
          stack_off += sizeof(std::uint64_t);
        }
        break;
      }
      default:
        throw std::runtime_error("unsupported arg kind");
    }
  }

  const VmFrame out = ExecVm(bind.func_id, args);

  frame->ret_kind = static_cast<std::uint32_t>(bind.ret_layout);
  frame->ret_x[0] = 0;
  frame->ret_x[1] = 0;
  frame->ret_x8 = 0;

  switch (bind.ret_layout) {
    case RetKind::kVoid:
      break;
    case RetKind::kI64:
    case RetKind::kPtr:
      frame->ret_x[0] = out.ret.bits;
      break;
    case RetKind::kF64:
      __builtin_memcpy(frame->ret_v[0], &out.ret.bits, sizeof(out.ret.bits));
      break;
    case RetKind::kStructByReg:
      frame->ret_x[0] = out.ret.bits;
      break;
    case RetKind::kStructByRef:
      frame->ret_x8 = out.ret.bits;
      break;
    default:
      throw std::runtime_error("unsupported return kind");
  }
}

extern "C" void AdapterDispatch(AdapterFrame* frame) { Runtime::Instance().AdapterDispatch(frame); }

}  // namespace hotvm
