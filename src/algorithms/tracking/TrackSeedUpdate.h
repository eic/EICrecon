// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <algorithms/algorithm.h>
#include <edm4eic/MCRecoTrackParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackCollection.h>
#include <edm4eic/TrackParametersCollection.h>
#include <edm4eic/TrackSeedCollection.h>
#include <edm4eic/VertexCollection.h>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "algorithms/interfaces/WithPodConfig.h"
#include "algorithms/tracking/TrackSeedUpdateConfig.h"
#include "services/particle/ParticleSvc.h"

namespace eicrecon {

using TrackSeedUpdateAlgorithm = algorithms::Algorithm<
    algorithms::Input<edm4eic::TrackCollection, std::optional<edm4eic::VertexCollection>,
                      std::optional<edm4eic::ReconstructedParticleCollection>,
                      std::optional<edm4eic::MCRecoTrackParticleLinkCollection>>,
    algorithms::Output<edm4eic::TrackSeedCollection, edm4eic::TrackParametersCollection>>;

/// Turns the tracks of one tracking pass into seeds for the next pass.
///
/// One seed per input track that has perigee parameters (type 0). The seed starts from
/// the track's fitted perigee parameters, with an inflated covariance. The
/// seed time is the track time with an open uncertainty, unless useEventT0 is
/// set and an event t0 is given: then t0 replaces the time and its variance. The PDG
/// hypothesis comes from the PID inputs, in this order: truth link (only with
/// useTruthPID), reconstructed particle that uses the track, defaultPdg, and
/// finally the track's own PDG.
class TrackSeedUpdate : public TrackSeedUpdateAlgorithm,
                        public WithPodConfig<TrackSeedUpdateConfig> {
public:
  TrackSeedUpdate(std::string_view name)
      : TrackSeedUpdateAlgorithm{name,
                                 {"inputTracks", "inputEventT0Vertices",
                                  "inputReconstructedParticles", "inputTrackLinks"},
                                 {"outputTrackSeeds", "outputTrackParameters"},
                                 "Create track seeds from the tracks of a previous pass"} {}

  void init() final;
  void process(const Input&, const Output&) const final;

  /// Index of the vertex that carries the event t0. Same ranking as
  /// EventT0FromVertex: most associated particles, then lowest chi2/ndf
  /// (ndf <= 0 ranks last), then lowest index.
  static std::optional<std::size_t> selectEventT0Vertex(const edm4eic::VertexCollection& vertices);

private:
  const algorithms::ParticleSvc& m_particleSvc = algorithms::ParticleSvc::instance();
};

} // namespace eicrecon
