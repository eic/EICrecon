// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <Pandora/Pandora.h>
#include <Pandora/PandoraEnumeratedTypes.h>
#include <edm4eic/CalorimeterHit.h>
#include <edm4eic/CalorimeterHitCollection.h>
#include <edm4eic/Track.h>
#include <edm4eic/TrackSegmentCollection.h>
#include <deque>

#include "PandoraCalorimeterLayers.h"
#include "PandoraPFAConfig.h"

namespace eicrecon {

/// Translates edm4eic calorimeter hits and track projections of one event into PandoraSDK input
/// objects.
///
/// Pandora identifies its input by the address of the corresponding object in the user framework.
/// These are the objects owned by this class, which must therefore outlive the Pandora event.
class PandoraInputMapper {
public:
  explicit PandoraInputMapper(const pandora::Pandora& pandora) : m_pandora(&pandora) {}

  /// Create Pandora hits for a collection of reconstructed calorimeter hits.
  ///
  /// @param hits      Collection of reconstructed calorimeter hits.
  /// @param hitType   Pandora hit type; this determines the granularity.
  /// @param hitRegion Pandora hit region (BARREL or ENDCAP).
  /// @param config    Energy scales and cell size for this collection.
  void addCaloHits(const edm4eic::CalorimeterHitCollection& hits, pandora::HitType hitType,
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

  // A deque does not move its elements when it grows
  std::deque<edm4eic::CalorimeterHit> m_hits;
  std::deque<edm4eic::Track> m_tracks;
}; // end PandoraInputMapper

} // namespace eicrecon
