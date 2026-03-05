#pragma once

#include <functional>
#include <unordered_map>
#include <vector>

#include "hotvm/bytecode.h"
#include "hotvm/types.h"

namespace hotvm {

class Interpreter;

struct NativeCallable {
  std::function<Value(const std::vector<Value>&)> fn;
};

class Runtime {
 public:
  static Runtime& Instance();

  void RegisterVmFunction(VmFunction fn);
  void RegisterNativeCallable(FuncId id, NativeCallable callable);

  VmFrame ExecVm(FuncId id, const std::vector<Value>& args) const;
  Value CallNative(FuncId id, const std::vector<Value>& args) const;

  void AdapterDispatch(AdapterFrame* frame) const;

 private:
  Runtime();
  ~Runtime();

  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;

  Interpreter* interpreter_;
  std::unordered_map<FuncId, NativeCallable> native_callables_;
};

extern "C" void AdapterDispatch(AdapterFrame* frame);

}  // namespace hotvm

