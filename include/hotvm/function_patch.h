#pragma once

#include <cstdint>

#include "hotvm/types.h"

namespace hotvm {

class FunctionPatchTable {
 public:
  static FunctionPatchTable& Instance();

  void RegisterNative(FuncId id, void* fn);
  void* GetCurrent(FuncId id) const;
  void PatchToWrapper(FuncId id, WrapperId wrapper_id);
  void Rollback(FuncId id);

 private:
  FunctionPatchTable() = default;
};

}  // namespace hotvm

