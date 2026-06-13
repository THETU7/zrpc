#include "zrpc/coord_transform.h"

#include <ogr_spatialref.h>
#include <ogr_srs_api.h>

#include <cstddef>
#include <utility>

#include "srs_internal.h"

namespace zrpc {

namespace {
constexpr auto kDeleter = &OGRCoordinateTransformation::DestroyCT;
}

struct CoordTransform::Impl {
  SpatialReference src;
  SpatialReference dst;
  std::unique_ptr<OGRCoordinateTransformation, void (*)(OGRCoordinateTransformation*)> ct{nullptr, kDeleter};
};

CoordTransform::CoordTransform() noexcept : impl_(std::make_unique<Impl>()) {}

CoordTransform::CoordTransform(SpatialReference src, SpatialReference dst) noexcept : impl_(std::make_unique<Impl>()) {
  impl_->src = std::move(src);
  impl_->dst = std::move(dst);
  const OGRSpatialReference* s = detail::SrsAccess::Srs(impl_->src);
  const OGRSpatialReference* t = detail::SrsAccess::Srs(impl_->dst);
  if (s != nullptr && t != nullptr) {
    impl_->ct.reset(OGRCreateCoordinateTransformation(s, t));
  }
}

CoordTransform::~CoordTransform() = default;
CoordTransform::CoordTransform(CoordTransform&&) noexcept = default;
CoordTransform& CoordTransform::operator=(CoordTransform&&) noexcept = default;

bool CoordTransform::IsValid() const noexcept { return impl_ != nullptr && impl_->ct != nullptr; }

bool CoordTransform::Transform(double& x, double& y) const noexcept {
  if (!IsValid()) {
    return false;
  }
  int ok = 0;
  if (impl_->ct->Transform(std::size_t{1}, &x, &y, nullptr, &ok) == 0) {
    return false;
  }
  return ok != 0;
}

bool CoordTransform::Transform(double& x, double& y, double& z) const noexcept {
  if (!IsValid()) {
    return false;
  }
  int ok = 0;
  if (impl_->ct->Transform(std::size_t{1}, &x, &y, &z, &ok) == 0) {
    return false;
  }
  return ok != 0;
}

bool CoordTransform::Transform(std::size_t n, double* x, double* y, double* z, int* pabSuccess) const noexcept {
  if (!IsValid() || n == 0 || x == nullptr || y == nullptr) {
    return false;
  }
  return impl_->ct->Transform(n, x, y, z, pabSuccess) != 0;
}

// Factories ---------------------------------------------------------------

CoordTransform MakeCoordTransform(KnownCrs src, KnownCrs dst) noexcept {
  return {MakeSpatialReference(src), MakeSpatialReference(dst)};
}

CoordTransform MakeCoordTransform(Epsg src, Epsg dst) noexcept {
  return {MakeSpatialReference(src), MakeSpatialReference(dst)};
}

CoordTransform MakeCoordTransform(std::string_view src, std::string_view dst) noexcept {
  return {MakeSpatialReference(src), MakeSpatialReference(dst)};
}

}  // namespace zrpc
