// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Derek Anderson

#include <edm4eic/EDM4eicVersion.h>
#include <edm4eic/Track.h>
#include <podio/detail/LinkCollectionImpl.h>
#include <podio/detail/LinkCollectionIterator.h>
#include <cstddef>
#include <tuple>

#include "TrackProtoClusterMatchPromoter.h"
#include "algorithms/interfaces/RequireSameCollection.h"

namespace eicrecon {

/*! For each track-protocluster match, create
 *  a corresponding track-cluster match.
 *
 *  \note Input protocluster and cluster collections
 *    are assumed to be 1-to-1, i.e. that the Nth
 *    cluster was reconstructed from the Nth
 *    protocluster.
 */
void TrackProtoClusterMatchPromoter::process(
    const TrackProtoClusterMatchPromoter::Input& input,
    const TrackProtoClusterMatchPromoter::Output& output) const {

  // grab inputs/outputs
  const auto [in_links, in_protos, in_clusts] = input;
  auto [out_matches]                          = output;

  // links must point into the supplied protocluster collection
  requireSameCollection(
      *in_links,
      [](const auto& link) {
#if EDM4EIC_BUILD_VERSION >= EDM4EIC_VERSION(9, 0, 0)
        return link.getFrom();
#else
        return link.getTo();
#endif
      },
      *in_protos, "TrackProtoClusterMatchPromoter: TrackProtoClusterLink protocluster");

  // exit if no links in input collection
  if (in_links->size() == 0) {
    debug("No track-protocluster links in collection.");
    return;
  }

  // exit if protocluster/cluster collection
  // sizes are different
  //   --> 1-to-1 ordering can't be assumed!
  if (in_protos->size() != in_clusts->size()) {
    error("Number of input protoclusters ({}) not the same as number of input clusters ({})",
          in_protos->size(), in_clusts->size());
    return;
  }

  for (std::size_t icl = 0; const auto& proto : *in_protos) {
    for (const auto& pr_match : *in_links) {
#if EDM4EIC_BUILD_VERSION >= EDM4EIC_VERSION(9, 0, 0)
      if (pr_match.getFrom() == proto) {
        edm4eic::MutableTrackClusterMatch cl_match = out_matches->create();
        cl_match.setCluster((*in_clusts)[icl]);
        cl_match.setTrack(pr_match.getTo());
#else
      if (pr_match.getTo() == proto) {
        edm4eic::MutableTrackClusterMatch cl_match = out_matches->create();
        cl_match.setCluster((*in_clusts)[icl]);
        cl_match.setTrack(pr_match.getFrom());
#endif
        cl_match.setWeight(pr_match.getWeight());
      }
    }
    ++icl;
  }
} // end 'process(Input&, Output&)'
} // namespace eicrecon
