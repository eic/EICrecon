// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include "algorithms/tracking/EventT0FromVertex.h"

#include <edm4eic/Cov4f.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/Vector4f.h>
#include <podio/RelationRange.h>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <tuple>
#include <vector>

#include "algorithms/tracking/EventT0FromVertexConfig.h"

namespace eicrecon {

namespace {

  /// chi2/ndf used for ranking; vertices without a valid ndf rank last
  double reducedChi2(const edm4eic::Vertex& vtx) {
    if (!(vtx.getNdf() > 0) || !std::isfinite(vtx.getChi2())) {
      return std::numeric_limits<double>::infinity();
    }
    return static_cast<double>(vtx.getChi2()) / static_cast<double>(vtx.getNdf());
  }

} // namespace

std::optional<std::size_t>
EventT0FromVertex::selectPrimary(const edm4eic::VertexCollection& vertices) {
  std::optional<std::size_t> best;
  std::size_t bestNPart = 0;
  double bestChi2Ndf    = std::numeric_limits<double>::infinity();
  // Strict comparisons keep the lowest index on ties
  for (std::size_t i = 0; i < vertices.size(); ++i) {
    const auto vtx            = vertices[i];
    const std::size_t nPart   = vtx.getAssociatedParticles().size();
    const double chi2Ndf      = reducedChi2(vtx);
    const bool morePart       = nPart > bestNPart;
    const bool samePartBetter = nPart == bestNPart && chi2Ndf < bestChi2Ndf;
    if (!best.has_value() || morePart || samePartBetter) {
      best        = i;
      bestNPart   = nPart;
      bestChi2Ndf = chi2Ndf;
    }
  }
  return best;
}

void EventT0FromVertex::process(const Input& input, const Output& output) const {
  const auto [vertices] = input;
  auto [eventT0s]       = output;

  const auto primary = selectPrimary(*vertices);
  if (!primary.has_value()) {
    debug("No input vertices, no event t0");
    return;
  }
  const auto vtx = (*vertices)[*primary];

  const auto& pos = vtx.getPosition();
  const auto& cov = vtx.getPositionError();

  const double slope = m_cfg.timeVsZSlope;
  const double z     = pos.z;
  const double t0    = m_cfg.timeOffset + slope * (z - m_cfg.zReference);

  // Linear propagation of t0(z); the input time and its covariance are
  // replaced, since pass-1 vertex times carry no information
  const double sigmaInt2 = m_cfg.intrinsicTimeResolution * m_cfg.intrinsicTimeResolution;
  const double varT0     = sigmaInt2 + slope * slope * cov.zz;

  edm4eic::Cov4f outCov = cov;
  outCov.tt             = static_cast<float>(varT0);
  outCov.xt             = static_cast<float>(slope * cov.xz);
  outCov.yt             = static_cast<float>(slope * cov.yz);
  outCov.zt             = static_cast<float>(slope * cov.zz);

  auto out = eventT0s->create();
  out.setType(vtx.getType());
  out.setChi2(vtx.getChi2());
  out.setNdf(vtx.getNdf());
  out.setPosition(edm4hep::Vector4f{pos.x, pos.y, pos.z, static_cast<float>(t0)});
  out.setPositionError(outCov);
  for (const auto& part : vtx.getAssociatedParticles()) {
    out.addToAssociatedParticles(part);
  }

  debug("Primary vertex {} of {} at z = {} mm: t0 = {} ns +- {} ns", *primary, vertices->size(),
        z / edm4eic::unit::mm, t0 / edm4eic::unit::ns, std::sqrt(varT0) / edm4eic::unit::ns);
}

} // namespace eicrecon
