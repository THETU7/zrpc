#pragma once

#include <Eigen/Core>
#include <array>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace zrpc {

// Number of coefficients in a third-order RPC polynomial in three variables.
inline constexpr int kRpcCoeffCount = 20;

// Image-space point as an Eigen vector: x() = column (sample/pixel), y() = line
// (row). Coordinates use GDAL's pixel-center convention (pixel centers at 0.5),
// matching how GDAL evaluates the RPC: a ground->image result carries a +0.5
// offset and the inverse subtracts it; the two cancel in any round trip.
using ImagePoint = Eigen::Vector2d;

// Ground-space point as an Eigen vector: x() = longitude, y() = latitude
// [degrees], z() = altitude [metres].
using GroundPoint = Eigen::Vector3d;

// Rational Polynomial Coefficient model parameters, mirroring the GeoTIFF RPC
// specification (http://geotiff.maptools.org/rpc_prop.html) with zrpc naming.
// Coefficient arrays follow the standard 20-term third-order ordering used by
// GDAL (constant, L, P, H, LP, LH, PH, L^2, ...).
struct RpcInfo {
  // Image-space offset and scale (pixels).
  double line_off = 0.0;
  double samp_off = 0.0;
  double line_scale = 1.0;
  double samp_scale = 1.0;

  // Geodetic offset and scale (degrees / metres).
  double lat_off = 0.0;
  double long_off = 0.0;
  double height_off = 0.0;
  double lat_scale = 1.0;
  double long_scale = 1.0;
  double height_scale = 1.0;

  // Third-order rational polynomial coefficients.
  std::array<double, kRpcCoeffCount> line_num_coef{};
  std::array<double, kRpcCoeffCount> line_den_coef{};
  std::array<double, kRpcCoeffCount> samp_num_coef{};
  std::array<double, kRpcCoeffCount> samp_den_coef{};

  // Validity region (degrees): longitude spans [-180, 180], latitude [-90, 90].
  double min_long = -180.0;
  double min_lat = -90.0;
  double max_long = 180.0;
  double max_lat = 90.0;

  // RMS error estimates (metres).
  double err_bias = 0.0;
  double err_rand = 0.0;
};

// Options forwarded to the GDAL RPC transformer.
struct RpcTransformerOptions {
  // Convergence threshold (pixels) for the inverse RPC iteration.
  double pix_err_threshold = 0.1;
  // If finite, passed to GDAL as RPC_HEIGHT (constant terrain height, metres).
  double fixed_height_m = std::numeric_limits<double>::quiet_NaN();
  // Extra GDAL RPC transformer options, e.g. {"RPC_HEIGHT_SCALE", "1.0"}.
  std::vector<std::pair<std::string, std::string>> extra_options;
};

// RAII wrapper around GDALCreateRPCTransformer / GDALRPCTransform, providing
// reversible ground<->image mapping. GDAL is fully hidden behind PIMPL.
class RpcTransformer {
 public:
  explicit RpcTransformer(const RpcInfo& info, const RpcTransformerOptions& options = {}) noexcept;
  ~RpcTransformer();
  RpcTransformer(RpcTransformer&& other) noexcept;
  RpcTransformer& operator=(RpcTransformer&& other) noexcept;
  RpcTransformer(const RpcTransformer&) = delete;
  RpcTransformer& operator=(const RpcTransformer&) = delete;

  [[nodiscard]] bool IsValid() const noexcept;

  // Ground (lon, lat, alt) -> image (col, row). Altitude is required input.
  bool GroundToImage(const GroundPoint& ground, ImagePoint& out) const noexcept;

  // Image (col, row) at a known altitude -> ground (lon, lat).
  bool ImageToGround(const ImagePoint& image, double alt, GroundPoint& out) const noexcept;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace zrpc
