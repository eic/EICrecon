// Created by Dmitry Romanov
// Subject to the terms in the LICENSE file found in the top-level directory.
//

#pragma once

#include <Evaluator/DD4hepUnits.h>
#include <edm4eic/EDM4eicVersion.h>
#include <edm4eic/unit_system.h>
#include <cmath>

struct TrackParamTruthInitConfig {

  double maxVertexX     = 80 * dd4hep::mm;
  double maxVertexY     = 80 * dd4hep::mm;
  double maxVertexZ     = 200 * dd4hep::mm;
  double minMomentum    = 100 * dd4hep::MeV;
  double maxEtaForward  = 6.0;
  double maxEtaBackward = 4.1;
  double momentumSmear  = 0.1;
  /** When true the seed perigee is placed at the MCParticle vertex instead
   *  of being extrapolated back to the beam axis.  This is essential for
   *  particles produced at large |z| (e.g. Lambda decay daughters) where
   *  the standard back-extrapolation puts the reference point far behind
   *  the IP, forcing ACTS to propagate many metres before reaching the
   *  detector, which degrades or eliminates CKF efficiency.
   */
  bool useVertexAsPerigee = false;

  //////////////////////////////////////////////////////////////////////////
  /// SEED PARAMETER COVARIANCE (standard deviations, as in TrackSeedingConfig)

  double locaError = 1. * edm4eic::unit::mm;
  double locbError = 1. * edm4eic::unit::mm;
#if EDM4EIC_BUILD_VERSION > EDM4EIC_VERSION(8, 11, 0)
  double phiError   = std::sqrt(0.05) * edm4eic::unit::rad;
  double thetaError = 0.1 * edm4eic::unit::rad;
#else // edm4eic::unit::rad is not available
  double phiError   = std::sqrt(0.05); // rad
  double thetaError = 0.1;             // rad
#endif
  double qOverPError = std::sqrt(0.1) / edm4eic::unit::GeV;
  /** Large compared to the time resolution of the detectors, but not
   *  arbitrarily large: the Kalman smoother inverts the predicted covariance,
   *  which has to remain well-conditioned in double precision. With 100 us the
   *  covariance of tracks with time measurements becomes indefinite.
   */
  double timeError = 2. * edm4eic::unit::us;
};
