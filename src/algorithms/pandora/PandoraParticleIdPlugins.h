// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <Pandora/StatusCodes.h>
#include <Plugins/ParticleIdPlugin.h>
#include <Xml/tinyxml.h>

namespace pandora {
class Cluster;
class ParticleFlowObject;
} // namespace pandora

namespace eicrecon {

/// Identifies electromagnetic showers from the sharing of energy between the electromagnetic and
/// hadronic calorimeters.
///
/// The plugins which come with LCContent use the longitudinal shower profile, and therefore do not
/// work in calorimeters with a single layer.
class PandoraEmShowerId : public pandora::ParticleIdPlugin {
public:
  bool IsMatch(const pandora::Cluster* cluster) const override;
  bool IsMatch(const pandora::ParticleFlowObject* pfo) const override;

protected:
  pandora::StatusCode ReadSettings(const pandora::TiXmlHandle xmlHandle) override;

private:
  float m_maxHadronicFraction{0.1F}; ///< largest fraction of the energy in hadronic calorimeters
};

/// Identifies electrons: electromagnetic showers with the energy of their only track.
class PandoraElectronId : public PandoraEmShowerId {
public:
  bool IsMatch(const pandora::Cluster* cluster) const override;
  using PandoraEmShowerId::IsMatch;

protected:
  pandora::StatusCode ReadSettings(const pandora::TiXmlHandle xmlHandle) override;

private:
  float m_minEnergyOverMomentum{0.8F};
  float m_maxEnergyOverMomentum{1.2F};
};

} // namespace eicrecon
