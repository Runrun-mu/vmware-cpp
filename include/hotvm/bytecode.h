#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "hotvm/types.h"

namespace hotvm {

enum class OpCode : std::uint8_t {
  kNop = 0,
  kLdiI64,
  kMov,
  kAddI64,
  kSubI64,
  kJmp,
  kJz,
  kCall,
  kRet,
  kThrow,
  kTryEnter,
  kTryExit,
};

struct Instruction {
  OpCode op{OpCode::kNop};
  std::uint16_t a{0};
  std::uint16_t b{0};
  std::uint16_t c{0};
  std::uint16_t d{0};
  std::int64_t imm{0};
};

struct UnwindEntry {
  std::uint32_t pc_begin{0};
  std::uint32_t pc_end{0};
  std::uint32_t obj_reg{0};
  FuncId dtor_func_id{0};
};

struct VmFunction {
  FuncId id{0};
  std::uint32_t reg_count{0};
  std::vector<ArgKind> param_layout;
  RetKind ret_kind{RetKind::kVoid};
  std::vector<Instruction> code;
  std::vector<UnwindEntry> unwind_entries;
};

struct VmFrame {
  std::vector<Value> regs;
  Value ret;
  RetKind ret_kind{RetKind::kVoid};
};

}  // namespace hotvm

