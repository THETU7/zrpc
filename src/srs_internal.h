#pragma once

#include <ogr_spatialref.h>

#include "zrpc/crs.h"

namespace zrpc::detail {

// Internal bridge giving sibling translation units const access to the OGR
// handle owned by a SpatialReference. Defined in crs.cpp; SpatialReference
// friends this class so the public header never names an OGR type.
class SrsAccess {
 public:
  static const OGRSpatialReference* Srs(const SpatialReference& srs) noexcept;
};

}  // namespace zrpc::detail
