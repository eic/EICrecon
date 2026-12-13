// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2025 Simon Gardner, Minho Kim

#pragma once

#include <cstddef>

namespace eicrecon {

struct PulseNoiseConfig {

  // Number of poles in the noise filter
  std::size_t poles = 5;

  // Noise variance
  double variance = 1;

  // Noise alpha
  double alpha = 0.5;

  // Noise scale
  double scale = 1000;

  // Noise offset
  double pedestal = 0;

  // Number of noise samples drawn and discarded at the start of each event, so that the
  // filter state comes from this event's random generator and is stationary. The filter
  // is otherwise primed from a fixed default-seeded engine; for alpha = 1.8 the mean is
  // biased by ~3.6 sigma at the first sample and needs ~300 samples to settle.
  std::size_t burnInSamples = 1000;
};

} // namespace eicrecon
