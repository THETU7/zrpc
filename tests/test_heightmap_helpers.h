#pragma once

// Shared synthetic-data helpers for the heightmap and DSM tests, extracted so
// both test TUs construct affine RPCs and float32 rasters the same way.

#include <filesystem>
#include <vector>

#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>

#include <gtest/gtest.h>

#include "zrpc/rpc.h"

namespace zrpc::test {

// An exactly affine RPC (see tests/test_rpc.cpp), parametrized by image offset
// so two different views of the same ground can be constructed:
//   col = lon + samp_off + 1.5   (the 1.5 is GDAL's pixel-center convention)
//   row = lat + line_off + 1.5
// Altitude passes through unchanged, so ImageToGround(col, row, alt) yields the
// ground point (lon, lat, alt) directly -- ideal for closed-form fusion tests.
inline RpcInfo MakeAffineInfo(double samp_off, double line_off) {
  RpcInfo info;
  info.line_off = line_off;
  info.samp_off = samp_off;
  info.line_scale = 1.0;
  info.samp_scale = 1.0;
  info.lat_off = 0.0;
  info.long_off = 0.0;
  info.height_off = 0.0;
  info.lat_scale = 1.0;
  info.long_scale = 1.0;
  info.height_scale = 1.0;
  info.line_num_coef[0] = 1.0;  // constant
  info.line_num_coef[2] = 1.0;  // P (lat) term -> line_num = 1 + lat
  info.line_den_coef[0] = 1.0;
  info.samp_num_coef[0] = 1.0;  // constant
  info.samp_num_coef[1] = 1.0;  // L (lon) term -> samp_num = 1 + lon
  info.samp_den_coef[0] = 1.0;
  return info;
}

// Write a flat float32 TIFF filled with `height` and return its path.
inline std::filesystem::path WriteFlatHeightmap(const std::filesystem::path& path, float height) {
  const cv::Mat raster(12, 12, CV_32FC1, cv::Scalar(height));
  EXPECT_TRUE(cv::imwrite(path.string(), raster));
  return path;
}

// Write an arbitrary float32 TIFF from a row-major value vector (length must be
// rows*cols). Used to build non-flat heightmaps (e.g. one cell perturbed) for
// weighting and outlier-gate tests.
inline std::filesystem::path WriteHeightmap(const std::filesystem::path& path, int rows, int cols,
                                            const std::vector<float>& values) {
  EXPECT_EQ(static_cast<std::size_t>(rows) * cols, values.size());
  cv::Mat raster(rows, cols, CV_32FC1);
  auto* dst = raster.ptr<float>(0);
  for (const float v : values) {
    *dst++ = v;
  }
  EXPECT_TRUE(cv::imwrite(path.string(), raster));
  return path;
}

}  // namespace zrpc::test
