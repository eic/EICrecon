// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2025 Chun Yuen Tsang
//
// Creates a discrete pulse from a continuous pulse
//

#include <DDRec/CellIDPositionConverter.h>
#include <podio/RelationRange.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "SiliconPulseDiscretization.h"
// use TGraph for interpolation
#include "TGraph.h"

namespace eicrecon {

void SiliconPulseDiscretization::init() {}

double SiliconPulseDiscretization::_interpolateOrZero(const TGraph& graph, double t, double tMin,
                                                      double tMax) const {
  // return 0 if t is outside of tMin - tMax range
  // otherwise, return graph interpolation value
  if (t < tMin || t > tMax) {
    return 0;
  }
  double height = graph.Eval(t, nullptr, "S"); // spline interpolation
  if (!std::isfinite(height)) {
    error("Pulse interpolation returns nan. This happens mostly because a pulse has multiple "
          "height values at the same time.");
  }
  return height;
}

void SiliconPulseDiscretization::process(const SiliconPulseDiscretization::Input& input,
                                         const SiliconPulseDiscretization::Output& output) const {
  const auto [inPulses] = input;
  auto [outPulses]      = output;

  // sometimes the first hit arrives early, but the last hit arrive very late
  // there is a lot of nothing in between
  // If we loop through those time interval with nothing in it, the creation of outPulses will take forever
  // Speeds things up by denoting which EICROCcycle contains pulse information
  // And only focus on those cycles
  //
  // Each input pulse gets its own interpolating graph: a single spline through all pulses of
  // a cell would bridge the gap between separate pulses with spurious excursions. Pulses that
  // overlap in time add up.
  struct PulseGraph {
    TGraph graph;
    double tMin{};
    double tMax{};
  };
  std::unordered_map<dd4hep::rec::CellID,
                     std::pair<std::vector<PulseGraph>, std::unordered_set<int>>>
      graphsAndCycle4Cells;

  for (const auto& pulse : *inPulses) {

    auto cellID                = pulse.getCellID();
    auto time                  = pulse.getTime();
    auto interval              = pulse.getInterval();
    const auto amplitudes      = pulse.getAmplitude();
    const std::size_t nSamples = amplitudes.size();
    if (nSamples == 0) {
      continue;
    }

    auto& [graphs, activeCycles] = graphsAndCycle4Cells[cellID];
    auto& graph                  = graphs.emplace_back().graph;
    for (std::size_t i = 0; i < nSamples; i++) {
      // global time of this sample; the output is sampled in the same frame
      auto currTime = time + i * interval + m_cfg.global_offset;
      // current EICROC cycle
      const int EICROCCycle = static_cast<int>(std::floor(currTime / m_cfg.EICROC_period));
      activeCycles.insert(EICROCCycle);
      graph.SetPoint(graph.GetN(), currTime, amplitudes[i]);
    }
    // sort data points to avoid TGraph::Eval giving nan due to non-monotonic data
    graph.Sort();
    graph.SetBit(TGraph::kIsSortedX);
    graphs.back().tMin = graph.GetPointX(0);
    graphs.back().tMax = graph.GetPointX(graph.GetN() - 1);
  }

  // sum all digitized pulses
  for (const auto& [cellID, graphsAndCycle] : graphsAndCycle4Cells) {
    const auto& graphs      = graphsAndCycle.first;
    const auto& activeCycle = graphsAndCycle.second;

    for (int curriEICRocCycle : activeCycle) {
      // time begins at an EICROC cycle
      double startTime = curriEICRocCycle * m_cfg.EICROC_period;

      auto outPulse = outPulses->create();
      outPulse.setCellID(cellID);
      outPulse.setInterval(m_cfg.local_period);
      outPulse.setTime(startTime);

      // stop at the next cycle
      // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter, security.FloatLoopCounter)
      for (double currTime = startTime; currTime < startTime + m_cfg.EICROC_period;
           currTime += m_cfg.local_period) {
        double height = 0;
        for (const auto& pg : graphs) {
          height += this->_interpolateOrZero(pg.graph, currTime, pg.tMin, pg.tMax);
        }
        outPulse.addToAdcCounts(static_cast<std::int32_t>(height));
      }
    }
  }
} // SiliconPulseDiscretization:process
} // namespace eicrecon
