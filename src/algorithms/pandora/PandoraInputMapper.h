// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <Pandora/Pandora.h>
#include <Pandora/PandoraEnumeratedTypes.h>
#include <edm4eic/CalorimeterHit.h>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/Track.h>
#include <edm4eic/TrackSegmentCollection.h>
#include <cstddef>
#include <deque>

#include "PandoraCalorimeterLayers.h"
#include "PandoraCoordinates.h"
#include "PandoraPFAConfig.h"

namespace eicrecon {

/// Translates edm4eic calorimeter hits and track projections of one event into PandoraSDK input
/// objects.
///
/// Pandora identifies its input by the address of the corresponding object in the user framework.
/// These are the objects owned by this class, which must therefore outlive the Pandora event.
class PandoraInputMapper {
public:
  PandoraInputMapper(const pandora::Pandora& pandora, const PandoraCoordinates& coordinates)
      : m_pandora(&pandora), m_coordinates(coordinates) {}

  /// Create Pandora hits for a collection of reconstructed calorimeter hits. Hits without a finite
  /// energy are skipped, since Pandora would otherwise reject the whole event.
  ///
  /// @param hits      Collection of reconstructed calorimeter hits.
  /// @param hitType   Pandora hit type; this determines the granularity.
  /// @param hitRegion Pandora hit region (BARREL or ENDCAP).
  /// @param config    Energy scales, cell size and material for this collection.
  /// @return the number of skipped hits.
  std::size_t addCaloHits(const edm4eic::CalorimeterHitCollection& hits, pandora::HitType hitType,
                          pandora::HitRegion hitRegion, const PandoraCaloHitConfig& config);

  /// Create Pandora tracks for a collection of track projections.
  ///
  /// The state at the calorimeter is the first point (by path length) on the front face of one of
  /// the calorimeters in @p layers. A track without such a point does not reach a calorimeter, and
  /// is not associated with a cluster. Segments which do not refer to a charged track are ignored.
  void addTracks(const edm4eic::TrackSegmentCollection& segments,
                 const PandoraCalorimeterLayers& layers);

private:
  const pandora::Pandora* m_pandora;
  PandoraCoordinates m_coordinates;

  // A deque does not move its elements when it grows
  std::deque<edm4eic::CalorimeterHit> m_hits;
  std::deque<edm4eic::Track> m_tracks;
}; // end PandoraInputMapper

} // namespace eicrecon
