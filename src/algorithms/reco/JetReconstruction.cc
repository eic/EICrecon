// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024 Derek Anderson, Zhongling Ji, Dmitry Kalinkin, John Lajoie

// class definition
#include "JetReconstruction.h"

// for error handling
#include <edm4eic/JetCollection.h>
#include <edm4eic/ReconstructedParticleCollection.h>
#include <edm4hep/Vector3f.h>
#include <edm4hep/utils/vector_utils.h>
#include <fastjet/ClusterSequence.hh>
#include <fastjet/ClusterSequenceActiveAreaExplicitGhosts.hh>
#include <fastjet/ClusterSequenceArea.hh>
#include <fastjet/GhostedAreaSpec.hh>
// for fastjet objects
#include <fastjet/PseudoJet.hh>
#include <fastjet/contrib/Centauro.hh>
#include <format>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <random>
#include <stdexcept>
#include <tuple>
#include <vector>

#include "algorithms/reco/JetReconstructionConfig.h"

using namespace fastjet;

namespace eicrecon {

namespace centauro_ghosts {

  namespace {
    /// Uniform double in [0, 1) from a 64-bit engine, identical across standard libraries
    double uniform01(std::mt19937_64& rng) { return static_cast<double>(rng() >> 11) * 0x1.0p-53; }
  } // namespace

  double etabar(const fastjet::PseudoJet& p) { return 2.0 * p.perp() / (p.E() - p.pz()); }

  fastjet::PseudoJet from_etabar(double etabar_value, double phi, double p) {
    const double theta_photon = 2.0 * std::atan(0.5 * etabar_value); // angle to the -z axis
    const double pt           = p * std::sin(theta_photon);
    const double pz           = -p * std::cos(theta_photon);
    return {pt * std::cos(phi), pt * std::sin(phi), pz, p};
  }

  double expected_n_ghosts(double etabar_max, double ghost_area) {
    return std::numbers::pi * etabar_max * etabar_max / ghost_area;
  }

