// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024 Wouter Deconinck

#pragma once

#include <string>
#include <variant>
#include <vector>

namespace eicrecon {

struct CylinderSurfaceConfig {
  std::string id;
  std::variant<std::string, double> rmin;
  std::variant<std::string, double> zmin;
  std::variant<std::string, double> zmax;
};

struct DiscSurfaceConfig {
  std::string id;
  std::variant<std::string, double> zmin;
  std::variant<std::string, double> rmin;
  std::variant<std::string, double> rmax;
};

using SurfaceConfig = std::variant<CylinderSurfaceConfig, DiscSurfaceConfig>;

struct TrackPropagationConfig {
  std::vector<SurfaceConfig> target_surfaces{};
};

} // namespace eicrecon
