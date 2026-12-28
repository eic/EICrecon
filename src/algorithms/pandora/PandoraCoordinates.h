// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <Objects/CartesianVector.h>
#include <edm4hep/Vector3f.h>

namespace eicrecon {

/// Conversion between the coordinates of the detector and those used in Pandora.
///
/// The helices in Pandora require a magnetic field along +z. For a field along -z, Pandora gets the
/// mirror image of the event (y -> -y), in which the same tracks bend in a field along +z.
class PandoraCoordinates {
public:
  /// @param bz Magnetic field along z at the interaction point, in any unit.
  explicit PandoraCoordinates(double bz) : m_ySign(bz < 0 ? -1.F : 1.F) {}

  template <typename Vector> pandora::CartesianVector toPandora(const Vector& v) const {
    return {v.x, m_ySign * v.y, v.z};
  }

  edm4hep::Vector3f fromPandora(const pandora::CartesianVector& v) const {
    return {v.GetX(), m_ySign * v.GetY(), v.GetZ()};
  }

private:
  float m_ySign;
};

} // namespace eicrecon
