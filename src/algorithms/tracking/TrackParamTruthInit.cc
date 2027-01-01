// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2022 - 2025 Whitney Armstrong, Wouter Deconinck, Sylvester Joosten, Dmitry Romanov

#include "TrackParamTruthInit.h"

#include <Acts/Definitions/Algebra.hpp>
#include <Acts/Surfaces/PerigeeSurface.hpp>
#include <Acts/Surfaces/Surface.hpp>
#include <Acts/Utilities/Result.hpp>
#include <Evaluator/DD4hepUnits.h>
#include <algorithms/logger.h>
#include <edm4eic/Cov6f.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/Vector2f.h>
#include <edm4hep/Vector3d.h>
#include <edm4hep/Vector3f.h>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <memory>
#include <random>
#include <tuple>

#include "ActsDD4hepDetector.h"
#include "extensions/spdlog/SpdlogFormatters.h" // IWYU pragma: keep

namespace eicrecon {

void TrackParamTruthInit::init() { m_acts_detector = m_actsSvc.detector(); }

void TrackParamTruthInit::process(const Input& input, const Output& output) const {
  // MCParticles uses numerical values in its specified units,
  // while m_cfg is in the DD4hep unit system

  const auto [headers, mcparticles]    = input;
  auto [track_seeds, track_parameters] = output;

  // local random generator
  auto seed = m_uid.getUniqueID(*headers, name());
  std::default_random_engine generator(seed);
  std::normal_distribution<double> gaussian;

  // Loop over input particles
  for (const auto& mcparticle : *mcparticles) {

    // Accept all generated particles that been transported in simulation.
    // Both primary / decayed signal or beam background particles can produce truth seeds.
    // SimulatorStatus will stay 0 for intermediate partons, resonances, or any particles
    // that are not transported in simulation hence have no chance to leave hits.
    if (mcparticle.getSimulatorStatus() == 0) {
      trace("ignoring particle with generatorStatus = {}, simulatorStatus = {}",
            mcparticle.getGeneratorStatus(), mcparticle.getSimulatorStatus());
      continue;
    }

    // require close to interaction vertex
    auto v = mcparticle.getVertex();
    if (std::abs(v.x) / edm4eic::unit::mm * dd4hep::mm > m_cfg.maxVertexX ||
        std::abs(v.y) / edm4eic::unit::mm * dd4hep::mm > m_cfg.maxVertexY ||
        std::abs(v.z) / edm4eic::unit::mm * dd4hep::mm > m_cfg.maxVertexZ) {
      trace("ignoring particle with vs = {} [mm]", v);
      continue;
    }

    // require minimum momentum
    const auto& p   = mcparticle.getMomentum();
    const auto pmag = std::hypot(p.x, p.y, p.z);
    if (pmag / edm4eic::unit::GeV * dd4hep::GeV < m_cfg.minMomentum) {
      trace("ignoring particle with p = {} GeV ", pmag);
      continue;
    }

    // require minimum pseudorapidity
    const auto phi   = std::atan2(p.y, p.x);
    const auto theta = std::atan2(std::hypot(p.x, p.y), p.z);
    const auto eta   = -std::log(std::tan(theta / 2));
    if (eta > m_cfg.maxEtaForward || eta < -std::abs(m_cfg.maxEtaBackward)) {
      trace("ignoring particle with Eta = {}", eta);
      continue;
    }

    // get the particle charge
    // note that we cannot trust the mcparticles charge, as DD4hep
    // sets this value to zero! let's lookup by PDGID instead
    const auto pdg      = mcparticle.getPDG();
    const auto particle = m_particleSvc.particle(pdg);
    double charge       = std::copysign(1.0, particle.charge);
    if (std::abs(particle.charge) < std::numeric_limits<double>::epsilon()) {
      trace("ignoring neutral particle");
      continue;
    }

    // modify initial momentum to avoid bleeding truth to results when fit fails
    const auto pinit = pmag * (1.0 + m_cfg.momentumSmear * gaussian(generator));

    Acts::Vector3 direction(sin(theta) * cos(phi), sin(theta) * sin(phi), cos(theta));

    // Choose the perigee reference point and compute local (d0, z0) coordinates.
    //
    // Default: back-extrapolate to the transverse PCA w.r.t. the beam axis at z=0.
    //
    // This is correct for IP-originating tracks but produces a reference point
    // that is far away from beam axis for displaced decay products (e.g. from
    // Lambda decay daughters at large z with 25 mrad crossing angle)
    //
    // As this reference point is determined based on a linear extrapolation
    // that is only valid for small extrapolation distances, this approach
    // leads to inconsistencies with the ACTS CKF that must propagate many
    // metres before reaching the detector.
    //
    // useVertexAsPerigee: anchor the perigee at the MCParticle vertex itself so
    // the CKF only needs to propagate forward from the actual production point.
    Acts::Vector3 perigee_center;
    Acts::Vector3 global;

    if (m_cfg.useVertexAsPerigee) {
      // Place perigee at the vertex; the particle starts there so d0=z0=0 exactly.
      perigee_center = Acts::Vector3(v.x, v.y, v.z);
      global         = perigee_center; // PCA = vertex itself
    } else {
      // Standard: perigee at beam axis origin, back-extrapolate to transverse PCA.
      perigee_center             = Acts::Vector3(0, 0, 0);
      auto linesurface_parameter = -(v.x * p.x + v.y * p.y) / (p.x * p.x + p.y * p.y);
      global = Acts::Vector3(v.x + linesurface_parameter * p.x, v.y + linesurface_parameter * p.y,
                             v.z + linesurface_parameter * p.z);
    }

    // define line surface for local position values
    auto perigee = Acts::Surface::makeShared<Acts::PerigeeSurface>(perigee_center);

    // convert from global to local coordinates using the defined line surface
    auto local =
        perigee->globalToLocal(m_acts_detector->getActsGeometryContext(), global, direction);

    if (!local.ok()) {
      error("skipping the track because globaltoLocal function failed");
      continue;
    }

    Acts::Vector2 localpos = local.value();

    // Insert into edm4eic::TrackParameters, which uses numerical values in its specified units
    auto track_parameter = track_parameters->create();
    track_parameter.setType(-1); // type --> seed(-1)
    track_parameter.setLoc({static_cast<float>(localpos(0)),
                            static_cast<float>(localpos(1))}); // 2d location on surface [mm]
    track_parameter.setPhi(phi);                               // phi [rad]
    track_parameter.setTheta(theta);                           // theta [rad]
    track_parameter.setQOverP(charge / (pinit / dd4hep::GeV)); // Q/p [e/GeV]
    track_parameter.setTime(mcparticle.getTime());             // time [ns]
    edm4eic::Cov6f cov;
    cov(0, 0) = std::pow(m_cfg.locaError, 2);   // loc0 variance in mm^2
    cov(1, 1) = std::pow(m_cfg.locbError, 2);   // loc1 variance in mm^2
    cov(2, 2) = std::pow(m_cfg.phiError, 2);    // phi variance in rad^2
    cov(3, 3) = std::pow(m_cfg.thetaError, 2);  // theta variance in rad^2
    cov(4, 4) = std::pow(m_cfg.qOverPError, 2); // q/p variance in (e/GeV)^2
    cov(5, 5) = std::pow(m_cfg.timeError, 2);   // time variance in ns^2
    track_parameter.setCovariance(cov);

    // Insert into edm4eic::TrackSeeds
    auto track_seed = track_seeds->create();
    track_seed.setPerigee({static_cast<float>(perigee_center.x()),
                           static_cast<float>(perigee_center.y()),
                           static_cast<float>(perigee_center.z())});
    track_seed.setParams(track_parameter);
    // There are no hits to store to the seed

    // Debug output
    if (level() <= algorithms::LogLevel::kDebug) {
      debug("Invoke track finding seeded by truth particle with:");
      debug("   p     = {} GeV (smeared to {} GeV)", pmag / edm4eic::unit::GeV,
            pinit / edm4eic::unit::GeV);
      debug("   q     = {}", charge);
      debug("   q/p   = {} e/GeV (smeared to {} e/GeV)", charge / (pmag / dd4hep::GeV),
            charge / (pinit / dd4hep::GeV));
      debug("   theta = {}", theta);
      debug("   phi   = {}", phi);
    }
  }
}

} // namespace eicrecon
