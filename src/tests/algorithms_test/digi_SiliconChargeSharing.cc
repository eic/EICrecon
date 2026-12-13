// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "algorithms/digi/SiliconChargeSharing.h"

using eicrecon::SiliconChargeSharing;

TEST_CASE("SiliconChargeSharing::integralGaus integrates a normal distribution",
          "[SiliconChargeSharing]") {
  // Standard normal coverage: +-1 sigma, +-2 sigma, +-3 sigma
  REQUIRE(SiliconChargeSharing::integralGaus(0.f, 1.f, -1.f, 1.f) ==
          Catch::Approx(0.682689).epsilon(1e-5));
  REQUIRE(SiliconChargeSharing::integralGaus(0.f, 1.f, -2.f, 2.f) ==
          Catch::Approx(0.954500).epsilon(1e-5));
  REQUIRE(SiliconChargeSharing::integralGaus(0.f, 1.f, -3.f, 3.f) ==
          Catch::Approx(0.997300).epsilon(1e-5));

  // Half of the distribution on either side of the mean
  REQUIRE(SiliconChargeSharing::integralGaus(0.f, 1.f, 0.f, 100.f) == Catch::Approx(0.5));
  REQUIRE(SiliconChargeSharing::integralGaus(0.f, 1.f, -100.f, 0.f) == Catch::Approx(0.5));

  // Scale and shift invariance: the result depends only on (lim - mean) / sd
  REQUIRE(SiliconChargeSharing::integralGaus(5.f, 2.f, 3.f, 7.f) ==
          Catch::Approx(SiliconChargeSharing::integralGaus(0.f, 1.f, -1.f, 1.f)));

  // Adjacent intervals add up and the whole line integrates to one
  const float left  = SiliconChargeSharing::integralGaus(0.3f, 0.5f, -10.f, 0.f);
  const float right = SiliconChargeSharing::integralGaus(0.3f, 0.5f, 0.f, 10.f);
  REQUIRE(left + right == Catch::Approx(1.0));

  // sd = 0 is a step function
  REQUIRE(SiliconChargeSharing::integralGaus(0.f, 0.f, -1.f, 1.f) == Catch::Approx(1.0));
  REQUIRE(SiliconChargeSharing::integralGaus(2.f, 0.f, -1.f, 1.f) == Catch::Approx(0.0));
}
