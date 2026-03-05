#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "hotvm/types.h"

namespace hotvm {

struct PatchEntry {
  FuncId target_func_id{0};
  BindInfo bind{};
  std::int64_t this_adjust{0};
};

struct PatchManifest {
  std::vector<PatchEntry> patches;
  std::vector<FuncId> rollbacks;
};

struct AppliedPatchResult {
  std::vector<WrapperId> allocated_wrappers;
};

PatchManifest LoadPatchManifestFromJson(const std::string& path);
AppliedPatchResult ApplyPatchManifest(const PatchManifest& manifest);
AppliedPatchResult ApplyPatchManifestFromJson(const std::string& path);

}  // namespace hotvm

