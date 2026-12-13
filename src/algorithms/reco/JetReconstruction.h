// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024 Derek Anderson, Zhongling Ji, Dmitry Kalinkin, John Lajoie

#pragma once

#include <algorithms/algorithm.h>
#include <edm4eic/JetCollection.h>
#include <edm4hep/EventHeaderCollection.h>
#include <fastjet/AreaDefinition.hh>
#include <fastjet/JetDefinition.hh>
#include <fastjet/PseudoJet.hh>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "JetReconstructionConfig.h"
// for algorithm configuration
#include "algorithms/interfaces/WithPodConfig.h"
#include "algorithms/interfaces/UniqueIDGenSvc.h"

namespace eicrecon {

namespace centauro_ghosts {

  /**
 * Ghost placement for jet areas of the Centauro algorithm (arXiv:2006.10751).
 *
 * In the Breit frame (virtual photon along -z, proton along +z), Centauro
 * maps each particle to the plane
 *
 *     (etabar cos(phi), etabar sin(phi)),   etabar = 2 pT / (E - pz),
 *
 * and uses the Euclidean distance in this plane: a jet is approximately a disc
 * of radius R. For a massless particle etabar = 2 tan(theta'/2), where theta'
 * is the polar angle with respect to the virtual photon, so the plane is the
 * stereographic projection of the unit sphere from the proton direction.
 * The current hemisphere is etabar < 2.
 *
 * The natural jet area for Centauro is therefore the area in the etabar plane
 * (dA = etabar detabar dphi), not the area in (y, phi). FastJet's
 * GhostedAreaSpec only places ghosts uniformly in (y, phi), so we provide
 * ghosts uniform in the etabar plane for ClusterSequenceActiveAreaExplicitGhosts.
 *
 * Layout: square lattice of cell area ghost_area in the etabar plane, with a
 * random offset (uniform within one cell) and a random rotation about the
 * photon axis, restricted to the disc etabar < etabar_max. Each ghost is also
 * displaced by a small random amount (fraction grid_scatter of the cell size,
 * as in fastjet's GhostedAreaSpec) to avoid exactly equal distances. All
 * random numbers come from the given (per-event) seed.
 *
 * With the random offset and rotation, the distribution of the ghost
 * positions is invariant under all translations, rotations and reflections of
 * the plane. Ghosts get light-cone weight w = E - pz equal up to a small
 * random scatter (not equal |p|): with E-scheme recombination, merging is a
 * w-weighted centroid in the etabar plane, so weights that depend on the
 * position would pull ghost clusters towards the photon axis.
 * Centauro distances and E-scheme recombination are invariant under
 * the same transformations, so the distribution of a jet's area does not
 * depend on where the jet lies in the plane, as long as the disc edge is far
 * enough away not to affect the clustering of the nearby ghosts. Numerically,
 * jet axes need etabar < etabar_max - 2R (the pure-ghost clusters next to a
 * jet have a size of order R); e.g. etabar_max = 2 + 2R covers the current
 * hemisphere. The expected number of ghosts is exactly
 * pi etabar_max^2 / ghost_area.
 *
 * Jets in the target region (axis etabar >~ etabar_max) collect few or no
 * ghosts: their area is biased low and is exactly 0 when the jet lies outside
 * the disc. An area of 0 therefore means "outside the ghost acceptance", not
 * a jet of zero size.
 *
 * A lattice is used rather than a quasi-random or spiral layout because the
 * active area of a C/A-like algorithm depends on the local arrangement of the
 * ghosts, not only on their density: the mean area of an isolated particle
 * varies by ~30% with position for a Vogel spiral, whose local pattern
 * changes with radius.
 */

  /// Centauro's etabar in the Breit frame (CentauroPlugin(R) without gamma parameters)
  double etabar(const fastjet::PseudoJet& p);

  /// Massless four-vector of magnitude p with the given etabar and phi in the Breit frame
  fastjet::PseudoJet from_etabar(double etabar_value, double phi, double p);

  /// Expected number of ghosts in the disc etabar < etabar_max
  double expected_n_ghosts(double etabar_max, double ghost_area);

