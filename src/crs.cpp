#include "zrpc/crs.h"

#include <ogr_spatialref.h>
#include <ogr_srs_api.h>

#include <optional>
#include <string>
#include <string_view>

#include "srs_internal.h"

namespace zrpc {
namespace {

using SrsPtr = std::unique_ptr<OGRSpatialReference, void (*)(OGRSpatialReference*)>;

constexpr auto kDeleter = &OGRSpatialReference::DestroySpatialReference;

// The single EPSG construction path. Returns a null-managed pointer on failure.
SrsPtr BuildFromEpsg(int code) {
  SrsPtr srs(new OGRSpatialReference(), kDeleter);
  if (srs->importFromEPSG(code) != OGRERR_NONE) {
    return {nullptr, kDeleter};
  }
  srs->SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
  return srs;
}

// The single definition-string construction path (WKT, PROJ, "EPSG:nnnn").
SrsPtr BuildFromDefinition(std::string_view definition) {
  SrsPtr srs(new OGRSpatialReference(), kDeleter);
  const std::string text(definition);
  if (srs->SetFromUserInput(text.c_str()) != OGRERR_NONE) {
    return {nullptr, kDeleter};
  }
  srs->SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
  return srs;
}

}  // namespace

struct SpatialReference::Impl {
  SrsPtr srs{nullptr, kDeleter};
};

SpatialReference::SpatialReference() noexcept : impl_(std::make_unique<Impl>()) {}

SpatialReference::~SpatialReference() = default;
SpatialReference::SpatialReference(SpatialReference&&) noexcept = default;
SpatialReference& SpatialReference::operator=(SpatialReference&&) noexcept = default;

bool SpatialReference::IsValid() const noexcept { return impl_ != nullptr && impl_->srs != nullptr; }

std::optional<int> SpatialReference::EpsgCode() const noexcept {
  if (!IsValid()) {
    return std::nullopt;
  }
  const char* code = impl_->srs->GetAuthorityCode(nullptr);
  if (code == nullptr || *code == '\0') {
    return std::nullopt;
  }
  try {
    return std::stoi(code);
  } catch (...) {
    return std::nullopt;
  }
}

std::string SpatialReference::ToWkt() const {
  if (!IsValid()) {
    return {};
  }
  return impl_->srs->exportToWkt();
}

SpatialReference MakeSpatialReference(KnownCrs crs) noexcept {
  return MakeSpatialReference(Epsg{static_cast<int>(crs)});
}

SpatialReference MakeSpatialReference(Epsg epsg) noexcept {
  SpatialReference s;
  s.impl_->srs = BuildFromEpsg(epsg.Value());
  return s;
}

SpatialReference MakeSpatialReference(std::string_view definition) noexcept {
  SpatialReference s;
  s.impl_->srs = BuildFromDefinition(definition);
  return s;
}

namespace detail {

const OGRSpatialReference* SrsAccess::Srs(const SpatialReference& s) noexcept {
  return (s.impl_ != nullptr && s.impl_->srs != nullptr) ? s.impl_->srs.get() : nullptr;
}

}  // namespace detail

}  // namespace zrpc
