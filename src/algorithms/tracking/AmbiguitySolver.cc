// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024 Minjung Kim, Barak Schmookler
#include "AmbiguitySolver.h"

#include <Acts/ActsVersion.hpp>
#include <Acts/AmbiguityResolution/GreedyAmbiguityResolution.hpp>
#include <Acts/EventData/MeasurementHelpers.hpp>
#include <Acts/EventData/SourceLink.hpp>
#include <Acts/EventData/TrackStatePropMask.hpp>
#include <Acts/EventData/VectorMultiTrajectory.hpp>
#include <Acts/EventData/VectorTrackContainer.hpp>
#include <ActsExamples/EventData/IndexSourceLink.hpp>
#include <ActsExamples/EventData/Track.hpp>
#include <boost/container/flat_set.hpp>
#include <spdlog/common.h>
#include <Eigen/Core>
#include <Eigen/LU> // IWYU pragma: keep
#include <any>
#include <cstddef>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Acts/Utilities/Logger.hpp"
#include "AmbiguitySolverConfig.h"
#include "extensions/spdlog/SpdlogFormatters.h" // IWYU pragma: keep
#include "extensions/spdlog/SpdlogToActs.h"

namespace eicrecon {

Acts::GreedyAmbiguityResolution::Config
transformConfig(const eicrecon::AmbiguitySolverConfig& cfg) {
  Acts::GreedyAmbiguityResolution::Config result;
#if Acts_VERSION_MAJOR > 48 || (Acts_VERSION_MAJOR == 48 && Acts_VERSION_MINOR >= 3)
  // Acts v48.3.0 (acts-project/acts#6349) made maximumSharedHits inclusive
  result.maximumSharedHits = cfg.maximum_shared_hits > 0 ? cfg.maximum_shared_hits - 1 : 0;
#else
  result.maximumSharedHits = cfg.maximum_shared_hits;
#endif
  result.maximumIterations = cfg.maximum_iterations;
  result.nMeasurementsMin  = cfg.n_measurements_min;
  return result;
}

static std::size_t sourceLinkHash(const Acts::SourceLink& a) {
  return static_cast<std::size_t>(a.get<ActsExamples::IndexSourceLink>().index());
}

static bool sourceLinkEquality(const Acts::SourceLink& a, const Acts::SourceLink& b) {
  return a.get<ActsExamples::IndexSourceLink>().index() ==
         b.get<ActsExamples::IndexSourceLink>().index();
}

void AmbiguitySolver::init() {
  // Convert algorithm log level to Acts log level
  const auto spdlog_level = static_cast<spdlog::level::level_enum>(this->level());
  const auto acts_level   = eicrecon::SpdlogToActsLevel(spdlog_level);

  // Create Acts logger with appropriate level
  m_acts_logger = Acts::getDefaultLogger("AmbiguitySolver", acts_level);
  m_acts_cfg    = transformConfig(m_cfg);
  m_core = std::make_unique<Acts::GreedyAmbiguityResolution>(m_acts_cfg, acts_logger().clone());
}

void AmbiguitySolver::process(const Input& input, const Output& output) const {
  const auto [input_track_states, input_tracks] = input;
  auto [output_track_states, output_tracks]     = output;

  // Construct ConstTrackContainer from underlying containers
  auto trackStateContainer =
      std::make_shared<Acts::ConstVectorMultiTrajectory>(*input_track_states);
  auto trackContainer = std::make_shared<Acts::ConstVectorTrackContainer>(*input_tracks);
  ActsExamples::ConstTrackContainer input_trks(trackContainer, trackStateContainer);

  Acts::GreedyAmbiguityResolution::State state;
  m_core->computeInitialState(input_trks, state, &sourceLinkHash, &sourceLinkEquality);
  m_core->resolve(state);

  ActsExamples::TrackContainer solvedTracks{std::make_shared<Acts::VectorTrackContainer>(),
                                            std::make_shared<Acts::VectorMultiTrajectory>()};
  solvedTracks.ensureDynamicColumns(input_trks);

  for (auto iTrack : state.selectedTracks) {
    auto destProxy = solvedTracks.makeTrack();
    auto srcProxy  = input_trks.getTrack(state.trackTips.at(iTrack));
    destProxy.copyFrom(srcProxy);
  }

  // Allocate new const containers and assign pointers to outputs
  *output_track_states =
      new Acts::ConstVectorMultiTrajectory(std::move(solvedTracks.trackStateContainer()));
  *output_tracks = new Acts::ConstVectorTrackContainer(std::move(solvedTracks.container()));
}

} // namespace eicrecon
