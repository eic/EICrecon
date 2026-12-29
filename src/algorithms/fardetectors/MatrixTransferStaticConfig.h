// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2023 - 2025, Simon Gardner, Dmitry Kalinkin

#pragma once

#include <string>
#include <vector>

namespace eicrecon {

struct MatrixConfig {
  // Defaults here are for RPOTS
  double nomMomentum;
  std::vector<std::vector<double>> aX;
  std::vector<std::vector<double>> aY;
  double local_x_offset;
  double local_y_offset;
  double local_x_slope_offset;
  double local_y_slope_offset;
};

struct MatrixTransferStaticConfig {

  float partMass{0.938272};
  float partCharge{1};
  long long partPDG{2212};

  double crossingAngle{0.025};

  std::vector<MatrixConfig> matrix_configs;

  // Hits used for the reconstruction are selected by the detector
  // (system field) and the layer field of their cellID
  std::string hit1detector{""};
  int hit1layer{0};
  std::string hit2detector{""};
  int hit2layer{0};

  std::string readout{""};

  bool requireBeamProton{true};
  bool requireMatchingMatrix{true};
};

} // namespace eicrecon
