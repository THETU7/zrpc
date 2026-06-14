#pragma once

// Internal raster math helpers shared by src/heightmap.cpp and src/dsm.cpp.
// Header-only (inline) so each TU gets the definitions without a new .cpp --
// mirrors the src/srs_internal.h internal-header pattern. Keep this out of
// include/zrpc/: these are implementation details, not public API.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace zrpc::detail {

// True for finite heights that are not the configured no-data sentinel.
inline bool IsValidHeight(float h, double no_data_value) noexcept {
  if (std::isnan(h)) {
    return false;
  }
  return std::fabs(static_cast<double>(h) - no_data_value) > 1e-3;
}

// Median of a mutable sequence (even-length averages the two middle values).
// Destructive: uses nth_element for O(n) selection. Empty input -> 0.
inline double Median(std::vector<double>& values) {
  if (values.empty()) {
    return 0.0;
  }
  const auto mid = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
  std::nth_element(values.begin(), mid, values.end());
  if (values.size() % 2 == 0) {
    const auto lower_max = std::max_element(values.begin(), mid);
    return (*lower_max + *mid) / 2.0;
  }
  return *mid;
}

}  // namespace zrpc::detail
