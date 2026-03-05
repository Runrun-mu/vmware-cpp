#include <cstdint>

#include <gtest/gtest.h>

#include "hotvm/bytecode.h"
#include "hotvm/runtime.h"
#include "hotvm/wrapper_table.h"

namespace {

using hotvm::ArgKind;
using hotvm::BindInfo;
using hotvm::CallConv;
using hotvm::FuncId;
using hotvm::Instruction;
using hotvm::OpCode;
using hotvm::RetKind;
using hotvm::Runtime;
using hotvm::VmFunction;
using hotvm::WrapperId;
using hotvm::WrapperTable;

TEST(RuntimeAdapterTest, IntArgsReturnThroughAsmWrapper) {
  Runtime& rt = Runtime::Instance();

  VmFunction fn;
  fn.id = 1000;
  fn.reg_count = 3;
  fn.param_layout = {ArgKind::kI64, ArgKind::kI64};
  fn.ret_kind = RetKind::kI64;
  fn.code = {
      Instruction{OpCode::kAddI64, 2, 0, 1, 0, 0},
      Instruction{OpCode::kRet, 2, 0, 0, 0, 0},
  };
  rt.RegisterVmFunction(std::move(fn));

  static BindInfo bind{};
  bind.frame_size = 0;
  bind.call_conv = CallConv::kAapcs64;
  bind.func_id = 1000;
  bind.arg_count = 2;
  bind.arg_layout[0] = ArgKind::kI64;
  bind.arg_layout[1] = ArgKind::kI64;
  bind.ret_layout = RetKind::kI64;

  WrapperId id = WrapperTable::Instance().Allocate(&bind);
  using Fn = std::int64_t (*)(std::int64_t, std::int64_t);
  Fn fn_ptr = reinterpret_cast<Fn>(WrapperTable::Instance().GetWrapperAddress(id));
  EXPECT_EQ(fn_ptr(9, 11), 20);

  WrapperTable::Instance().Free(id);
}

TEST(RuntimeAdapterTest, F64ReturnThroughAsmWrapper) {
  Runtime& rt = Runtime::Instance();

  VmFunction fn;
  fn.id = 1001;
  fn.reg_count = 1;
  fn.param_layout = {ArgKind::kF64};
  fn.ret_kind = RetKind::kF64;
  fn.code = {
      Instruction{OpCode::kRet, 0, 0, 0, 0, 0},
  };
  rt.RegisterVmFunction(std::move(fn));

  static BindInfo bind{};
  bind.frame_size = 0;
  bind.call_conv = CallConv::kAapcs64;
  bind.func_id = 1001;
  bind.arg_count = 1;
  bind.arg_layout[0] = ArgKind::kF64;
  bind.ret_layout = RetKind::kF64;

  WrapperId id = WrapperTable::Instance().Allocate(&bind);
  using Fn = double (*)(double);
  Fn fn_ptr = reinterpret_cast<Fn>(WrapperTable::Instance().GetWrapperAddress(id));
  EXPECT_DOUBLE_EQ(fn_ptr(3.25), 3.25);

  WrapperTable::Instance().Free(id);
}

TEST(RuntimeAdapterTest, IntArgsOver8UseCallerStack) {
  Runtime& rt = Runtime::Instance();

  VmFunction fn;
  fn.id = 1002;
  fn.reg_count = 11;
  fn.param_layout = {
      ArgKind::kI64, ArgKind::kI64, ArgKind::kI64, ArgKind::kI64, ArgKind::kI64,
      ArgKind::kI64, ArgKind::kI64, ArgKind::kI64, ArgKind::kI64, ArgKind::kI64,
  };
  fn.ret_kind = RetKind::kI64;
  fn.code = {
      Instruction{OpCode::kAddI64, 10, 0, 1, 0, 0},
      Instruction{OpCode::kAddI64, 10, 10, 2, 0, 0},
      Instruction{OpCode::kAddI64, 10, 10, 3, 0, 0},
      Instruction{OpCode::kAddI64, 10, 10, 4, 0, 0},
      Instruction{OpCode::kAddI64, 10, 10, 5, 0, 0},
      Instruction{OpCode::kAddI64, 10, 10, 6, 0, 0},
      Instruction{OpCode::kAddI64, 10, 10, 7, 0, 0},
      Instruction{OpCode::kAddI64, 10, 10, 8, 0, 0},
      Instruction{OpCode::kAddI64, 10, 10, 9, 0, 0},
      Instruction{OpCode::kRet, 10, 0, 0, 0, 0},
  };
  rt.RegisterVmFunction(std::move(fn));

  static BindInfo bind{};
  bind.frame_size = 0;
  bind.call_conv = CallConv::kAapcs64;
  bind.func_id = 1002;
  bind.arg_count = 10;
  for (std::size_t i = 0; i < bind.arg_count; ++i) {
    bind.arg_layout[i] = ArgKind::kI64;
  }
  bind.ret_layout = RetKind::kI64;

  WrapperId id = WrapperTable::Instance().Allocate(&bind);
  using Fn = std::int64_t (*)(std::int64_t, std::int64_t, std::int64_t, std::int64_t, std::int64_t,
                              std::int64_t, std::int64_t, std::int64_t, std::int64_t, std::int64_t);
  Fn fn_ptr = reinterpret_cast<Fn>(WrapperTable::Instance().GetWrapperAddress(id));
  EXPECT_EQ(fn_ptr(1, 2, 3, 4, 5, 6, 7, 8, 9, 10), 55);

  WrapperTable::Instance().Free(id);
}

}  // namespace
