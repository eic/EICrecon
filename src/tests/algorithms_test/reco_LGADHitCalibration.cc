// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include <DD4hep/Detector.h>
#include <DD4hep/IDDescriptor.h>
#include <DD4hep/Readout.h>
#include <DDRec/CellIDPositionConverter.h>
#include <DDSegmentation/BitFieldCoder.h>
#include <Evaluator/DD4hepUnits.h>
#include <Math/GenVector/Cartesian3D.h>
#include <Math/GenVector/DisplacementVector3D.h>
#include <algorithms/geo.h>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <edm4eic/RawTrackerHitCollection.h>
#include <edm4eic/TrackerHitCollection.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/Vector3f.h>
#include <cmath>
#include <gsl/pointers>
#include <string>

#include "algorithms/reco/LGADHitCalibration.h"
#include "algorithms/reco/LGADHitCalibrationConfig.h"

using eicrecon::LGADHitCalibration;
using eicrecon::LGADHitCalibrationConfig;

namespace {

// Reuse the mock MPGD geometry (see tracking_TrackerHitReconstruction.cc):
// system=3 matches addPhysVolID("system", 3); strip=1 is the p-strip sensor with a 10 mm pitch.
dd4hep::DDSegmentation::CellID makeCellID(int x, int y) {
  auto id_desc  = algorithms::GeoSvc::instance().detector()->readout("MockMPGDHits").idSpec();
  auto* encoder = id_desc.decoder();
  dd4hep::DDSegmentation::CellID cid = 0;
  encoder->set(cid, "system", 3);
  encoder->set(cid, "layer", 0);
  encoder->set(cid, "module", 0);
  encoder->set(cid, "strip", 1);
  encoder->set(cid, "x", x);
  encoder->set(cid, "y", y);
  return cid;
}

} // namespace

TEST_CASE("LGADHitCalibration: time and energy from TDC/ADC", "[LGADHitCalibration]") {
  LGADHitCalibration algo("test_lgad_calib_time");
  LGADHitCalibrationConfig cfg;
  cfg.t_slope     = 0.025;
  cfg.t_intercept = 0.5;
  cfg.c_slope     = 2.0e-6;
  cfg.c_intercept = 0;
  algo.applyConfig(cfg);
  algo.init();

  edm4eic::RawTrackerHitCollection raw_hits;
  edm4eic::TrackerHitCollection rec_hits;
  const auto cellID = makeCellID(2, -3);
  raw_hits.create(cellID, /*charge=*/128, /*timeStamp=*/100);

  algo.process({&raw_hits}, {&rec_hits});

  REQUIRE(rec_hits.size() == 1);
  const auto& hit = rec_hits[0];
  CHECK(hit.getCellID() == cellID);
  CHECK(hit.getTime() == Catch::Approx(100 * cfg.t_slope + cfg.t_intercept));
  CHECK(hit.getEdep() == Catch::Approx(128 * cfg.c_slope));
  CHECK(hit.getRawHit().getCellID() == cellID);
}

TEST_CASE("LGADHitCalibration: position is in EDM mm", "[LGADHitCalibration]") {
  LGADHitCalibration algo("test_lgad_calib_position");
  LGADHitCalibrationConfig cfg;
  algo.applyConfig(cfg);
  algo.init();

  edm4eic::RawTrackerHitCollection raw_hits;
  edm4eic::TrackerHitCollection rec_hits;
  // Nonzero x/y so a missing cm-to-mm factor of 10 would be caught
  const auto cellID = makeCellID(2, -3);
  raw_hits.create(cellID, 100, 100);

  algo.process({&raw_hits}, {&rec_hits});

  REQUIRE(rec_hits.size() == 1);
  const auto pos      = algorithms::GeoSvc::instance().cellIDPositionConverter()->position(cellID);
  const auto& hit_pos = rec_hits[0].getPosition();
  REQUIRE(std::abs(pos.x()) > 0);
  REQUIRE(std::abs(pos.y()) > 0);
  CHECK(hit_pos.x == Catch::Approx(pos.x() / dd4hep::mm * edm4eic::unit::mm));
  CHECK(hit_pos.y == Catch::Approx(pos.y() / dd4hep::mm * edm4eic::unit::mm));
  CHECK(hit_pos.z == Catch::Approx(pos.z() / dd4hep::mm * edm4eic::unit::mm));
}