  std::vector<fastjet::PseudoJet> make_ghosts(double etabar_max, double ghost_area,
                                              std::uint64_t seed, double grid_scatter,
                                              double w_scatter, double ghost_w) {
    std::mt19937_64 rng(seed);
    const double rotation = 2.0 * std::numbers::pi * uniform01(rng);
    const double offset_x = uniform01(rng);
    const double offset_y = uniform01(rng);
    const double c        = std::cos(rotation);
    const double s        = std::sin(rotation);
    const double d        = std::sqrt(ghost_area);
    const int m           = static_cast<int>(std::ceil(etabar_max / d)) + 1;

    std::vector<fastjet::PseudoJet> ghosts;
    for (int i = -m; i < m; ++i) {
      for (int j = -m; j < m; ++j) {
        // draw the scatter for every lattice site, so the random sequence does
        // not depend on which sites are selected
        const double x = (i + offset_x + grid_scatter * (uniform01(rng) - 0.5)) * d;
        const double y = (j + offset_y + grid_scatter * (uniform01(rng) - 0.5)) * d;
        const double w = ghost_w * (1.0 + w_scatter * (uniform01(rng) - 0.5));
        const double r = std::hypot(x, y);
        if (r >= etabar_max) {
          continue;
        }
        const double xr = c * x - s * y;
        const double yr = s * x + c * y;
        // E - pz = |p| (1 + cos theta') = 2 |p| / (1 + etabar^2 / 4)
        const double p = 0.5 * w * (1.0 + 0.25 * r * r);
        ghosts.push_back(from_etabar(r, std::atan2(yr, xr), p));
        ghosts.back().set_user_index(-1);
      }
    }
    return ghosts;
  }

} // namespace centauro_ghosts

template <typename InputT> void JetReconstruction<InputT>::init() {

  this->trace("Initialized");

  // if specified algorithm, recomb. scheme, or area type
  // are not defined, then issue error and throw exception
  try {
    m_mapJetAlgo.at(m_cfg.jetAlgo);
  } catch (std::out_of_range& out) {
    this->error(" Unknown jet algorithm \"{}\" specified!", m_cfg.jetAlgo);
    throw std::runtime_error(std::format("Unknown jet algorithm \"{}\" specified!", m_cfg.jetAlgo));
  }

  try {
    m_mapRecombScheme.at(m_cfg.recombScheme);
  } catch (std::out_of_range& out) {
    this->error(" Unknown recombination scheme \"{}\" specified!", m_cfg.recombScheme);
    throw std::runtime_error(
        std::format("Unknown recombination scheme \"{}\" specified!", m_cfg.recombScheme));
  }

  m_centauro_area = (m_cfg.areaType == "centauro_active_area");
  if (m_centauro_area) {
    // ghosts in Centauro's etabar plane only make sense for the Centauro plugin
    if (m_cfg.jetAlgo != "plugin_algorithm" || m_cfg.jetContribAlgo != "Centauro") {
      this->error(" Area type \"centauro_active_area\" requires the Centauro plugin algorithm!");
      throw std::runtime_error(
          "Area type \"centauro_active_area\" requires the Centauro plugin algorithm!");
    }
    if (!(m_cfg.ghostMaxEtaBar > 0.) || !(m_cfg.ghostArea > 0.)) {
      this->error(" ghostMaxEtaBar ({}) and ghostArea ({}) must be positive!", m_cfg.ghostMaxEtaBar,
                  m_cfg.ghostArea);
      throw std::runtime_error("ghostMaxEtaBar and ghostArea must be positive!");
    }
    this->debug("Centauro etabar-plane ghosts: ~{:.0f} ghosts in etabar < {}, area per ghost {}",
                centauro_ghosts::expected_n_ghosts(m_cfg.ghostMaxEtaBar, m_cfg.ghostArea),
                m_cfg.ghostMaxEtaBar, m_cfg.ghostArea);
  } else {
    try {
      m_mapAreaType.at(m_cfg.areaType);
    } catch (std::out_of_range& out) {
      this->error(" Unknown area type \"{}\" specified!", m_cfg.areaType);
      throw std::runtime_error(std::format("Unknown area type \"{}\" specified!", m_cfg.areaType));
    }
  }

  // Choose jet definition based on no. of parameters
  switch (m_mapJetAlgo[m_cfg.jetAlgo]) {

  // contributed algorithms
  case JetAlgorithm::plugin_algorithm:

    // expand to other algorithms as required
    if (m_cfg.jetContribAlgo == "Centauro") {
      m_jet_plugin = std::make_unique<contrib::CentauroPlugin>(m_cfg.rJet);
      m_jet_def    = std::make_unique<JetDefinition>(m_jet_plugin.get());
    } else {
      this->error(" Unknown contributed FastJet algorithm \"{}\" specified!", m_cfg.jetContribAlgo);
      throw std::runtime_error(std::format(
          "Unknown contributed FastJet algorithm \"{}\" specified!", m_cfg.jetContribAlgo));
    }
    break;

  // 0 parameter algorithms
  case JetAlgorithm::ee_kt_algorithm:
    m_jet_def = std::make_unique<JetDefinition>(m_mapJetAlgo[m_cfg.jetAlgo],
                                                m_mapRecombScheme[m_cfg.recombScheme]);
    break;

  // 2 parameter algorithms
  case JetAlgorithm::genkt_algorithm:
    [[fallthrough]];

  case JetAlgorithm::ee_genkt_algorithm:
    m_jet_def = std::make_unique<JetDefinition>(m_mapJetAlgo[m_cfg.jetAlgo], m_cfg.rJet, m_cfg.pJet,
                                                m_mapRecombScheme[m_cfg.recombScheme]);
    break;

  // all others have only 1 parameter
  default:
    m_jet_def = std::make_unique<JetDefinition>(m_mapJetAlgo[m_cfg.jetAlgo], m_cfg.rJet,
                                                m_mapRecombScheme[m_cfg.recombScheme]);
    break;

  } // end switch (jet algorithm)

  // Define jet area (ghosts in (y, phi); not used for "centauro_active_area")
  if (!m_centauro_area) {
    m_area_def = std::make_unique<AreaDefinition>(
        m_mapAreaType[m_cfg.areaType],
        GhostedAreaSpec(m_cfg.ghostMaxRap, m_cfg.numGhostRepeat, m_cfg.ghostArea));
  }

} // end 'init()'

template <typename InputT>
void JetReconstruction<InputT>::process(
    const typename JetReconstructionAlgorithm<InputT>::Input& input,
    const typename JetReconstructionAlgorithm<InputT>::Output& output) const {
  // Grab input collections
  const auto [headers, input_collection] = input;
  auto [jet_collection]                  = output;

  // extract input momenta and collect into pseudojets
  std::vector<PseudoJet> particles;
  for (unsigned iInput = 0; const auto& input : *input_collection) {

    // get 4-vector
    const auto& momentum = input.getMomentum();
    const auto& energy   = input.getEnergy();
    const auto pt        = edm4hep::utils::magnitudeTransverse(momentum);

    // Only cluster particles within the given pt Range
    if ((pt > m_cfg.minCstPt) && (pt < m_cfg.maxCstPt)) {
      particles.emplace_back(momentum.x, momentum.y, momentum.z, energy);
      particles.back().set_user_index(iInput);
    }
    ++iInput;
  }

  // Skip empty
  if (particles.empty()) {
    this->trace("  Empty particle list.");
    return;
  }
  this->trace("  Number of particles: {}", particles.size());

  // Reproducible per-event seed (independent of thread count).
  // This also avoids contention on fastjet's static random generator.
  auto seed = m_uid.getUniqueID(*headers, this->name());

  std::unique_ptr<fastjet::ClusterSequence> clus_seq;
  if (m_centauro_area) {
    // Square lattice of ghosts in Centauro's etabar plane, randomly offset and
    // rotated (from the per-event seed, so independent of the thread count).
    auto ghosts = centauro_ghosts::make_ghosts(m_cfg.ghostMaxEtaBar, m_cfg.ghostArea, seed);
    clus_seq    = std::make_unique<fastjet::ClusterSequenceActiveAreaExplicitGhosts>(
        particles, *m_jet_def, ghosts, m_cfg.ghostArea);
  } else {
    std::vector<int> seed_vector = {static_cast<int>(seed & 0xFFFFFFFF),
                                    static_cast<int>((seed >> 32) & 0xFFFFFFFF)};
    auto local_area_def          = m_area_def->with_fixed_seed(seed_vector);
    clus_seq =
        std::make_unique<fastjet::ClusterSequenceArea>(particles, *m_jet_def, local_area_def);
  }
  std::vector<PseudoJet> jets = sorted_by_pt(clus_seq->inclusive_jets(m_cfg.minJetPt));
  if (m_centauro_area) {
    // with explicit ghosts, jets made only of ghosts are returned if minJetPt <= 0
    std::erase_if(jets, [](const PseudoJet& jet) { return jet.is_pure_ghost(); });
  }
  // clus_seq remains in-scope for the loop below, so jets[i].area() stays valid.

  // Print out some infos
  this->trace("  Clustering with : {}", m_jet_def->description());

  // loop over jets
  for (unsigned i = 0; i < jets.size(); i++) {

    this->trace("  jet {}: pt = {}, y = {}, phi = {}", i, jets[i].pt(), jets[i].rap(),
                jets[i].phi());

    // create jet to store in output collection
    edm4eic::MutableJet jet_output = jet_collection->create();
    jet_output.setType(static_cast<std::uint32_t>(m_jet_def->jet_algorithm()));
    jet_output.setArea(static_cast<float>(jets[i].area()));
    jet_output.setEnergy(jets[i].e());
    jet_output.setMomentum(edm4hep::Vector3f(jets[i].px(), jets[i].py(), jets[i].pz()));

    // link constituents to jet
    std::vector<PseudoJet> csts = jets[i].constituents();
    for (const auto& cst : csts) {
      // explicit ghosts (user_index -1) are not physical constituents
      if (cst.user_index() < 0) {
        continue;
      }
      jet_output.addToConstituents(input_collection->at(cst.user_index()));
    } // for constituent j
  } // for jet i

  // return the jets
} // end 'process(const T&)'

template class JetReconstruction<edm4eic::ReconstructedParticle>;

} // end namespace eicrecon
