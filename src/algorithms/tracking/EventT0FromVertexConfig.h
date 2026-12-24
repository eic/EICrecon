// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <edm4eic/unit_system.h>

namespace eicrecon {

/// Configuration of EventT0FromVertex.
///
/// The event time is estimated from the reconstructed primary vertex z through
/// the linear z-t correlation of the colliding bunches:
///
///   t0       = timeOffset + timeVsZSlope * (z - zReference)
///   sigma_t0 = sqrt(intrinsicTimeResolution^2 + timeVsZSlope^2 * sigma_z^2)
///
/// The defaults were fitted to ePIC craterlake DIS NC 10x100 GeV events
/// (pythia8, minQ2=10, beam effects with xAngle = -25 mrad, high-divergence
/// settings; electron and proton bunch lengths 7 mm and 70 mm): the true
/// collision time against the reconstructed CentralTrackVertices z gives
/// slope -3.269 +- 0.019 ps/mm (about -1/c), offset 0.04 +- 0.68 ps (set to 0)
/// and a residual width of 23 ps. They depend on the bunch lengths, so other
/// beam configurations need their own values (see
/// src/scripts/event_t0_from_vertex.py).
struct EventT0FromVertexConfig {
  /// t0 at z = zReference, relative to the bunch crossing (taken to be at t = 0)
  double timeOffset = 0.0 * edm4eic::unit::ns;
  /// dt0/dz
  double timeVsZSlope = -3.27e-3 * edm4eic::unit::ns / edm4eic::unit::mm;
  /// z at which t0 = timeOffset
  double zReference = 0.0 * edm4eic::unit::mm;
  /// Width of the true time at fixed true z, plus any z-independent term
  double intrinsicTimeResolution = 0.023 * edm4eic::unit::ns;
};

} // namespace eicrecon
