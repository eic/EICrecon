// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <DD4hep/Detector.h>
#include <algorithms/geo.h>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <gsl/pointers>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "algorithms/tracking/ActsDD4hepDetector.h"

using eicrecon::ActsDD4hepDetector;

// The mock geometry (see algorithmsInit.cc) has a DetElement "MockMPGD" with system ID 3
// and a sensitive detector of the same name with readout "MockMPGDHits".

TEST_CASE("ActsDD4hepDetector geometryIdExtra: low 8 bits of the DD4hep identifier",
          "[ActsDD4hepDetector]") {
  CHECK(ActsDD4hepDetector::geometryIdExtra(3) == 3);
  CHECK(ActsDD4hepDetector::geometryIdExtra(0x1234) == 0x34);
}

TEST_CASE("ActsDD4hepDetector geometryIdExtrasForReadouts: readout resolves to the system ID "
          "of its detector",
          "[ActsDD4hepDetector]") {
  const dd4hep::Detector& detector = *algorithms::GeoSvc::instance().detector();
  CHECK(ActsDD4hepDetector::geometryIdExtrasForReadouts(detector, {"MockMPGDHits"}) ==
        std::set<std::uint8_t>{3});
}

TEST_CASE("ActsDD4hepDetector geometryIdExtrasForReadouts: empty list resolves to no systems",
          "[ActsDD4hepDetector]") {
  const dd4hep::Detector& detector = *algorithms::GeoSvc::instance().detector();
  CHECK(ActsDD4hepDetector::geometryIdExtrasForReadouts(detector, {}).empty());
}

TEST_CASE("ActsDD4hepDetector geometryIdExtrasForReadouts: unknown readout throws",
          "[ActsDD4hepDetector]") {
  const dd4hep::Detector& detector = *algorithms::GeoSvc::instance().detector();
  CHECK_THROWS_AS(ActsDD4hepDetector::geometryIdExtrasForReadouts(detector, {"NoSuchHits"}),
                  std::runtime_error);
  // A readout without a sensitive detector (no DetElement) also throws
  CHECK_THROWS_AS(ActsDD4hepDetector::geometryIdExtrasForReadouts(detector, {"MockTrackerHits"}),
                  std::runtime_error);
}
