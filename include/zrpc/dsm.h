#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "zrpc/heightmap.h"  // HeightmapEntry

namespace zrpc {

// Output grid specification for grid-space DSM fusion. The grid is north-up:
// the origin (top-left corner of the raster) sits at (min_x, max_y) and row
// index increases downward. pixel_size_x/_y must be positive.
struct OutputGrid {
  // CRS definition accepted by MakeSpatialReference: WKT, "EPSG:nnnn", or a
  // PROJ string. Source heightmaps localize to WGS84 lon/lat via their RPC and
  // are transformed into this CRS before binning.
  std::string crs;
  double min_x = 0.0;
  double max_x = 0.0;
  double min_y = 0.0;
  double max_y = 0.0;
  double pixel_size_x = 0.0;  // > 0; output CRS units per column (meters for projected)
  double pixel_size_y = 0.0;  // > 0; output CRS units per row
};

struct DsmFusionOptions {
  // Index of the reference source others are aligned to (vertical bias only).
  // -1 = auto-select: smallest err_bias, tie-break by most projected cells.
  int reference_index = -1;
  // Minimum sources contributing to a cell for it to be emitted (else no_data).
  int min_contributors = 1;
  // Per-cell outlier gate: contributors farther than this many MADs from the
  // cell median are dropped (only applied with >= 3 contributors). 0 disables.
  double outlier_mad_threshold = 3.0;
  // If true, DsmGrid::variance is filled with the inverse-information variance
  // 1/sum(weights) per cell (the precision-weighted posterior under Gaussian
  // errors); not the sample scatter.
  bool compute_variance = false;
  // Sentinel written to DsmGrid::height where no contributor met min_contributors.
  double no_data_value = -9999.0;
};

// Fused DSM as a row-major raster. origin_* and pixel_size_* mirror OutputGrid
// so the result is self-describing (north-up, origin at (min_x, max_y)). height
// is rows*cols; cells with count == 0 carry no_data and are authoritative
// "no data" (height is never NaN).
struct DsmGrid {
  std::vector<float> height;         // rows*cols; no_data where count == 0
  std::vector<std::uint8_t> count;   // rows*cols; contributors per cell
  std::vector<float> variance;       // rows*cols; empty unless compute_variance
  int rows = 0;
  int cols = 0;
  double origin_x = 0.0;       // == OutputGrid::min_x (top-left corner)
  double origin_y = 0.0;       // == OutputGrid::max_y (top-left corner)
  double pixel_size_x = 0.0;
  double pixel_size_y = 0.0;
  std::string crs;
  double no_data = -9999.0;
};

// Grid-space DSM fusion (the Facciolo et al. 2017 projection-and-merge strategy,
// scoped to vertical-bias alignment and single-mode weighted-mean fusion).
//
// Each source heightmap is forward-projected -- pixel (col,row) at its stored
// height -> a 3D ground point via the RPC -> the output CRS -> binned into the
// nearest output cell (max per cell per source). Non-reference sources are
// vertically aligned to the reference by the median of their per-cell height
// differences. Each output cell is then the inverse-variance weighted mean of
// the contributing (bias-corrected) source heights, weights from each RPC's
// err_bias/err_rand (equal weights when those are unset).
//
// Planar pointing error is NOT corrected (assumes inputs are roughly co-registered
// in plan, e.g. small ROI or prior bundle adjustment). Single-threaded.
// OpenCV (raster I/O) and GDAL (RPC + CRS transform) are hidden behind PIMPL.
class DsmFusion {
 public:
  DsmFusion(OutputGrid grid, DsmFusionOptions options, std::vector<HeightmapEntry> entries);
  ~DsmFusion();
  DsmFusion(DsmFusion&&) noexcept;
  DsmFusion& operator=(DsmFusion&&) noexcept;
  DsmFusion(const DsmFusion&) = delete;
  DsmFusion& operator=(const DsmFusion&) = delete;

  // False if the output CRS/extent is invalid or no source loaded successfully.
  [[nodiscard]] bool IsValid() const noexcept;

  // Runs fusion; returns an empty DsmGrid (rows == 0) if !IsValid(). Otherwise
  // a rows*cols raster with the fused heights and per-cell contributor counts.
  DsmGrid Run();

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace zrpc
