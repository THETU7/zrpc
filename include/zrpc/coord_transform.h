#pragma once

#include <cstddef>
#include <memory>
#include <string_view>

#include "zrpc/crs.h"

namespace zrpc {

class CoordTransform;

// Convenience factories that build both spatial references through the unified
// SRS factory and construct a CoordTransform from them.
CoordTransform MakeCoordTransform(KnownCrs src, KnownCrs dst) noexcept;
CoordTransform MakeCoordTransform(Epsg src, Epsg dst) noexcept;
CoordTransform MakeCoordTransform(std::string_view src, std::string_view dst) noexcept;

// RAII wrapper over OGRCoordinateTransformation. Owns the source and target
// spatial references (kept alive for the transform's lifetime) and the OGR
// transform handle. GDAL is fully hidden behind PIMPL. Move-only.
class CoordTransform {
 public:
  CoordTransform() noexcept;
  CoordTransform(SpatialReference src, SpatialReference dst) noexcept;
  ~CoordTransform();
  CoordTransform(CoordTransform&& other) noexcept;
  CoordTransform& operator=(CoordTransform&& other) noexcept;
  CoordTransform(const CoordTransform&) = delete;
  CoordTransform& operator=(const CoordTransform&) = delete;

  [[nodiscard]] bool IsValid() const noexcept;

  // Single-point transforms. Return true iff the point transformed.
  bool Transform(double& x, double& y) const noexcept;
  bool Transform(double& x, double& y, double& z) const noexcept;

  // Batch transform of n points, in place. Returns true iff every point ok.
  bool Transform(std::size_t n, double* x, double* y, double* z, int* pabSuccess) const noexcept;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace zrpc
