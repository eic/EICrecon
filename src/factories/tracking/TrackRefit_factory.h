// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#pragma once

#include <ActsExamples/EventData/Track.hpp>
#include <JANA/JEvent.h>
#include <edm4eic/MCRecoTrackParticleLinkCollection.h>
#include <edm4eic/Measurement2DCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4eic/TrackCollection.h>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "algorithms/tracking/TrackRefit.h"
#include "algorithms/tracking/TrackRefitConfig.h"
#include "extensions/jana/JOmniFactory.h"
#include "services/geometry/acts/ACTSGeo_service.h"

namespace eicrecon {

class TrackRefit_factory : public JOmniFactory<TrackRefit_factory, TrackRefitConfig> {

private:
  using AlgoT = eicrecon::TrackRefit;
  std::unique_ptr<AlgoT> m_algo;

  PodioInput<edm4eic::Measurement2D> m_measurements_input{this};
  Input<Acts::ConstVectorMultiTrajectory> m_acts_track_states_input{this};
  Input<Acts::ConstVectorTrackContainer> m_acts_tracks_input{this};
  PodioInput<edm4eic::Track, true> m_tracks_input{this};
  PodioInput<edm4eic::ReconstructedParticle, true> m_particles_input{this};
  PodioInput<edm4eic::MCRecoTrackParticleLink, true> m_track_links_input{this};
  Output<Acts::ConstVectorMultiTrajectory> m_acts_track_states_output{this};
  Output<Acts::ConstVectorTrackContainer> m_acts_tracks_output{this};

  ParameterRef<int> m_defaultPdg{
      this, "DefaultPdg", config().defaultPdg,
      "PDG of the hypothesis when no PID input gives one; 0 keeps the input track's hypothesis"};
  ParameterRef<bool> m_useTruthPID{this, "UseTruthPID", config().useTruthPID,
                                   "Take the hypothesis from the track-MCParticle links"};
  ParameterRef<double> m_covarianceInflation{
      this, "CovarianceInflation", config().covarianceInflation,
      "Factor applied to the covariance of the starting parameters"};
  ParameterRef<double> m_initialTimeError{
      this, "InitialTimeError", config().initialTimeError,
      "Time uncertainty [ns] of the starting parameters of tracks with time measurements"};
  ParameterRef<bool> m_skipUnchangedHypothesis{
      this, "SkipUnchangedHypothesis", config().skipUnchangedHypothesis,
      "Copy tracks whose hypothesis does not change instead of refitting them"};
  ParameterRef<bool> m_dropFailedTracks{
      this, "DropFailedTracks", config().dropFailedTracks,
      "Drop tracks whose refit fails (default: keep the input track unchanged)"};
  ParameterRef<std::string> m_electronFitter{this, "ElectronFitter", config().electronFitter,
                                             "Fitter for electron hypotheses: kf or gsf"};
  ParameterRef<std::size_t> m_gsfMaxComponents{this, "GsfMaxComponents", config().gsfMaxComponents,
                                               "Maximum number of GSF mixture components"};
  ParameterRef<double> m_gsfWeightCutoff{this, "GsfWeightCutoff", config().gsfWeightCutoff,
                                         "GSF components below this weight are dropped"};
  ParameterRef<std::string> m_gsfMergeMethod{this, "GsfMergeMethod", config().gsfMergeMethod,
                                             "Reduction of the GSF mixture to the track "
                                             "parameters: maxweight, mean or maxweightcomponent"};
  ParameterRef<std::vector<std::string>> m_timeReadouts{
      this, "TimeReadouts", config().timeReadouts,
      "Readouts whose measurements include time in the measurement calibration"};

  Service<ACTSGeo_service> m_ACTSGeoSvc{this};

public:
  void Configure() {
    m_algo = std::make_unique<AlgoT>(this->GetPrefix());
    m_algo->level(static_cast<algorithms::LogLevel>(logger()->level()));
    m_algo->applyConfig(config());
    m_algo->init();
  }

  void Process(int32_t /* run_number */, uint64_t /* event_number */) {
    auto track_states_vec = m_acts_track_states_input();
    auto tracks_vec       = m_acts_tracks_input();
    assert(!track_states_vec.empty() && track_states_vec.front() != nullptr);
    assert(!tracks_vec.empty() && tracks_vec.front() != nullptr);
    m_algo->process(AlgoT::Input{m_measurements_input(), track_states_vec.front(),
                                 tracks_vec.front(), m_tracks_input(), m_particles_input(),
                                 m_track_links_input()},
                    AlgoT::Output{&m_acts_track_states_output().emplace_back(),
                                  &m_acts_tracks_output().emplace_back()});
  }
};

} // namespace eicrecon
