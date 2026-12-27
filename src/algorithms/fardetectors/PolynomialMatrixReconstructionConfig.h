// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2025 Alex Jentsch

#pragma once

#include <TGraph2D.h>
#include <string>
#include <vector>

namespace eicrecon {

struct PolynomialMatrixConfig {
  // Defaults here are for RPOTS
  double nomMomentum;
};

struct PolynomialMatrixReconstructionConfig {

  float partMass{0.938272};
  float partCharge{1};
  long long partPDG{2212};

  double crossingAngle{0.025};

  std::vector<PolynomialMatrixConfig> poly_matrix_configs;

  // Hits used for the reconstruction are selected by the detector
  // (system field) and the layer field of their cellID
  std::string hit1detector{""};
  int hit1layer{0};
  std::string hit2detector{""};
  int hit2layer{0};

  std::string readout{""};

  bool requireBeamProton{true};
  bool requireValidBeamEnergy{true};
};

} // namespace eicrecon
