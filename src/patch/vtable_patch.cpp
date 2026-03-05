#include "hotvm/vtable_patch.h"

namespace hotvm {

void VTablePatcher::Patch(void** vtable, const VTablePatchPlan& plan) {
  if (vtable == nullptr) {
    return;
  }
  for (const VTableSlotPatch& slot : plan.slots) {
    vtable[slot.slot] = slot.target;
  }
}

}  // namespace hotvm

