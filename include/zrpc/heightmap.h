#pragma once

#include <Eigen/Core>
#include <filesystem>
#include <memory>
#include <vector>

#include "zrpc/rpc.h"

namespace zrpc {

// One entry in a heightmap list: the float32 height raster (a GeoTIFF storing
// per-pixel terrain altitude in metres, readable by OpenCV) plus the RPC of the
// image it is aligned with. Back-projecting pixel (col, row) at its stored
// height through the RPC yields the corresponding 3D ground point -- the RPC
// analogue of COLMAP's depth-map back-projection.
struct HeightmapEntry {
  std::filesystem::path heightmap_path;
  RpcInfo rpc;
};

// Read/write the heightmap list as a top-level JSON array of
// {"path": "...", "rpc": {...}} objects. The (de)serialization hooks live in
// zrpc/json.h; callers of these helpers must include it so the hooks are
// visible, but the declarations here keep nlohmann out of this header.
std::vector<HeightmapEntry> ReadHeightmapList(const std::filesystem::path& json_path);
void WriteHeightmapList(const std::filesystem::path& json_path, const std::vector<HeightmapEntry>& entries);

// A fused 3D point: geographic position as an Eigen vector (x = lon, y = lat
// [degrees], z = alt [metres]) plus the indices (into the input heightmap list)
// of the views that agreed on it.
struct FusedPoint {
  Eigen::Vector3d position = Eigen::Vector3d::Zero();
  std::vector<int> visibility;
};

// Options for heightmap fusion, the RPC analogue of COLMAP's depth-map fusion
// (colmap/mvs/fusion.h). This is the lean variant: consistency is decided by
// altitude agreement across views, gated by a per-view overlap pre-filter.
struct HeightmapFusionOptions {
  // Absolute altitude tolerance (metres): an overlapping view agrees with the
  // reference iff |its_height - reference_alt| <= this. COLMAP uses a relative
  // depth error, but terrain altitude is absolute (and may be near zero or
  // negative), so an absolute metre threshold is the robust choice.
  double max_height_error_m = 2.0;

  // Maximum round-trip reprojection error (pixels). For each agreeing overlap,
  // its back-projected 3D point is re-projected into the reference view; the
  // pixel distance to the original seed must be <= this. Catches geometric
  // drift between views that the height check alone misses. Mirrors COLMAP's
  // max_reproj_error. Set <= 0 to disable the check.
  double max_reproj_error_px = 2.0;
  // Minimum number of contributors (the reference plus the overlapping views
  // that agreed) required to emit a fused point. Mirrors min_num_pixels.
  int min_num_pixels = 2;
  // Cap on contributors per fused point, stopping one point from absorbing an
  // unbounded area. Mirrors max_num_pixels.
  int max_num_pixels = 10000;
  // Sentinel height value treated as no-data, in addition to NaN.
  double no_data_value = -9999.0;
};

// Fuses a list of aligned heightmap/RPC pairs into a consistent 3D point
// cloud, after COLMAP's mvs::StereoFusion but with RPC cameras and an altitude
// (rather than depth) field. OpenCV (heightmap raster I/O) and GDAL (the RPC
// transform) are fully hidden behind PIMPL. Single-threaded.
class HeightmapFusion {
 public:
  HeightmapFusion(HeightmapFusionOptions options, std::vector<HeightmapEntry> entries);
  ~HeightmapFusion();
  HeightmapFusion(HeightmapFusion&&) noexcept;
  HeightmapFusion& operator=(HeightmapFusion&&) noexcept;
  HeightmapFusion(const HeightmapFusion&) = delete;
  HeightmapFusion& operator=(const HeightmapFusion&) = delete;

  // False if any heightmap failed to load (missing/unreadable, or not
  // single-channel float32) or any RPC is invalid. Run() is a no-op then.
  [[nodiscard]] bool IsValid() const noexcept;

  // Run single-threaded fusion; returns the fused points (empty if !IsValid()).
  std::vector<FusedPoint> Run();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Write fused points as an ASCII PLY (x = lon, y = lat, z = alt).
void WriteFusedPointsPly(const std::filesystem::path& path, const std::vector<FusedPoint>& points);

}  // namespace zrpc
