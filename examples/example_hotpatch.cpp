#include <cstdint>
#include <iostream>

#include "hotvm/bytecode.h"
#include "hotvm/function_patch.h"
#include "hotvm/patch_manifest.h"
#include "hotvm/runtime.h"

namespace {
int NativeAdd(int a, int b) { return a + b; }
}  // namespace

int main() {
  using namespace hotvm;

  Runtime& rt = Runtime::Instance();

  VmFunction fn;
  fn.id = 100;
  fn.reg_count = 3;
  fn.param_layout = {ArgKind::kI64, ArgKind::kI64};
  fn.ret_kind = RetKind::kI64;
  fn.code = {
      Instruction{OpCode::kAddI64, 2, 0, 1, 0, 0},
      Instruction{OpCode::kRet, 2, 0, 0, 0, 0},
  };
  rt.RegisterVmFunction(std::move(fn));

  FunctionPatchTable::Instance().RegisterNative(7, reinterpret_cast<void*>(&NativeAdd));
  using Fn = int (*)(int, int);

  Fn before = reinterpret_cast<Fn>(FunctionPatchTable::Instance().GetCurrent(7));
  std::cout << "before patch: " << before(3, 4) << "\n";

  ApplyPatchManifestFromJson("examples/hotpatch_patch.json");
  Fn after = reinterpret_cast<Fn>(FunctionPatchTable::Instance().GetCurrent(7));
  std::cout << "after patch: " << after(3, 4) << "\n";

  ApplyPatchManifestFromJson("examples/hotpatch_rollback.json");
  Fn rollback = reinterpret_cast<Fn>(FunctionPatchTable::Instance().GetCurrent(7));
  std::cout << "after rollback: " << rollback(3, 4) << "\n";

  return 0;
}

