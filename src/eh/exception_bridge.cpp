#include "hotvm/exception_bridge.h"

#include <stdexcept>

namespace hotvm {

namespace {
std::unordered_map<ExceptionTypeId, ThrowFn> g_throwers;
std::unordered_map<std::uint32_t, DtorFn> g_dtors;
}  // namespace

ExceptionBridge& ExceptionBridge::Instance() {
  static ExceptionBridge bridge;
  return bridge;
}

void ExceptionBridge::RegisterThrow(ExceptionTypeId id, ThrowFn fn) { g_throwers[id] = fn; }

void ExceptionBridge::RegisterDtor(std::uint32_t dtor_id, DtorFn fn) { g_dtors[dtor_id] = fn; }

[[noreturn]] void ExceptionBridge::Throw(ExceptionTypeId id, void* obj) const {
  auto it = g_throwers.find(id);
  if (it == g_throwers.end()) {
    throw std::runtime_error("unregistered exception type");
  }
  it->second(obj);
  __builtin_unreachable();
}

void ExceptionBridge::RunDtor(std::uint32_t dtor_id, void* obj) const {
  auto it = g_dtors.find(dtor_id);
  if (it == g_dtors.end()) {
    return;
  }
  it->second(obj);
}

}  // namespace hotvm

