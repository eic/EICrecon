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

  // Number of noise samples drawn and discarded at the start of each event. The filter has
  // memory, and its constructor primes it from a fixed default-seeded engine, i.e. with the
  // same state in every event. The burn-in replaces that state with one from this event's
  // random generator. Without it, for alpha = 1.8 and 5 poles, the mean of the first sample
  // is -3.6 times the standard deviation of the input white noise (about -0.8 times the
  // stationary RMS of the filter output), and needs ~300 samples to settle.
  std::size_t burnInSamples = 1000;
};

} // namespace eicrecon
