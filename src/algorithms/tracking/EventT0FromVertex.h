// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <algorithms/algorithm.h>
#include <edm4eic/VertexCollection.h>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "algorithms/interfaces/WithPodConfig.h"
#include "algorithms/tracking/EventT0FromVertexConfig.h"

namespace eicrecon {

using EventT0FromVertexAlgorithm =
    algorithms::Algorithm<algorithms::Input<edm4eic::VertexCollection>,
                          algorithms::Output<edm4eic::VertexCollection>>;

/// Estimate the event time t0 from the z of the primary vertex.
///
/// Pass-1 tracking has no time information, so the time of its vertices is
/// meaningless; only their z is used. Through the z-t correlation of the
/// colliding bunches, z predicts the collision time.
///
/// t0 is relative to the bunch crossing, taken to be at t = 0 (the time at
/// which the bunch centres cross at z = 0). This holds for signal-only
/// simulation. In time-frame or signal-background-merged samples the signal
/// collision sits at an unknown time in the frame, so t0 is off by that time
/// and its uncertainty does not include it.
///
/// Output: at most one edm4eic::Vertex, a copy of the selected primary vertex
/// with position.t set to t0 [ns] and positionError.tt to its variance. The
/// time-space covariance terms follow from linear error propagation of
/// t0(z): cov(t, i) = timeVsZSlope * cov(z, i) for i = x, y, z. An empty input
/// gives an empty output.
///
/// Primary vertex selection (deterministic): most associated particles, then
/// lowest chi2/ndf (vertices with ndf <= 0 rank last), then lowest index in
/// the input collection.
class EventT0FromVertex : public EventT0FromVertexAlgorithm,
                          public WithPodConfig<EventT0FromVertexConfig> {
public:
  EventT0FromVertex(std::string_view name)
      : EventT0FromVertexAlgorithm{name,
                                   {"inputVertices"},
                                   {"outputEventT0"},
                                   "Estimate the event time from the primary vertex z"} {}

  void init() final {};
  void process(const Input&, const Output&) const final;

  /// Index of the selected primary vertex in the input, if any
  static std::optional<std::size_t> selectPrimary(const edm4eic::VertexCollection& vertices);
};

} // namespace eicrecon