  /**
 * Ghosts for one event: square lattice with cell area ghost_area, randomly
 * offset within a cell and randomly rotated about the photon axis, inside the
 * disc etabar < etabar_max; each ghost displaced by up to +-grid_scatter/2 of
 * the cell size. The number of ghosts varies by a few from event to event;
 * its expectation is expected_n_ghosts(etabar_max, ghost_area).
 * Ghosts carry user_index -1 and light-cone weight E - pz = ghost_w times a
 * random factor in [1 - w_scatter/2, 1 + w_scatter/2).
 */
  std::vector<fastjet::PseudoJet> make_ghosts(double etabar_max, double ghost_area,
                                              std::uint64_t seed, double grid_scatter = 1e-4,
                                              double w_scatter = 0.2, double ghost_w = 1e-100);

} // namespace centauro_ghosts

using JetOutputCollection = edm4eic::JetCollection;

template <typename InputT>
using JetReconstructionAlgorithm = algorithms::Algorithm<
    algorithms::Input<edm4hep::EventHeaderCollection, typename InputT::collection_type>,
    algorithms::Output<JetOutputCollection>>;

template <typename InputT>
class JetReconstruction : public JetReconstructionAlgorithm<InputT>,
                          public WithPodConfig<JetReconstructionConfig> {

public:
  JetReconstruction(std::string_view name)
      : JetReconstructionAlgorithm<InputT>{
            name,
            {"eventHeaderCollection", "inputReconstructedParticles"},
            {"outputReconstructedParticles"},
            "Performs jet reconstruction using a FastJet algorithm."} {}

public:
  // algorithm initialization
  void init() final;

  // run algorithm
  void process(const typename eicrecon::JetReconstructionAlgorithm<InputT>::Input&,
               const typename eicrecon::JetReconstructionAlgorithm<InputT>::Output&) const final;

private:
  // fastjet components
  std::unique_ptr<fastjet::JetDefinition> m_jet_def;
  std::unique_ptr<fastjet::AreaDefinition> m_area_def;
  std::unique_ptr<fastjet::JetDefinition::Plugin> m_jet_plugin;

  // explicit ghosts in Centauro's etabar plane (areaType "centauro_active_area")
  bool m_centauro_area{false};

  // maps of user input onto fastjet options
  std::map<std::string, fastjet::JetAlgorithm> m_mapJetAlgo = {
      {"kt_algorithm", fastjet::JetAlgorithm::kt_algorithm},
      {"cambridge_algorithm", fastjet::JetAlgorithm::cambridge_algorithm},
      {"antikt_algorithm", fastjet::JetAlgorithm::antikt_algorithm},
      {"genkt_algorithm", fastjet::JetAlgorithm::genkt_algorithm},
      {"cambridge_for_passive_algorithm", fastjet::JetAlgorithm::cambridge_for_passive_algorithm},
      {"genkt_for_passive_algorithm", fastjet::JetAlgorithm::genkt_for_passive_algorithm},
      {"ee_kt_algorithm", fastjet::JetAlgorithm::ee_kt_algorithm},
      {"ee_genkt_algorithm", fastjet::JetAlgorithm::ee_genkt_algorithm},
      {"plugin_algorithm", fastjet::JetAlgorithm::plugin_algorithm}};
  std::map<std::string, fastjet::RecombinationScheme> m_mapRecombScheme = {
      {"E_scheme", fastjet::RecombinationScheme::E_scheme},
      {"pt_scheme", fastjet::RecombinationScheme::pt_scheme},
      {"pt2_scheme", fastjet::RecombinationScheme::pt2_scheme},
      {"Et_scheme", fastjet::RecombinationScheme::Et_scheme},
      {"Et2_scheme", fastjet::RecombinationScheme::Et2_scheme},
      {"BIpt_scheme", fastjet::RecombinationScheme::BIpt_scheme},
      {"BIpt2_scheme", fastjet::RecombinationScheme::BIpt2_scheme},
      {"WTA_pt_scheme", fastjet::RecombinationScheme::WTA_pt_scheme},
      {"WTA_modp_scheme", fastjet::RecombinationScheme::WTA_modp_scheme},
      {"external_scheme", fastjet::RecombinationScheme::external_scheme}};
  std::map<std::string, fastjet::AreaType> m_mapAreaType = {
      {"active_area", fastjet::AreaType::active_area},
      {"active_area_explicit_ghosts", fastjet::AreaType::active_area_explicit_ghosts},
      {"one_ghost_passive_area", fastjet::AreaType::one_ghost_passive_area},
      {"passive_area", fastjet::AreaType::passive_area},
      {"voronoi_area", fastjet::AreaType::voronoi_area}};

  // default fastjet options
  const struct defaults {
    std::string jetAlgo;
    std::string recombScheme;
    std::string areaType;
  } m_defaultFastjetOpts = {"antikt_algorithm", "E_scheme", "active_area"};

  // unique ID service for generating reproducible seeds
  const algorithms::UniqueIDGenSvc& m_uid = algorithms::UniqueIDGenSvc::instance();

}; // end JetReconstruction definition

} // namespace eicrecon
