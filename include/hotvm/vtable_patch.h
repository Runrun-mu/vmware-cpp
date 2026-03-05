#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "hotvm/types.h"

namespace hotvm {

struct VTableSlotPatch {
  std::size_t slot;
  void* target;
};

struct VTablePatchPlan {
  std::vector<VTableSlotPatch> slots;
};

class VTablePatcher {
 public:
  static void Patch(void** vtable, const VTablePatchPlan& plan);
};

}  // namespace hotvm

