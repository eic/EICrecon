// Created by Dmitry Romanov
// Subject to the terms in the LICENSE file found in the top-level directory.
//

#pragma once

#include <ActsExamples/EventData/Track.hpp>
#include <JANA/JEvent.h>
#include <edm4eic/TrackParametersCollection.h>
#include <edm4eic/TrajectoryCollection.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "algorithms/tracking/CKFTracking.h"
#include "algorithms/tracking/CKFTrackingConfig.h"
#include "extensions/jana/JOmniFactory.h"
#include "services/algorithms_init/AlgorithmsInit_service.h"

namespace eicrecon {

class CKFTracking_factory : public JOmniFactory<CKFTracking_factory, CKFTrackingConfig> {

private:
  using AlgoT = eicrecon::CKFTracking;
  std::unique_ptr<AlgoT> m_algo;

  PodioInput<edm4eic::TrackSeed> m_seeds_input{this};
  PodioInput<edm4eic::Measurement2D> m_measurements_input{this};
  Output<Acts::ConstVectorMultiTrajectory> m_acts_trajectories_output{this};
  Output<Acts::ConstVectorTrackContainer> m_acts_tracks_output{this};

  ParameterRef<std::vector<double>> m_etaBins{this, "EtaBins", config().defaultCuts.etaBins,
                                              "Eta Bins for ACTS CKF tracking reco"};
  ParameterRef<std::vector<double>> m_chi2CutOff{
      this, "Chi2CutOff", config().defaultCuts.chi2CutOff, "Chi2 Cut Off for ACTS CKF tracking"};
  ParameterRef<bool> m_chi2CutPerDimension{
      this, "Chi2CutPerDimension", config().defaultCuts.chi2CutPerDimension,
      "Treat Chi2CutOff as the cut for 1D measurements and apply the cut with the same p-value to "
      "higher-dimensional measurements (requires Acts >= 48.5)"};
  ParameterRef<std::vector<std::size_t>> m_numMeasurementsCutOff{
      this, "NumMeasurementsCutOff", config().defaultCuts.numMeasurementsCutOff,
      "Number of measurements Cut Off for ACTS CKF tracking"};
  ParameterRef<std::size_t> m_numMeasurementsMin{
      this, "NumMeasurementsMin", config().numMeasurementsMin,
      "Minimum number of measurements for ACTS CKF tracking"};
  ParameterRef<int> m_particleHypothesisPdg{
      this, "ParticleHypothesisPdg", config().particleHypothesisPdg,
      "PDG code of the particle hypothesis for the initial track parameters (sign is ignored)"};
  ParameterRef<bool> m_useSeedParticleHypothesis{
      this, "UseSeedParticleHypothesis", config().useSeedParticleHypothesis,
      "Use the PDG code of each seed's track parameters as its particle hypothesis when it is "
      "e, mu, pi, K or p (sign is ignored); otherwise use ParticleHypothesisPdg"};
  ParameterRef<double> m_maxQOverPVariance{
      this, "MaxQOverPVariance", config().maxQOverPVariance,
      "Drop a CKF branch once its filtered variance of q/p exceeds this"};
  ParameterRef<std::vector<std::string>> m_timeReadouts{
      this, "TimeReadouts", config().timeReadouts,
      "Readouts whose measurements include time in the ACTS CKF measurement calibration"};

  ParameterRef<CKFTrackingConfig::Smoother> m_smoother{
      this, "Smoother", config().smoother,
      "Smoother applied to the found tracks: mbf (modified Bryson-Frazier) or gain_matrix"};

  Service<AlgorithmsInit_service> m_algorithmsInit{this};

public:
  void Configure() {
    m_algo = std::make_unique<AlgoT>(this->GetPrefix());
    m_algo->level(static_cast<algorithms::LogLevel>(logger()->level()));
    m_algo->applyConfig(config());
    m_algo->init();
  }

  void Process(int32_t /* run_number */, uint64_t /* event_number */) {
    m_algo->process(AlgoT::Input{m_seeds_input(), m_measurements_input()},
                    AlgoT::Output{&m_acts_trajectories_output().emplace_back(),
                                  &m_acts_tracks_output().emplace_back()});
  }
};

} // namespace eicrecon
