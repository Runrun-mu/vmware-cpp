#include "hotvm/function_patch.h"

#include <mutex>
#include <unordered_map>

#include "hotvm/wrapper_table.h"

namespace hotvm {

namespace {
struct Entry {
  void* current{nullptr};
  void* original{nullptr};
};

std::mutex g_mu;
std::unordered_map<FuncId, Entry> g_entries;
}  // namespace

FunctionPatchTable& FunctionPatchTable::Instance() {
  static FunctionPatchTable table;
  return table;
}

void FunctionPatchTable::RegisterNative(FuncId id, void* fn) {
  std::lock_guard<std::mutex> lock(g_mu);
  Entry& e = g_entries[id];
  e.current = fn;
  if (e.original == nullptr) {
    e.original = fn;
  }
}

void* FunctionPatchTable::GetCurrent(FuncId id) const {
  std::lock_guard<std::mutex> lock(g_mu);
  auto it = g_entries.find(id);
  if (it == g_entries.end()) {
    return nullptr;
  }
  return it->second.current;
}

void FunctionPatchTable::PatchToWrapper(FuncId id, WrapperId wrapper_id) {
  std::lock_guard<std::mutex> lock(g_mu);
  Entry& e = g_entries[id];
  if (e.original == nullptr) {
    e.original = e.current;
  }
  e.current = WrapperTable::Instance().GetWrapperAddress(wrapper_id);
}

void FunctionPatchTable::Rollback(FuncId id) {
  std::lock_guard<std::mutex> lock(g_mu);
  auto it = g_entries.find(id);
  if (it == g_entries.end()) {
    return;
  }
  it->second.current = it->second.original;
}

}  // namespace hotvm

