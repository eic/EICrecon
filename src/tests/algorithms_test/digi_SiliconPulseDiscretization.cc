// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon contributors

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/SimPulseCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/RawTimeSeriesCollection.h>
#include <podio/RelationRange.h>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

#include "algorithms/digi/SiliconPulseDiscretization.h"
#include "algorithms/digi/SiliconPulseDiscretizationConfig.h"

namespace {

void add_pulse(edm4eic::SimPulseCollection& coll, std::uint64_t cellID, double time,
               double interval, const std::vector<float>& amplitudes) {
  auto pulse = coll.create();
  pulse.setCellID(cellID);
  pulse.setTime(time);
  pulse.setInterval(interval);
  for (auto a : amplitudes) {
    pulse.addToAmplitude(a);
  }
}

} // namespace

TEST_CASE("SiliconPulseDiscretization does not interpolate between separate pulses",
          "[SiliconPulseDiscretization]") {
  using edm4eic::unit::ns;

  eicrecon::SiliconPulseDiscretizationConfig cfg;
  cfg.EICROC_period = 25 * ns;
  cfg.local_period  = 25 * ns / 1024;
  cfg.global_offset = 0;

  eicrecon::SiliconPulseDiscretization algo("SiliconPulseDiscretization");
  algo.applyConfig(cfg);
  algo.init();

  // Two pulses in the same cell and EICROC cycle: [0, 2] ns and [20, 22] ns (issue #3344)
  const std::uint64_t cellID = 42;
  const std::vector<float> shape{0, 500, 1000, 500, 0};
  edm4eic::SimPulseCollection pulses;
  add_pulse(pulses, cellID, 0 * ns, 0.5 * ns, shape);
  add_pulse(pulses, cellID, 20 * ns, 0.5 * ns, shape);

  auto out = std::make_unique<edm4hep::RawTimeSeriesCollection>();
  algo.process({&pulses}, {out.get()});

  REQUIRE(out->size() == 1);
  const auto series = (*out)[0];
  REQUIRE(series.getCellID() == cellID);

  const auto adc = series.getAdcCounts();
  REQUIRE(adc.size() == 1024);
  for (std::size_t i = 0; i < adc.size(); ++i) {
    const double t = series.getTime() + i * series.getInterval();
    // nothing between the two pulses
    if (t > 2 * ns && t < 20 * ns) {
      INFO("t = " << t << " ns");
      REQUIRE(adc[i] == 0);
    }
    // no excursion far beyond the sampled pulse heights
    REQUIRE(std::abs(adc[i]) <= 1100);
  }
}

TEST_CASE("SiliconPulseDiscretization adds overlapping pulses", "[SiliconPulseDiscretization]") {
  using edm4eic::unit::ns;

  eicrecon::SiliconPulseDiscretizationConfig cfg;
  cfg.EICROC_period = 25 * ns;
  cfg.local_period  = 25 * ns / 1024;

  eicrecon::SiliconPulseDiscretization algo("SiliconPulseDiscretization");
  algo.applyConfig(cfg);
  algo.init();

  // Two identical flat pulses on top of each other: the sum is twice the height
  const std::uint64_t cellID = 7;
  const std::vector<float> flat(9, 100);
  edm4eic::SimPulseCollection pulses;
  add_pulse(pulses, cellID, 4 * ns, 1 * ns, flat);
  add_pulse(pulses, cellID, 4 * ns, 1 * ns, flat);

  auto out = std::make_unique<edm4hep::RawTimeSeriesCollection>();
  algo.process({&pulses}, {out.get()});

  REQUIRE(out->size() == 1);
  const auto series = (*out)[0];
  const auto adc    = series.getAdcCounts();
  for (std::size_t i = 0; i < adc.size(); ++i) {
    const double t = series.getTime() + i * series.getInterval();
    if (t > 5 * ns && t < 11 * ns) {
      INFO("t = " << t << " ns");
      // ADC counts are truncated to integers
      REQUIRE(adc[i] >= 199);
      REQUIRE(adc[i] <= 200);
    }
  }
}
