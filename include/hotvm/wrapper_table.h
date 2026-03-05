#pragma once

#include <cstdint>

#include "hotvm/types.h"

namespace hotvm {

class WrapperTable {
 public:
  static WrapperTable& Instance();

  WrapperId Allocate(const BindInfo* bind_info, std::int64_t this_adjust = 0);
  void Rebind(WrapperId id, const BindInfo* bind_info, std::int64_t this_adjust = 0);
  void Free(WrapperId id);

  void* GetWrapperAddress(WrapperId id) const;
  const WrapperMeta* GetMeta(WrapperId id) const;
  WrapperMeta* GetMetaMutable(WrapperId id);

 private:
  WrapperTable() = default;
};

extern "C" {
extern WrapperMeta g_wrapper_meta_table[kWrapperStubCount];
extern void* g_wrapper_entry_table[kWrapperStubCount];
}

}  // namespace hotvm

