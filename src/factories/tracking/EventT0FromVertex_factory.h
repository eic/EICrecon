// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#pragma once

#include <JANA/JEvent.h>
#include <edm4eic/VertexCollection.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "algorithms/tracking/EventT0FromVertex.h"
#include "algorithms/tracking/EventT0FromVertexConfig.h"
#include "extensions/jana/JOmniFactory.h"
#include "services/algorithms_init/AlgorithmsInit_service.h"

namespace eicrecon {

class EventT0FromVertex_factory
    : public JOmniFactory<EventT0FromVertex_factory, EventT0FromVertexConfig> {

public:
  using AlgoT = eicrecon::EventT0FromVertex;

private:
  std::unique_ptr<AlgoT> m_algo;

  PodioInput<edm4eic::Vertex> m_vertices_input{this};
  PodioOutput<edm4eic::Vertex> m_event_t0_output{this};

  ParameterRef<double> m_timeOffset{
      this, "timeOffset", config().timeOffset,
      "Event time at z = zReference, relative to the bunch crossing [ns]"};
  ParameterRef<double> m_timeVsZSlope{this, "timeVsZSlope", config().timeVsZSlope,
                                      "Slope of event time against vertex z [ns/mm]"};
  ParameterRef<double> m_zReference{this, "zReference", config().zReference,
                                    "Vertex z at which the event time is timeOffset [mm]"};
  ParameterRef<double> m_intrinsicTimeResolution{this, "intrinsicTimeResolution",
                                                 config().intrinsicTimeResolution,
                                                 "Spread of the event time at fixed vertex z [ns]"};

  Service<AlgorithmsInit_service> m_algorithmsInit{this};

public:
  void Configure() {
    m_algo = std::make_unique<AlgoT>(GetPrefix());
    m_algo->level(static_cast<algorithms::LogLevel>(logger()->level()));
    m_algo->applyConfig(config());
    m_algo->init();
  }

  void Process(int32_t /* run_number */, uint64_t /* event_number */) {
    m_algo->process({m_vertices_input()}, {m_event_t0_output().get()});
  }
};

} // namespace eicrecon
