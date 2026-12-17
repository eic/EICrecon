// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2025 Tomas Sosa, Wouter Deconinck

#include "CalorimeterEOverPCut.h"

#include <DD4hep/Detector.h>
#include <DD4hep/IDDescriptor.h>
#include <DD4hep/Readout.h>
#include <edm4eic/Track.h>
#include <edm4hep/MCParticle.h>
#include <edm4hep/utils/vector_utils.h>
#include <podio/LinkNavigator.h>
#include <podio/RelationRange.h>
#include <podio/detail/Link.h>
#include <podio/detail/LinkCollectionImpl.h>
#include <gsl/pointers>
#include <memory>
#include <tuple>
#include <vector>

#include "algorithms/interfaces/LinkTruthUtils.h"

namespace eicrecon {

void CalorimeterEOverPCut::init() {
  m_id_dec_layer_idx.reset();

  if (m_cfg.layerField.empty()) {
    warning("Layer field is empty; decoder-based layer lookup is disabled");
    return;
  }

  if (m_cfg.readout.empty()) {
    warning("Readout is not configured; decoder-based layer lookup is disabled");
    return;
  }
  try {
    const auto id_spec = m_geo.detector()->readout(m_cfg.readout).idSpec();
    auto* id_dec       = id_spec.decoder();

    if (id_dec == nullptr) {
      warning("Failed to load ID decoder for readout {}", m_cfg.readout);
      return;
    }

    const int layer_idx = id_dec->index(m_cfg.layerField);
    if (layer_idx < 0) {
      warning("Failed to find layer field {} in readout {}", m_cfg.layerField, m_cfg.readout);
      return;
    }

    m_id_dec_layer_idx.emplace(id_dec, static_cast<unsigned int>(layer_idx));
  } catch (...) {
    warning("Failed to initialize cellID decoder for readout {} (field={})", m_cfg.readout,
            m_cfg.layerField);
    m_id_dec_layer_idx.reset();
  }
}

void CalorimeterEOverPCut::process(const Input& input, const Output& output) const {
  const auto& [clusters_notnull, matches_notnull, mc_links_notnull, hits_notnull] = input;
  auto const& clusters = *clusters_notnull;
  auto const& matches  = *matches_notnull;
  // Intentionally keep the hits collection as a required input so the
  // cluster->hit relations accessed below via in_cl.getHits() are loaded and
  // can be dereferenced safely, even though this algorithm does not read the
  // collection directly.
  (void)hits_notnull;

  const auto& [out_clusters_notnull, out_track_links_notnull, out_mc_links_notnull,
               out_pids_notnull] = output;
  auto& out_clusters             = *out_clusters_notnull;
  auto& out_track_links          = *out_track_links_notnull;
  auto& out_mc_links             = *out_mc_links_notnull;
  auto& out_pids                 = *out_pids_notnull;

  // MC truth links of the input clusters, carried over to the selected clones
  const truth::EventLinkNavigator<edm4eic::MCRecoClusterParticleLinkCollection> mc_link_nav(
      mc_links_notnull.get());

  for (auto const& in_cl : clusters) {
    bool found_match                      = false;
    edm4eic::TrackClusterMatch best_match = edm4eic::TrackClusterMatch::makeEmpty();

    // TODO(#2367): Avoid O(Nclusters×Nmatches) scans by pre-indexing matches by cluster once per event.
    for (auto const& m : matches) {
      if (m.getCluster() != in_cl) {
        continue;
      }

      if (!found_match || m.getWeight() > best_match.getWeight()) {
        best_match  = m;
        found_match = true;
      }
    }

    if (!found_match) {
      debug("No TrackClusterMatch for this cluster; skipping PID.");
      continue;
    }

    const double ptrack = edm4hep::utils::magnitude(best_match.getTrack().getMomentum());
    if (!(ptrack > 0.0)) {
      continue;
    }

    double energyInDepth = 0.0;

    if (m_cfg.maxLayer <= 0) {
      energyInDepth = in_cl.getEnergy();
    } else if (m_id_dec_layer_idx) {
      const auto [id_dec, layer_idx] = *m_id_dec_layer_idx;
      for (auto const& hit : in_cl.getHits()) {
        const auto cellID = hit.getCellID();
        const int layer   = static_cast<int>(id_dec->get(cellID, layer_idx));
        if (layer <= m_cfg.maxLayer) {
          energyInDepth += hit.getEnergy();
        }
      }
    } else {
      energyInDepth = in_cl.getEnergy();
    }

    const double ep = energyInDepth / ptrack;

    if (ep <= m_cfg.eOverPCut) {
      continue;
    }

    // The output branch contains E/p-selected BIC candidates only.
    edm4eic::MutableCluster out_cl = in_cl.clone();
    out_clusters.push_back(out_cl);
    for (auto const& m : matches) {
      if (m.getCluster() == in_cl) {
        auto out_link = out_track_links.create();
        out_link.setFrom(out_cl);
        out_link.setTo(m.getTrack());
        out_link.setWeight(m.getWeight());
      }
    }
    for (const auto& [mc_particle, weight] : mc_link_nav.linked(in_cl)) {
      auto out_link = out_mc_links.create();
      out_link.setFrom(out_cl);
      out_link.setTo(mc_particle);
      out_link.setWeight(weight);
    }

    auto pid = out_pids.create(
        /* type= */ 0,
        /* PDG=  */ 11,
        /* algo= */ 0,
        /* like= */ 1.0F);
    pid.addToParameters(static_cast<float>(ep));
    out_cl.addToParticleIDs(pid);
  }
}

} // namespace eicrecon
