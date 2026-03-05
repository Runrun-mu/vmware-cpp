#include <stdexcept>

#include <gtest/gtest.h>

#include "hotvm/bytecode.h"
#include "hotvm/exception_bridge.h"
#include "hotvm/runtime.h"
#include "hotvm/wrapper_table.h"

namespace {

using namespace hotvm;

struct DemoException {
  int code;
};

struct Tracker {
  static inline int dtor_count = 0;
  int value = 0;
  ~Tracker() { ++dtor_count; }
};

TEST(ExceptionTest, VmThrowCaughtByNative) {
  Runtime& rt = Runtime::Instance();
  ExceptionBridge::Instance().RegisterThrow(1, &ThrowWrapper<DemoException>);

  VmFunction fn;
  fn.id = 3000;
  fn.reg_count = 1;
  fn.param_layout = {ArgKind::kPtr};
  fn.ret_kind = RetKind::kVoid;
  fn.code = {
      Instruction{OpCode::kThrow, 0, 0, 0, 0, 1},
  };
  rt.RegisterVmFunction(std::move(fn));

  static BindInfo bind{};
  bind.call_conv = CallConv::kAapcs64;
  bind.func_id = 3000;
  bind.arg_count = 1;
  bind.arg_layout[0] = ArgKind::kPtr;
  bind.ret_layout = RetKind::kVoid;

  WrapperId wid = WrapperTable::Instance().Allocate(&bind);
  using Fn = void (*)(void*);
  Fn fn_ptr = reinterpret_cast<Fn>(WrapperTable::Instance().GetWrapperAddress(wid));

  DemoException ex{17};
  bool caught = false;
  try {
    fn_ptr(&ex);
  } catch (const DemoException& e) {
    caught = true;
    EXPECT_EQ(e.code, 17);
  }

  EXPECT_TRUE(caught);
  WrapperTable::Instance().Free(wid);
}

TEST(ExceptionTest, NativeThrowCaughtByVmCatchFlowAndUnwind) {
  Runtime& rt = Runtime::Instance();
  ExceptionBridge::Instance().RegisterDtor(88, &DtorWrapper<Tracker>);

  rt.RegisterNativeCallable(9000, NativeCallable{.fn = [](const std::vector<Value>&) -> Value {
                              throw std::runtime_error("boom");
                            }});

  VmFunction fn;
  fn.id = 3001;
  fn.reg_count = 3;
  fn.param_layout = {ArgKind::kPtr};
  fn.ret_kind = RetKind::kI64;
  fn.code = {
      Instruction{OpCode::kTryEnter, 0, 0, 0, 0, 5},      // 0
      Instruction{OpCode::kCall, 1, 1, 0, 0, 9000},       // 1
      Instruction{OpCode::kTryExit, 0, 0, 0, 0, 0},       // 2
      Instruction{OpCode::kLdiI64, 2, 0, 0, 0, 0},        // 3
      Instruction{OpCode::kRet, 2, 0, 0, 0, 0},           // 4
      Instruction{OpCode::kLdiI64, 2, 0, 0, 0, 42},       // 5
      Instruction{OpCode::kRet, 2, 0, 0, 0, 0},           // 6
  };
  fn.unwind_entries = {
      UnwindEntry{1, 2, 0, 88},
  };
  rt.RegisterVmFunction(std::move(fn));

  Tracker::dtor_count = 0;
  Tracker tracker{};
  VmFrame out = rt.ExecVm(3001, {MakePtr(&tracker)});
  EXPECT_EQ(static_cast<std::int64_t>(out.ret.bits), 42);
  EXPECT_EQ(Tracker::dtor_count, 1);
}

}  // namespace

