#include "hotvm/wrapper_table.h"

#include <mutex>
#include <stdexcept>

namespace hotvm {

namespace {
std::mutex g_mu;
bool g_used[kWrapperStubCount] = {};
}  // namespace

extern "C" WrapperMeta g_wrapper_meta_table[kWrapperStubCount] = {};

WrapperTable& WrapperTable::Instance() {
  static WrapperTable table;
  return table;
}

WrapperId WrapperTable::Allocate(const BindInfo* bind_info, std::int64_t this_adjust) {
  std::lock_guard<std::mutex> lock(g_mu);
  for (WrapperId i = 0; i < kWrapperStubCount; ++i) {
    if (g_used[i]) {
      continue;
    }
    g_used[i] = true;
    g_wrapper_meta_table[i].bind_info = bind_info;
    g_wrapper_meta_table[i].func_id = bind_info ? bind_info->func_id : 0;
    g_wrapper_meta_table[i].flags = bind_info ? bind_info->flags : 0;
    g_wrapper_meta_table[i].this_adjust = this_adjust;
    return i;
  }
  throw std::runtime_error("no free wrapper stubs");
}

void WrapperTable::Rebind(WrapperId id, const BindInfo* bind_info, std::int64_t this_adjust) {
  if (id >= kWrapperStubCount) {
    throw std::out_of_range("wrapper id out of range");
  }
  std::lock_guard<std::mutex> lock(g_mu);
  if (!g_used[id]) {
    throw std::runtime_error("wrapper id is not allocated");
  }
  g_wrapper_meta_table[id].bind_info = bind_info;
  g_wrapper_meta_table[id].func_id = bind_info ? bind_info->func_id : 0;
  g_wrapper_meta_table[id].flags = bind_info ? bind_info->flags : 0;
  g_wrapper_meta_table[id].this_adjust = this_adjust;
}

void WrapperTable::Free(WrapperId id) {
  if (id >= kWrapperStubCount) {
    throw std::out_of_range("wrapper id out of range");
  }
  std::lock_guard<std::mutex> lock(g_mu);
  g_used[id] = false;
  g_wrapper_meta_table[id] = WrapperMeta{};
}

void* WrapperTable::GetWrapperAddress(WrapperId id) const {
  if (id >= kWrapperStubCount) {
    return nullptr;
  }
  return g_wrapper_entry_table[id];
}

const WrapperMeta* WrapperTable::GetMeta(WrapperId id) const {
  if (id >= kWrapperStubCount) {
    return nullptr;
  }
  return &g_wrapper_meta_table[id];
}

WrapperMeta* WrapperTable::GetMetaMutable(WrapperId id) {
  if (id >= kWrapperStubCount) {
    return nullptr;
  }
  return &g_wrapper_meta_table[id];
}

}  // namespace hotvm

