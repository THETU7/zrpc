#include "zrpc/heightmap.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

#include "zrpc/json.h"  // nlohmann adl hooks for Read/WriteHeightmapList

namespace zrpc {
namespace {

// True for NaN heights or the configured no-data sentinel.
bool IsValidHeight(float h, double no_data_value) noexcept {
  if (std::isnan(h)) {
    return false;
  }
  return std::fabs(static_cast<double>(h) - no_data_value) > 1e-3;
}

// Median of a mutable sequence (even-length averages the two middle values).
double Median(std::vector<double>& values) {
  if (values.empty()) {
    return 0.0;
  }
  const auto mid = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
  std::nth_element(values.begin(), mid, values.end());
  if (values.size() % 2 == 0) {
    const auto lower_max = std::max_element(values.begin(), mid);
    return (*lower_max + *mid) / 2.0;
  }
  return *mid;
}

// Median of one axis (0/1/2) across a set of 3D Eigen points.
double MedianComponent(const std::vector<Eigen::Vector3d>& points, Eigen::Index axis) {
  std::vector<double> values;
  values.reserve(points.size());
  for (const auto& point : points) {
    values.push_back(point[axis]);
  }
  return Median(values);
}

// Geographic bounding box taken from the RPC validity region.
struct GeoBBox {
  double min_lon = 0.0;
  double min_lat = 0.0;
  double max_lon = 0.0;
  double max_lat = 0.0;
};

GeoBBox BBoxFromRpc(const RpcInfo& rpc) noexcept {
  return GeoBBox{.min_lon = rpc.min_long, .min_lat = rpc.min_lat, .max_lon = rpc.max_long, .max_lat = rpc.max_lat};
}

bool BBoxesOverlap(const GeoBBox& a, const GeoBBox& b) noexcept {
  return a.min_lon <= b.max_lon && a.max_lon >= b.min_lon && a.min_lat <= b.max_lat && a.max_lat >= b.min_lat;
}

}  // namespace

std::vector<HeightmapEntry> ReadHeightmapList(const std::filesystem::path& json_path) {
  std::ifstream file(json_path);
  if (!file) {
    throw std::runtime_error("ReadHeightmapList: cannot open " + json_path.string());
  }
  nlohmann::json data;
  file >> data;
  return data.get<std::vector<HeightmapEntry>>();
}

void WriteHeightmapList(const std::filesystem::path& json_path, const std::vector<HeightmapEntry>& entries) {
  const nlohmann::json data = entries;
  std::ofstream file(json_path);
  if (!file) {
    throw std::runtime_error("WriteHeightmapList: cannot open " + json_path.string());
  }
  file << std::setw(2) << data << '\n';
}

void WriteFusedPointsPly(const std::filesystem::path& path, const std::vector<FusedPoint>& points) {
  std::ofstream file(path);
  if (!file) {
    throw std::runtime_error("WriteFusedPointsPly: cannot open " + path.string());
  }
  file << "ply\n"
       << "format ascii 1.0\n"
       << "element vertex " << points.size() << "\n"
       << "property float x\n"
       << "property float y\n"
       << "property float z\n"
       << "end_header\n";
  file << std::setprecision(10);
  for (const auto& point : points) {
    file << point.position.x() << ' ' << point.position.y() << ' ' << point.position.z() << '\n';
  }
}

struct HeightmapFusion::Impl {
  HeightmapFusionOptions options;
  // max_reproj_error_px squared; <=0 disables the round-trip reproj check.
  double max_squared_reproj_error = 0.0;
  std::vector<cv::Mat> heightmaps;   // CV_32FC1, indexed by entry
  std::vector<RpcTransformer> rpcs;  // indexed by entry
  std::vector<bool> valid;           // per-entry load/transform ok
  std::vector<std::vector<int>> overlapping;
  bool overall_valid = true;
};

HeightmapFusion::HeightmapFusion(HeightmapFusionOptions options, std::vector<HeightmapEntry> entries)
    : impl_(std::make_unique<Impl>()) {
  impl_->options = options;
  impl_->max_squared_reproj_error =
      options.max_reproj_error_px > 0.0 ? options.max_reproj_error_px * options.max_reproj_error_px : -1.0;
  const int n = static_cast<int>(entries.size());
  impl_->heightmaps.reserve(n);
  impl_->rpcs.reserve(n);
  impl_->valid.reserve(n);
  impl_->overlapping.resize(n);

  std::vector<GeoBBox> bboxes;
  bboxes.reserve(n);

  for (int i = 0; i < n; ++i) {
    const cv::Mat heightmap = cv::imread(entries[i].heightmap_path.string(), cv::IMREAD_UNCHANGED);
    const bool raster_ok = !heightmap.empty() && heightmap.depth() == CV_32F && heightmap.channels() == 1;
    impl_->heightmaps.push_back(heightmap);
    impl_->rpcs.emplace_back(entries[i].rpc);
    const bool rpc_ok = impl_->rpcs.back().IsValid();
    impl_->valid.push_back(raster_ok && rpc_ok);
    impl_->overall_valid = impl_->overall_valid && impl_->valid.back();
    bboxes.push_back(BBoxFromRpc(entries[i].rpc));
  }

  // Pre-filter overlapping views by geographic validity region. The actual
  // in-bounds projection test in Run() is the real gate; this only avoids
  // projecting into clearly disjoint footprints.
  for (int i = 0; i < n; ++i) {
    if (!impl_->valid[i]) {
      continue;
    }
    for (int j = 0; j < n; ++j) {
      if (i == j || !impl_->valid[j]) {
        continue;
      }
      if (BBoxesOverlap(bboxes[i], bboxes[j])) {
        impl_->overlapping[i].push_back(j);
      }
    }
  }
}

HeightmapFusion::~HeightmapFusion() = default;
HeightmapFusion::HeightmapFusion(HeightmapFusion&&) noexcept = default;
HeightmapFusion& HeightmapFusion::operator=(HeightmapFusion&&) noexcept = default;

bool HeightmapFusion::IsValid() const noexcept { return impl_ != nullptr && impl_->overall_valid; }

std::vector<FusedPoint> HeightmapFusion::Run() {
  std::vector<FusedPoint> fused;
  if (!IsValid()) {
    return fused;
  }

  const int n = static_cast<int>(impl_->heightmaps.size());
  std::vector<cv::Mat> fused_masks(n);
  for (int i = 0; i < n; ++i) {
    if (impl_->valid[i]) {
      fused_masks[i] = cv::Mat::zeros(impl_->heightmaps[i].rows, impl_->heightmaps[i].cols, CV_8U);
    }
  }

  for (int i = 0; i < n; ++i) {
    if (!impl_->valid[i]) {
      continue;
    }
    const cv::Mat& heightmap = impl_->heightmaps[i];
    const RpcTransformer& rpc = impl_->rpcs[i];
    cv::Mat& mask = fused_masks[i];
    const int rows = heightmap.rows;
    const int cols = heightmap.cols;

    for (int row = 0; row < rows; ++row) {
      for (int col = 0; col < cols; ++col) {
        if (mask.at<uint8_t>(row, col) > 0) {
          continue;
        }
        const float h1 = heightmap.at<float>(row, col);
        if (!IsValidHeight(h1, impl_->options.no_data_value)) {
          continue;
        }

        GroundPoint ref;
        if (!rpc.ImageToGround(ImagePoint(static_cast<double>(col), static_cast<double>(row)), h1, ref)) {
          continue;
        }

        std::vector<Eigen::Vector3d> contributors;
        std::unordered_set<int> visibility;
        contributors.push_back(ref);
        visibility.insert(i);

        for (const int j : impl_->overlapping[i]) {
          ImagePoint proj;
          if (!impl_->rpcs[j].GroundToImage(ref, proj)) {
            continue;
          }
          const int c2 = static_cast<int>(std::round(proj.x()));
          const int r2 = static_cast<int>(std::round(proj.y()));
          const cv::Mat& other = impl_->heightmaps[j];
          if (c2 < 0 || r2 < 0 || c2 >= other.cols || r2 >= other.rows) {
            continue;
          }
          cv::Mat& other_mask = fused_masks[j];
          if (other_mask.at<uint8_t>(r2, c2) > 0) {
            continue;
          }
          const float h2 = other.at<float>(r2, c2);
          if (!IsValidHeight(h2, impl_->options.no_data_value)) {
            continue;
          }
          if (std::fabs(static_cast<double>(h2) - ref.z()) > impl_->options.max_height_error_m) {
            continue;
          }

          GroundPoint agree;
          if (!impl_->rpcs[j].ImageToGround(ImagePoint(static_cast<double>(c2), static_cast<double>(r2)), h2, agree)) {
            continue;
          }

          // Round-trip reprojection: project the overlap's 3D estimate back into
          // the reference view; it must land within max_reproj_error_px of the
          // seed pixel. Catches geometric drift the height check misses.
          if (impl_->max_squared_reproj_error > 0.0) {
            ImagePoint back_proj;
            if (!rpc.GroundToImage(agree, back_proj)) {
              continue;
            }
            const double dcol = back_proj.x() - static_cast<double>(col);
            const double drow = back_proj.y() - static_cast<double>(row);
            if ((dcol * dcol) + (drow * drow) > impl_->max_squared_reproj_error) {
              continue;
            }
          }

          other_mask.at<uint8_t>(r2, c2) = 1;

          contributors.push_back(agree);
          visibility.insert(j);

          if (std::cmp_greater_equal(contributors.size(), static_cast<size_t>(impl_->options.max_num_pixels))) {
            break;
          }
        }

        mask.at<uint8_t>(row, col) = 1;

        if (std::cmp_greater_equal(contributors.size(), static_cast<size_t>(impl_->options.min_num_pixels))) {
          FusedPoint point;
          point.position = Eigen::Vector3d(MedianComponent(contributors, 0), MedianComponent(contributors, 1),
                                           MedianComponent(contributors, 2));
          point.visibility.assign(visibility.begin(), visibility.end());
          std::ranges::sort(point.visibility);
          fused.push_back(std::move(point));
        }
      }
    }
  }

  return fused;
}

}  // namespace zrpc
