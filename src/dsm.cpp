#include "zrpc/dsm.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>

#include "raster_util.h"  // detail::IsValidHeight, detail::Median
#include "zrpc/coord_transform.h"

namespace zrpc {

namespace {

// Sanity ceiling on output raster size (cells) to refuse a pathological spec.
constexpr std::int64_t kMaxCells = 200'000'000;  // ~800 MB for one float band

// Weight for a source given its RPC error estimates. err_bias/err_rand default
// to 0 -> equal weight (1.0) so the default-constructed RPCs used in tests do
// not divide by zero.
double SourceWeight(const RpcInfo& rpc) {
  const double denom = (rpc.err_bias * rpc.err_bias) + (rpc.err_rand * rpc.err_rand);
  return denom > 1e-12 ? 1.0 / denom : 1.0;
}

}  // namespace

struct DsmFusion::Impl {
  OutputGrid grid;
  DsmFusionOptions options;
  std::vector<cv::Mat> heightmaps;   // CV_32FC1, indexed by entry
  std::vector<RpcTransformer> rpcs;  // indexed by entry
  std::vector<RpcInfo> rpc_infos;    // for err_bias/err_rand
  std::vector<bool> valid;           // per-entry load ok
  CoordTransform to_output;          // WGS84 (lon/lat) -> grid.crs
  int rows = 0;
  int cols = 0;
  bool geometry_ok = false;
  bool any_valid_source = false;
};

DsmFusion::DsmFusion(OutputGrid grid, DsmFusionOptions options, std::vector<HeightmapEntry> entries)
    : impl_(std::make_unique<Impl>()) {
  impl_->grid = std::move(grid);
  impl_->options = options;

  // Grid geometry (north-up: origin at (min_x, max_y), px/py > 0).
  const auto& g = impl_->grid;
  const bool extent_ok = g.max_x > g.min_x && g.max_y > g.min_y && g.pixel_size_x > 0.0 && g.pixel_size_y > 0.0;
  if (extent_ok) {
    impl_->cols = static_cast<int>(std::round((g.max_x - g.min_x) / g.pixel_size_x));
    impl_->rows = static_cast<int>(std::round((g.max_y - g.min_y) / g.pixel_size_y));
  }
  const std::int64_t cells = static_cast<std::int64_t>(impl_->rows) * impl_->cols;
  impl_->geometry_ok = extent_ok && impl_->rows > 0 && impl_->cols > 0 && cells <= kMaxCells;
  if (!impl_->geometry_ok) {
    impl_->rows = 0;
    impl_->cols = 0;
  }

  // Coord transform WGS84 (lon/lat) -> output CRS. Invalid CRS -> !IsValid().
  impl_->to_output = MakeCoordTransform(std::string_view{"EPSG:4326"}, g.crs);

  // Load sources. Unlike HeightmapFusion, a single bad source does not sink
  // the whole fusion -- IsValid() only requires geometry + CRS + >= 1 good source.
  const int n = static_cast<int>(entries.size());
  impl_->heightmaps.reserve(n);
  impl_->rpcs.reserve(n);
  impl_->rpc_infos.reserve(n);
  impl_->valid.reserve(n);
  for (int i = 0; i < n; ++i) {
    const cv::Mat heightmap = cv::imread(entries[i].heightmap_path.string(), cv::IMREAD_UNCHANGED);
    const bool raster_ok = !heightmap.empty() && heightmap.depth() == CV_32F && heightmap.channels() == 1;
    impl_->heightmaps.push_back(heightmap);
    impl_->rpcs.emplace_back(entries[i].rpc);
    impl_->rpc_infos.push_back(entries[i].rpc);
    const bool rpc_ok = impl_->rpcs.back().IsValid();
    impl_->valid.push_back(raster_ok && rpc_ok);
    impl_->any_valid_source = impl_->any_valid_source || impl_->valid.back();
  }
}

DsmFusion::~DsmFusion() = default;
DsmFusion::DsmFusion(DsmFusion&&) noexcept = default;
DsmFusion& DsmFusion::operator=(DsmFusion&&) noexcept = default;

bool DsmFusion::IsValid() const noexcept {
  return impl_ != nullptr && impl_->geometry_ok && impl_->to_output.IsValid() && impl_->any_valid_source;
}

DsmGrid DsmFusion::Run() {
  DsmGrid result;
  if (!IsValid()) {
    return result;  // rows == 0, cols == 0
  }

  const int rows = impl_->rows;
  const int cols = impl_->cols;
  const std::size_t n_cells = static_cast<std::size_t>(rows) * cols;
  const int n = static_cast<int>(impl_->heightmaps.size());
  const double no_data = impl_->options.no_data_value;

  result.rows = rows;
  result.cols = cols;
  result.origin_x = impl_->grid.min_x;
  result.origin_y = impl_->grid.max_y;
  result.pixel_size_x = impl_->grid.pixel_size_x;
  result.pixel_size_y = impl_->grid.pixel_size_y;
  result.crs = impl_->grid.crs;
  result.no_data = no_data;
  result.height.assign(n_cells, static_cast<float>(no_data));
  result.count.assign(n_cells, 0);
  if (impl_->options.compute_variance) {
    result.variance.assign(n_cells, 0.0F);
  }

  const double min_x = impl_->grid.min_x;
  const double max_y = impl_->grid.max_y;
  const double px = impl_->grid.pixel_size_x;
  const double py = impl_->grid.pixel_size_y;

  // ---- Phase 1: forward-project each source into a per-cell-max grid D_p. ----
  // source_grids[p] is sized only for valid p; stays empty otherwise.
  std::vector<std::vector<float>> source_grids(n);
  std::vector<std::int64_t> source_cell_counts(n, 0);

  for (int p = 0; p < n; ++p) {
    if (!impl_->valid[p]) {
      continue;
    }
    const cv::Mat& heightmap = impl_->heightmaps[p];
    const RpcTransformer& rpc = impl_->rpcs[p];

    // Gather valid pixels, localizing each to lon/lat via the RPC. The stored
    // height passes through to the ground point's z (the terrain altitude);
    // we keep it separately in `heights` since the batch CRS transform may
    // perturb z for CRSs with a vertical component.
    std::vector<double> xs;   // lon -> transformed to output-CRS x
    std::vector<double> ys;   // lat -> transformed to output-CRS y
    std::vector<double> zs;   // dummy z buffer for the batch transform
    std::vector<double> heights;
    const std::size_t reserve = static_cast<std::size_t>(heightmap.rows) * heightmap.cols;
    xs.reserve(reserve);
    ys.reserve(reserve);
    zs.reserve(reserve);
    heights.reserve(reserve);
    for (int row = 0; row < heightmap.rows; ++row) {
      for (int col = 0; col < heightmap.cols; ++col) {
        const float h = heightmap.at<float>(row, col);
        if (!detail::IsValidHeight(h, no_data)) {
          continue;
        }
        GroundPoint gp;
        if (!rpc.ImageToGround(ImagePoint(static_cast<double>(col), static_cast<double>(row)),
                               static_cast<double>(h), gp)) {
          continue;
        }
        if (!std::isfinite(gp.x()) || !std::isfinite(gp.y())) {
          continue;
        }
        xs.push_back(gp.x());
        ys.push_back(gp.y());
        zs.push_back(0.0);
        heights.push_back(static_cast<double>(h));
      }
    }

    auto& D_p = source_grids[p];
    D_p.assign(n_cells, static_cast<float>(no_data));
    if (xs.empty()) {
      continue;
    }

    // Batch lon/lat -> output CRS. The boolean return only signals "no fatal
    // error"; per-point success is in `ok`, so check each entry.
    std::vector<int> ok(xs.size(), 0);
    impl_->to_output.Transform(xs.size(), xs.data(), ys.data(), zs.data(), ok.data());

    std::int64_t filled = 0;
    for (std::size_t i = 0; i < xs.size(); ++i) {
      if (ok[i] == 0) {
        continue;
      }
      const double x = xs[i];
      const double y = ys[i];
      if (!std::isfinite(x) || !std::isfinite(y)) {
        continue;
      }
      const int c = static_cast<int>(std::floor((x - min_x) / px));
      const int r = static_cast<int>(std::floor((max_y - y) / py));
      if (c < 0 || r < 0 || c >= cols || r >= rows) {
        continue;
      }
      const std::size_t cell = (static_cast<std::size_t>(r) * cols) + c;
      const double h = heights[i];
      if (!detail::IsValidHeight(D_p[cell], no_data)) {
        D_p[cell] = static_cast<float>(h);
        ++filled;
      } else if (h > D_p[cell]) {
        D_p[cell] = static_cast<float>(h);
      }
    }
    source_cell_counts[p] = filled;
  }

  // ---- Phase 2: reference selection. ----
  int ref = impl_->options.reference_index;
  if (ref < 0 || ref >= n || !impl_->valid[ref] || source_grids[ref].empty()) {
    ref = -1;
    double best_err = std::numeric_limits<double>::infinity();
    std::int64_t best_cells = -1;
    for (int p = 0; p < n; ++p) {
      if (!impl_->valid[p] || source_cell_counts[p] <= 0) {
        continue;
      }
      const double err = impl_->rpc_infos[p].err_bias;
      if (err < best_err || (err == best_err && source_cell_counts[p] > best_cells)) {
        best_err = err;
        best_cells = source_cell_counts[p];
        ref = p;
      }
    }
  }
  if (ref < 0) {
    return result;  // nothing projected into the grid
  }

  // ---- Phase 3: vertical bias correction (median dz over overlap). ----
  std::vector<double> dz(n, 0.0);
  const std::vector<float>& D_ref = source_grids[ref];
  for (int p = 0; p < n; ++p) {
    if (p == ref || source_grids[p].empty()) {
      continue;
    }
    const std::vector<float>& D_p = source_grids[p];
    std::vector<double> diffs;
    diffs.reserve(static_cast<std::size_t>(source_cell_counts[p]));
    for (std::size_t c = 0; c < n_cells; ++c) {
      if (detail::IsValidHeight(D_p[c], no_data) && detail::IsValidHeight(D_ref[c], no_data)) {
        diffs.push_back(static_cast<double>(D_p[c]) - static_cast<double>(D_ref[c]));
      }
    }
    if (!diffs.empty()) {
      dz[p] = detail::Median(diffs);
    }
  }
  for (int p = 0; p < n; ++p) {
    if (p == ref || source_grids[p].empty() || dz[p] == 0.0) {
      continue;
    }
    std::vector<float>& D_p = source_grids[p];
    for (std::size_t c = 0; c < n_cells; ++c) {
      if (detail::IsValidHeight(D_p[c], no_data)) {
        D_p[c] = static_cast<float>(static_cast<double>(D_p[c]) - dz[p]);
      }
    }
  }

  // ---- Phase 4: per-cell single-mode weighted mean fusion. ----
  const auto min_contrib = static_cast<std::size_t>(impl_->options.min_contributors);
  const double mad_k = impl_->options.outlier_mad_threshold;
  for (std::size_t c = 0; c < n_cells; ++c) {
    std::vector<double> hs_cell;
    std::vector<double> ws_cell;
    for (int p = 0; p < n; ++p) {
      if (source_grids[p].empty()) {
        continue;
      }
      const float hp = source_grids[p][c];
      if (!detail::IsValidHeight(hp, no_data)) {
        continue;
      }
      hs_cell.push_back(static_cast<double>(hp));
      ws_cell.push_back(SourceWeight(impl_->rpc_infos[p]));
    }
    if (hs_cell.size() < min_contrib) {
      continue;  // leaves height[c] = no_data, count[c] = 0
    }

    // Optional MAD outlier gate (needs >= 3 contributors to be meaningful).
    if (mad_k > 0.0 && hs_cell.size() >= 3) {
      std::vector<double> sorted = hs_cell;
      const double med = detail::Median(sorted);
      std::vector<double> absdev;
      absdev.reserve(hs_cell.size());
      for (const double v : hs_cell) {
        absdev.push_back(std::fabs(v - med));
      }
      const double mad = detail::Median(absdev);
      if (mad > 0.0) {
        std::vector<double> kh;
        std::vector<double> kw;
        for (std::size_t i = 0; i < hs_cell.size(); ++i) {
          if (std::fabs(hs_cell[i] - med) <= mad_k * mad) {
            kh.push_back(hs_cell[i]);
            kw.push_back(ws_cell[i]);
          }
        }
        // Only apply the gate if it does not drop below min_contributors.
        if (kh.size() >= min_contrib) {
          hs_cell.swap(kh);
          ws_cell.swap(kw);
        }
      }
    }

    double sw = 0.0;
    double swh = 0.0;
    for (std::size_t i = 0; i < hs_cell.size(); ++i) {
      sw += ws_cell[i];
      swh += ws_cell[i] * hs_cell[i];
    }
    result.height[c] = static_cast<float>(swh / sw);
    result.count[c] = static_cast<std::uint8_t>(hs_cell.size());
    if (impl_->options.compute_variance) {
      result.variance[c] = static_cast<float>(1.0 / sw);
    }
  }

  return result;
}

}  // namespace zrpc
