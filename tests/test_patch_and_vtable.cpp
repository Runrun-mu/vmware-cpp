#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "hotvm/bytecode.h"
#include "hotvm/function_patch.h"
#include "hotvm/runtime.h"
#include "hotvm/vtable_patch.h"
#include "hotvm/wrapper_table.h"

namespace {

using namespace hotvm;

int NativeAdd(int a, int b) { return a + b; }

struct Base {
  virtual std::uintptr_t Slot() { return 7; }
};

struct Left {
  virtual std::uintptr_t L() { return 1; }
};

struct Right {
  virtual std::uintptr_t R() { return 2; }
};

struct Multi : Left, Right {
  std::uintptr_t marker = 0xABCD;
  std::uintptr_t L() override { return 10; }
  std::uintptr_t R() override { return 20; }
};

TEST(PatchTest, FunctionPatchAndRollback) {
  Runtime& rt = Runtime::Instance();

  VmFunction fn;
  fn.id = 2000;
  fn.reg_count = 3;
  fn.param_layout = {ArgKind::kI64, ArgKind::kI64};
  fn.ret_kind = RetKind::kI64;
  fn.code = {
      Instruction{OpCode::kAddI64, 2, 0, 1, 0, 0},
      Instruction{OpCode::kRet, 2, 0, 0, 0, 0},
  };
  rt.RegisterVmFunction(std::move(fn));

  static BindInfo bind{};
  bind.call_conv = CallConv::kAapcs64;
  bind.func_id = 2000;
  bind.arg_count = 2;
  bind.arg_layout[0] = ArgKind::kI64;
  bind.arg_layout[1] = ArgKind::kI64;
  bind.ret_layout = RetKind::kI64;

  WrapperId wid = WrapperTable::Instance().Allocate(&bind);

  FunctionPatchTable::Instance().RegisterNative(1, reinterpret_cast<void*>(&NativeAdd));
  using Fn = int (*)(int, int);

  Fn before = reinterpret_cast<Fn>(FunctionPatchTable::Instance().GetCurrent(1));
  EXPECT_EQ(before(2, 5), 7);

  FunctionPatchTable::Instance().PatchToWrapper(1, wid);
  Fn patched = reinterpret_cast<Fn>(FunctionPatchTable::Instance().GetCurrent(1));
  EXPECT_EQ(patched(2, 5), 7);

  FunctionPatchTable::Instance().Rollback(1);
  Fn rollback = reinterpret_cast<Fn>(FunctionPatchTable::Instance().GetCurrent(1));
  EXPECT_EQ(rollback(2, 5), 7);

  WrapperTable::Instance().Free(wid);
}

TEST(VTablePatchTest, PatchVirtualSlotToWrapper) {
  Runtime& rt = Runtime::Instance();

  VmFunction fn;
  fn.id = 2001;
  fn.reg_count = 1;
  fn.param_layout = {ArgKind::kPtr};
  fn.ret_kind = RetKind::kPtr;
  fn.code = {
      Instruction{OpCode::kRet, 0, 0, 0, 0, 0},
  };
  rt.RegisterVmFunction(std::move(fn));

  static BindInfo bind{};
  bind.call_conv = CallConv::kAapcs64;
  bind.func_id = 2001;
  bind.arg_count = 1;
  bind.arg_layout[0] = ArgKind::kPtr;
  bind.ret_layout = RetKind::kPtr;

  WrapperId wid = WrapperTable::Instance().Allocate(&bind);

  Base obj;
  void*** as_vptr = reinterpret_cast<void***>(&obj);
  void** orig = *as_vptr;
  std::vector<void*> copy(orig, orig + 2);
  *as_vptr = copy.data();

  VTablePatchPlan plan;
  plan.slots.push_back(VTableSlotPatch{0, WrapperTable::Instance().GetWrapperAddress(wid)});
  VTablePatcher::Patch(*as_vptr, plan);

  EXPECT_EQ(obj.Slot(), reinterpret_cast<std::uintptr_t>(&obj));

  *as_vptr = orig;
  WrapperTable::Instance().Free(wid);
}

TEST(VTablePatchTest, ThisAdjustForSecondaryBase) {
  Runtime& rt = Runtime::Instance();

  VmFunction fn;
  fn.id = 2002;
  fn.reg_count = 1;
  fn.param_layout = {ArgKind::kPtr};
  fn.ret_kind = RetKind::kPtr;
  fn.code = {
      Instruction{OpCode::kRet, 0, 0, 0, 0, 0},
  };
  rt.RegisterVmFunction(std::move(fn));

  static BindInfo bind{};
  bind.call_conv = CallConv::kAapcs64;
  bind.func_id = 2002;
  bind.arg_count = 1;
  bind.arg_layout[0] = ArgKind::kPtr;
  bind.ret_layout = RetKind::kPtr;

  Multi m;
  Right* r = &m;
  std::ptrdiff_t delta = reinterpret_cast<char*>(&m) - reinterpret_cast<char*>(r);
  WrapperId wid = WrapperTable::Instance().Allocate(&bind, delta);

  void*** right_vptr_ref = reinterpret_cast<void***>(r);
  void** right_orig = *right_vptr_ref;
  std::vector<void*> copy(right_orig, right_orig + 2);
  *right_vptr_ref = copy.data();

  VTablePatchPlan plan;
  plan.slots.push_back(VTableSlotPatch{0, WrapperTable::Instance().GetWrapperAddress(wid)});
  VTablePatcher::Patch(*right_vptr_ref, plan);

  EXPECT_EQ(r->R(), reinterpret_cast<std::uintptr_t>(&m));

  *right_vptr_ref = right_orig;
  WrapperTable::Instance().Free(wid);
}

}  // namespace
