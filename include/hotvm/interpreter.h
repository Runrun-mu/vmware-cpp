#pragma once

#include <functional>
#include <unordered_map>
#include <vector>

#include "hotvm/bytecode.h"

namespace hotvm {

class Runtime;

class Interpreter {
 public:
  explicit Interpreter(Runtime& runtime);

  void RegisterFunction(VmFunction fn);
  const VmFunction* FindFunction(FuncId id) const;

  VmFrame Exec(FuncId id, const std::vector<Value>& args) const;

 private:
  Runtime& runtime_;
  std::unordered_map<FuncId, VmFunction> functions_;
};

}  // namespace hotvm

