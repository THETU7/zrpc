#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace zrpc {

namespace detail {
class SrsAccess;
}

// Common, well-known coordinate reference systems. Each member carries its
// EPSG code as the enum value so callers resolve a CRS by name instead of
// typing (and mis-typing) a numeric code.
enum class KnownCrs : std::uint16_t {
  kWgs84LonLat = 4326,     // WGS 84 geographic (lon/lat)
  kWgs84Ecef = 4978,       // WGS 84 geocentric (ECEF XYZ)
  kWebMercator = 3857,     // Pseudo-Mercator (web map tiles)
  kCgcs2000LonLat = 4490,  // CGCS2000 geographic (Chinese satellite metadata)
};

// Strong type for an EPSG code. Construction is explicit so a bare int cannot
// silently flow into SRS factories (guards against 4326/4290-style typos).
class Epsg {
 public:
  constexpr explicit Epsg(int code) noexcept : code_(code) {}
  [[nodiscard]] constexpr int Value() const noexcept { return code_; }

 private:
  int code_;
};

constexpr bool operator==(Epsg a, Epsg b) noexcept { return a.Value() == b.Value(); }
constexpr bool operator!=(Epsg a, Epsg b) noexcept { return !(a == b); }

// Builds the EPSG code for a WGS 84 / UTM zone (north -> EPSG 326zz,
// south -> EPSG 327zz). `zone` should be in [1, 60]; out-of-range values still
// produce a well-formed Epsg that simply fails to resolve in the factory.
constexpr Epsg MakeUtmCrs(int zone, bool northern) noexcept { return Epsg{(northern ? 32600 : 32700) + zone}; }

class SpatialReference;

// Unified SRS factory. All overloads funnel through one internal construction
// path and apply a consistent (traditional GIS: x=lon, y=lat) axis order. The
// `string_view` overload accepts WKT, PROJ strings, and "EPSG:nnnn". Returns an
// invalid object on failure (never throws).
SpatialReference MakeSpatialReference(KnownCrs crs) noexcept;
SpatialReference MakeSpatialReference(Epsg epsg) noexcept;
SpatialReference MakeSpatialReference(std::string_view definition) noexcept;

// Owning, opaque spatial reference. GDAL is an implementation detail: the
// underlying OGRSpatialReference is hidden behind PIMPL.
class SpatialReference {
 public:
  SpatialReference() noexcept;
  ~SpatialReference();
  SpatialReference(SpatialReference&& other) noexcept;
  SpatialReference& operator=(SpatialReference&& other) noexcept;
  SpatialReference(const SpatialReference&) = delete;
  SpatialReference& operator=(const SpatialReference&) = delete;

  [[nodiscard]] bool IsValid() const noexcept;

  // The EPSG authority code recorded on this SRS, if any.
  [[nodiscard]] std::optional<int> EpsgCode() const noexcept;

  // Serializes the definition as WKT; empty string if invalid.
  [[nodiscard]] std::string ToWkt() const;

 private:
  friend SpatialReference MakeSpatialReference(KnownCrs) noexcept;
  friend SpatialReference MakeSpatialReference(Epsg) noexcept;
  friend SpatialReference MakeSpatialReference(std::string_view) noexcept;
  friend class detail::SrsAccess;

  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace zrpc
