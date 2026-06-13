#pragma once

// nlohmann/json serialization for zrpc value types. Keep this header separate
// from rpc.h so the (otherwise dependency-free) RPC headers do not pull in
// nlohmann: consumers that want JSON include zrpc/json.h, everyone else pays
// nothing. nlohmann is therefore a PUBLIC dependency of this header only.

#include <nlohmann/json.hpp>

#include "zrpc/heightmap.h"
#include "zrpc/rpc.h"

namespace zrpc {

// RpcInfo <-> JSON. Scalar fields are read strictly via j.at(...) so a
// malformed RPC fails loudly at load time rather than producing a silently
// degenerate transform; the four 20-element coefficient arrays serialize as
// JSON arrays.
inline void to_json(nlohmann::json& j, const RpcInfo& info) {
  j = nlohmann::json{
      {"line_off", info.line_off},
      {"samp_off", info.samp_off},
      {"line_scale", info.line_scale},
      {"samp_scale", info.samp_scale},
      {"lat_off", info.lat_off},
      {"long_off", info.long_off},
      {"height_off", info.height_off},
      {"lat_scale", info.lat_scale},
      {"long_scale", info.long_scale},
      {"height_scale", info.height_scale},
      {"line_num_coef", info.line_num_coef},
      {"line_den_coef", info.line_den_coef},
      {"samp_num_coef", info.samp_num_coef},
      {"samp_den_coef", info.samp_den_coef},
      {"min_long", info.min_long},
      {"min_lat", info.min_lat},
      {"max_long", info.max_long},
      {"max_lat", info.max_lat},
      {"err_bias", info.err_bias},
      {"err_rand", info.err_rand},
  };
}

inline void from_json(const nlohmann::json& j, RpcInfo& info) {
  j.at("line_off").get_to(info.line_off);
  j.at("samp_off").get_to(info.samp_off);
  j.at("line_scale").get_to(info.line_scale);
  j.at("samp_scale").get_to(info.samp_scale);
  j.at("lat_off").get_to(info.lat_off);
  j.at("long_off").get_to(info.long_off);
  j.at("height_off").get_to(info.height_off);
  j.at("lat_scale").get_to(info.lat_scale);
  j.at("long_scale").get_to(info.long_scale);
  j.at("height_scale").get_to(info.height_scale);
  info.line_num_coef = j.at("line_num_coef").get<std::array<double, kRpcCoeffCount>>();
  info.line_den_coef = j.at("line_den_coef").get<std::array<double, kRpcCoeffCount>>();
  info.samp_num_coef = j.at("samp_num_coef").get<std::array<double, kRpcCoeffCount>>();
  info.samp_den_coef = j.at("samp_den_coef").get<std::array<double, kRpcCoeffCount>>();
  j.at("min_long").get_to(info.min_long);
  j.at("min_lat").get_to(info.min_lat);
  j.at("max_long").get_to(info.max_long);
  j.at("max_lat").get_to(info.max_lat);
  j.at("err_bias").get_to(info.err_bias);
  j.at("err_rand").get_to(info.err_rand);
}

// HeightmapEntry <-> JSON, shaped as {"path": "...", "rpc": {...}}.
inline void to_json(nlohmann::json& j, const HeightmapEntry& entry) {
  j = nlohmann::json{
      {"path", entry.heightmap_path.string()},
      {"rpc", entry.rpc},
  };
}

inline void from_json(const nlohmann::json& j, HeightmapEntry& entry) {
  entry.heightmap_path = j.at("path").get<std::string>();
  entry.rpc = j.at("rpc").get<RpcInfo>();
}

}  // namespace zrpc
