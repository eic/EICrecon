// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Chun Yuen Tsang, Minho Kim

#pragma once

#include <edm4eic/unit_system.h>
#include <limits>
#include <string>
#include <vector>

namespace eicrecon {

struct CalorimeterCALOROCRecoLRMergerConfig {
  // readout used to decode the CellID (needed to find the local DetElement)
  std::string readout{""};

  // name of detelment or fields to find the local detector (for global->local transform)
  // if nothing is provided, the lowest level DetElement (from cellID) will be used
  std::string localDetElement{""};
  std::vector<std::string> localDetFields{};

  // take z from the (truth) position of the sim hits behind the P side instead of the time
  // difference; hits without truth links still use the time difference
  bool useNpeHitPos{false};

  // Geometry constants for the z positions of the positive and negative readout ends.
  std::string attenuationReferencePositionNamePos{""};
  std::string attenuationReferencePositionNameNeg{""};

  // parameters for attenuation function
  // [0] * exp(-|z_ref - z| / [1]) + (1 - [0]) * exp(-|z_ref - z| / [2])
  // Attenuation lengths are in EDM length units; infinity disables attenuation.
  std::vector<double> attenuationParameters{1.0, std::numeric_limits<double>::infinity(),
                                            std::numeric_limits<double>::infinity()};

  // z = [0] + [1] * (t_N - t_P), with offset in mm and slope in mm/ns.
  std::vector<double> lightSpeedParameters{0.0, edm4eic::unit::mm / edm4eic::unit::ns};
};

} // namespace eicrecon
