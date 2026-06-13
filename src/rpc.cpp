#include "zrpc/rpc.h"

#include <cpl_string.h>
#include <gdal.h>
#include <gdal_alg.h>

#include <algorithm>
#include <cmath>
#include <ranges>
#include <string>

namespace zrpc {
namespace {

using Handle = std::unique_ptr<void, void (*)(void*)>;
using CslPtr = std::unique_ptr<char*, void (*)(char**)>;

constexpr auto kRpcDeleter = &GDALDestroyRPCTransformer;
constexpr auto kCslDeleter = &CSLDestroy;

// The transformer is created with bReversed = FALSE, so GDAL's native
// (bDstToSrc = FALSE) direction maps image -> ground. We drive direction
// per-call: bDstToSrc = TRUE for ground -> image.
constexpr int kBReversedFalse = 0;
constexpr int kGroundToImage = 1;  // bDstToSrc = TRUE
constexpr int kImageToGround = 0;  // bDstToSrc = FALSE

GDALRPCInfo ToGdal(const RpcInfo& info) {
  GDALRPCInfo raw{};
  raw.dfLINE_OFF = info.line_off;
  raw.dfSAMP_OFF = info.samp_off;
  raw.dfLAT_OFF = info.lat_off;
  raw.dfLONG_OFF = info.long_off;
  raw.dfHEIGHT_OFF = info.height_off;
  raw.dfLINE_SCALE = info.line_scale;
  raw.dfSAMP_SCALE = info.samp_scale;
  raw.dfLAT_SCALE = info.lat_scale;
  raw.dfLONG_SCALE = info.long_scale;
  raw.dfHEIGHT_SCALE = info.height_scale;
  std::ranges::copy(info.line_num_coef, raw.adfLINE_NUM_COEFF);
  std::ranges::copy(info.line_den_coef, raw.adfLINE_DEN_COEFF);
  std::ranges::copy(info.samp_num_coef, raw.adfSAMP_NUM_COEFF);
  std::ranges::copy(info.samp_den_coef, raw.adfSAMP_DEN_COEFF);
  raw.dfMIN_LONG = info.min_long;
  raw.dfMIN_LAT = info.min_lat;
  raw.dfMAX_LONG = info.max_long;
  raw.dfMAX_LAT = info.max_lat;
  raw.dfERR_BIAS = info.err_bias;
  raw.dfERR_RAND = info.err_rand;
  return raw;
}

CslPtr BuildOptionsCsl(const RpcTransformerOptions& opts) {
  char** csl = nullptr;
  if (std::isfinite(opts.fixed_height_m)) {
    csl = CSLSetNameValue(csl, "RPC_HEIGHT", std::to_string(opts.fixed_height_m).c_str());
  }
  for (const auto& [key, value] : opts.extra_options) {
    csl = CSLSetNameValue(csl, key.c_str(), value.c_str());
  }
  return {csl, kCslDeleter};
}

bool DoTransform(void* handle, int b_dst_to_src, double& x, double& y, double& z) noexcept {
  if (handle == nullptr) {
    return false;
  }
  int ok = 0;
  const int rc = GDALRPCTransform(handle, b_dst_to_src, 1, &x, &y, &z, &ok);
  return rc != 0 && ok != 0;
}

}  // namespace

struct RpcTransformer::Impl {
  Handle handle{nullptr, kRpcDeleter};
};

RpcTransformer::RpcTransformer(const RpcInfo& info, const RpcTransformerOptions& options) noexcept
    : impl_(std::make_unique<Impl>()) {
  GDALRPCInfo raw = ToGdal(info);
  const CslPtr csl = BuildOptionsCsl(options);
  void* h = GDALCreateRPCTransformer(&raw, kBReversedFalse, options.pix_err_threshold, csl.get());
  impl_->handle.reset(h);
}

RpcTransformer::~RpcTransformer() = default;
RpcTransformer::RpcTransformer(RpcTransformer&&) noexcept = default;
RpcTransformer& RpcTransformer::operator=(RpcTransformer&&) noexcept = default;

bool RpcTransformer::IsValid() const noexcept { return impl_ != nullptr && impl_->handle != nullptr; }

bool RpcTransformer::GroundToImage(const GroundPoint& ground, ImagePoint& out) const noexcept {
  if (!IsValid()) {
    return false;
  }
  double x = ground.lon;
  double y = ground.lat;
  double z = ground.alt;
  if (!DoTransform(impl_->handle.get(), kGroundToImage, x, y, z)) {
    return false;
  }
  out.col = x;
  out.row = y;
  return true;
}

bool RpcTransformer::ImageToGround(const ImagePoint& image, double alt, GroundPoint& out) const noexcept {
  if (!IsValid()) {
    return false;
  }
  double x = image.col;
  double y = image.row;
  double z = alt;
  if (!DoTransform(impl_->handle.get(), kImageToGround, x, y, z)) {
    return false;
  }
  out.lon = x;
  out.lat = y;
  out.alt = z;
  return true;
}

}  // namespace zrpc
