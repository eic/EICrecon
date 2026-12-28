// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <Pandora/Pandora.h>
#include <edm4eic/ReconstructedParticleCollection.h>

#include "PandoraCoordinates.h"

namespace eicrecon {

/// Translates Pandora ParticleFlowObjects into edm4eic::ReconstructedParticles.
class PandoraOutputMapper {
public:
  /// Convert all PFOs from the current Pandora event into @p outputParticles.
  ///
  /// @param pandora          The Pandora instance after ProcessEvent() has been called. The
  ///                         PandoraInputMapper of this event must still exist.
  /// @param coordinates      The coordinates used for the input of this event.
  /// @param outputParticles  Collection to receive the output reconstructed particles.
  static void retrievePFOs(const pandora::Pandora& pandora, const PandoraCoordinates& coordinates,
                           edm4eic::ReconstructedParticleCollection& outputParticles);
}; // end PandoraOutputMapper

} // namespace eicrecon
