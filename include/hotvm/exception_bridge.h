#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>

namespace hotvm {

using ExceptionTypeId = std::uint32_t;
using ThrowFn = void (*)(void*);
using DtorFn = void (*)(void*);

class ExceptionBridge {
 public:
  static ExceptionBridge& Instance();

  void RegisterThrow(ExceptionTypeId id, ThrowFn fn);
  void RegisterDtor(std::uint32_t dtor_id, DtorFn fn);

  [[noreturn]] void Throw(ExceptionTypeId id, void* obj) const;
  void RunDtor(std::uint32_t dtor_id, void* obj) const;

 private:
  ExceptionBridge() = default;
};

template <typename T>
[[noreturn]] void ThrowWrapper(void* exception_obj) {
  throw *reinterpret_cast<T*>(exception_obj);
}

template <typename T>
void DtorWrapper(void* obj) {
  reinterpret_cast<T*>(obj)->~T();
}

}  // namespace hotvm

