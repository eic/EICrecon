// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Derek Anderson

#pragma once

#include <edm4eic/unit_system.h>
#include <cstdint>

namespace eicrecon {

struct TrackClusterSubtractorConfig {

  ///! fraction of track energy to subtract
  double energyFractionToSubtract = 1.0;

  ///! default PDG code to use for mass in track
  ///! energy calculation
  int32_t defaultPDG = 211;

  ///! index of surface to use for measuring momentum
  ///! as defined in the CalorimeterTrackProjections
  ///! collection; see the TrackPropagation algorithm
  ///! for implementation details
  std::uint64_t surfaceToUse = 1;

  ///! turn on/off checking against resolutions
  bool doNSigmaCut = false;

  ///! max no. of sigma to be consistent w/ zero
  uint32_t nSigmaMax = 1;

  ///! track momentum resolution to use
  double trackResolution = 1.0 * edm4eic::unit::GeV;

  ///! calorimeter energy resolution to use
  double calorimeterResolution = 1.0 * edm4eic::unit::GeV;

}; // end TrackClusterSubtractorConfig

} // namespace eicrecon
