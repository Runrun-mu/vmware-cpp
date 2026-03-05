#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace hotvm {

using FuncId = std::uint32_t;
using WrapperId = std::uint32_t;

constexpr std::size_t kMaxArgs = 16;
constexpr std::size_t kWrapperStubCount = 1024;

enum class ArgKind : std::uint8_t {
  kI64 = 0,
  kF64 = 1,
  kPtr = 2,
};

enum class RetKind : std::uint8_t {
  kVoid = 0,
  kI64 = 1,
  kF64 = 2,
  kPtr = 3,
  kStructByReg = 4,
  kStructByRef = 5,
};

enum class CallConv : std::uint32_t {
  kAapcs64 = 0,
};

struct BindInfo {
  std::uint32_t frame_size;
  CallConv call_conv;
  FuncId func_id;
  std::uint32_t arg_count;
  std::array<ArgKind, kMaxArgs> arg_layout;
  RetKind ret_layout;
  std::uint32_t flags;
};

struct WrapperMeta {
  const BindInfo* bind_info;
  FuncId func_id;
  std::uint32_t flags;
  std::int64_t this_adjust;
};

struct AdapterFrame {
  std::uint64_t x[8];
  alignas(16) std::uint8_t v[8][16];
  std::uint64_t wrapper_id;
  std::uint64_t caller_sp;

  std::uint64_t ret_x[2];
  alignas(16) std::uint8_t ret_v[4][16];
  std::uint64_t ret_x8;
  std::uint32_t ret_kind;
  std::uint32_t reserved;
};

static_assert(offsetof(AdapterFrame, x) == 0);
static_assert(offsetof(AdapterFrame, v) == 64);
static_assert(offsetof(AdapterFrame, wrapper_id) == 192);
static_assert(offsetof(AdapterFrame, caller_sp) == 200);
static_assert(offsetof(AdapterFrame, ret_x) == 208);
static_assert(offsetof(AdapterFrame, ret_v) == 224);
static_assert(offsetof(AdapterFrame, ret_x8) == 288);
static_assert(offsetof(AdapterFrame, ret_kind) == 296);
static_assert(sizeof(AdapterFrame) == 304);

struct Value {
  ArgKind kind{ArgKind::kI64};
  std::uint64_t bits{0};
};

inline Value MakeI64(std::int64_t v) {
  return Value{ArgKind::kI64, static_cast<std::uint64_t>(v)};
}

inline Value MakePtr(void* v) {
  return Value{ArgKind::kPtr, reinterpret_cast<std::uint64_t>(v)};
}

inline Value MakeF64(double v) {
  Value out;
  out.kind = ArgKind::kF64;
  static_assert(sizeof(double) == sizeof(std::uint64_t));
  std::uint64_t bits = 0;
  __builtin_memcpy(&bits, &v, sizeof(v));
  out.bits = bits;
  return out;
}

inline double AsF64(const Value& v) {
  double out = 0.0;
  std::uint64_t bits = v.bits;
  __builtin_memcpy(&out, &bits, sizeof(out));
  return out;
}

}  // namespace hotvm
