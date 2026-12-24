// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <edm4eic/MCRecoTrackParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackCollection.h>
#include <edm4eic/TrackParametersCollection.h>
#include <edm4eic/TrackSeedCollection.h>
#include <edm4eic/VertexCollection.h>
#include <cstdint>
#include <memory>

#include "algorithms/tracking/TrackSeedUpdate.h"
#include "algorithms/tracking/TrackSeedUpdateConfig.h"
#include "extensions/jana/JOmniFactory.h"
#include "services/algorithms_init/AlgorithmsInit_service.h"

namespace eicrecon {

class TrackSeedUpdate_factory
    : public JOmniFactory<TrackSeedUpdate_factory, TrackSeedUpdateConfig> {
public:
  using AlgoT = eicrecon::TrackSeedUpdate;

private:
  std::unique_ptr<AlgoT> m_algo;

  PodioInput<edm4eic::Track> m_tracks_input{this};
  PodioInput<edm4eic::Vertex, true> m_t0_vertices_input{this};
  PodioInput<edm4eic::ReconstructedParticle, true> m_particles_input{this};
  PodioInput<edm4eic::MCRecoTrackParticleLink, true> m_track_links_input{this};
  PodioOutput<edm4eic::TrackSeed> m_seeds_output{this};
  PodioOutput<edm4eic::TrackParameters> m_parameters_output{this};

  ParameterRef<float> m_covarianceInflation{
      this, "covarianceInflation", config().covarianceInflation,
      "factor on the [loc0, loc1, phi, theta, q/p] covariance of the input tracks"};
  ParameterRef<bool> m_useEventT0{
      this, "useEventT0", config().useEventT0,
      "use the event t0 vertex as seed time prior (default: time left open)"};
  ParameterRef<float> m_timeErrorWithoutT0{this, "timeErrorWithoutT0", config().timeErrorWithoutT0,
                                           "seed time uncertainty [ns] without an event t0"};
  ParameterRef<bool> m_keepTrackTimeVariance{
      this, "keepTrackTimeVariance", config().keepTrackTimeVariance,
      "without t0, keep the track time variance when the PDG hypothesis is unchanged"};
  ParameterRef<bool> m_propagateT0ToPerigee{
      this, "propagateT0ToPerigee", config().propagateT0ToPerigee,
      "propagate the event t0 from the vertex to the track perigee"};
  ParameterRef<bool> m_useTruthPID{
      this, "useTruthPID", config().useTruthPID,
      "use the truth PDG from the track-MCParticle links (validation only)"};
  ParameterRef<int> m_defaultPdg{this, "defaultPdg", config().defaultPdg,
                                 "PDG without PID input; 0 keeps the track PDG"};

  Service<AlgorithmsInit_service> m_algorithmsInit{this};

public:
  void Configure() {
    m_algo = std::make_unique<AlgoT>(this->GetPrefix());
    m_algo->level(static_cast<algorithms::LogLevel>(logger()->level()));
    m_algo->applyConfig(config());
    m_algo->init();
  }

  void Process(int32_t /* run_number */, uint64_t /* event_number */) {
    m_algo->process(
        {
            m_tracks_input(),
            m_t0_vertices_input(),
            m_particles_input(),
            m_track_links_input(),
        },
        {
            m_seeds_output().get(),
            m_parameters_output().get(),
        });
  }
};

} // namespace eicrecon
