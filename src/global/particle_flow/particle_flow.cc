// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck
//
// Python binding module eicrecon._wiring_particle_flow: the factory types (and C++ helpers) used
// by the Python wiring of the particle_flow plugin, src/python/eicrecon/plugins/particle_flow.py.
// Add one bind_factory line per factory type that the wiring uses.

#include <edm4eic/Cluster.h>
#include <edm4eic/MCRecoClusterParticleAssociation.h>
#include <edm4eic/MCRecoParticleLinkCollection.h>
#include <edm4eic/ReconstructedParticle.h>
#include <edm4eic/TrackClusterMatch.h>
#include <edm4eic/TrackSegment.h>
#include <podio/detail/Link.h>
#include <pybind11/pybind11.h>
#include <string>
#include <vector>

#include "ConfigConversion.h"
#include "FactoryType.h"
#include "algorithms/meta/SubDivideCollectionConfig.h"
#include "algorithms/meta/SubDivideFunctors.h"
#include "factories/calorimetry/CalorimeterClusterRecoCoG_factory.h"
#include "factories/calorimetry/CalorimeterClusterShape_factory.h"
#include "factories/meta/Cloner_factory.h"
#include "factories/meta/CollectionCollector_factory.h"
#include "factories/meta/CopyLinks_factory.h"
#include "factories/meta/FilterMatching_factory.h"
#include "factories/meta/ObjectIDAccessors.h"
#include "factories/meta/SubDivideCollection_factory.h"
#include "factories/particle_flow/CaloRemnantCombiner_factory.h"
#include "factories/particle_flow/ChargedCandidateMaker_factory.h"
#include "factories/particle_flow/TrackClusterMergeSplitter_factory.h"
#include "factories/particle_flow/TrackClusterSubtractor_factory.h"
#include "factories/particle_flow/TrackProtoClusterMatchPromoter_factory.h"
#include "factories/reco/ClustersToParticles_factory.h"

using namespace eicrecon;

// Helpers for config values that Python cannot write

#include <cstdint>

inline void eicrecon_python_extra_particle_flow(pybind11::module_& m) {
  using Fn = decltype(eicrecon::SubDivideCollectionConfig<edm4eic::TrackSegment>::function);
  m.def(
      "TrackPointSystemSplit",
      [](std::vector<std::uint32_t> system_ids) {
        return eicrecon::python::make_cpp_function<Fn>(
            Fn{eicrecon::TrackPointSystemSplit{system_ids}});
      },
      pybind11::arg("system_ids"),
      "SubDivideCollection function: split track projections by the systems of their points");
}

namespace py = pybind11;
using eicrecon::python::bind_factory;

PYBIND11_MODULE(_wiring_particle_flow, m) {
  m.doc() = "Factory types wired by the particle_flow plugin";
  py::module_::import("eicrecon._core");
  bind_factory<CollectionCollector_factory<edm4eic::TrackClusterMatch, true>>(
      m, "CollectionCollector_TrackClusterMatch_true");
  bind_factory<FilterMatching_factory<edm4eic::Cluster, eicrecon::object_id::self,
                                      edm4eic::TrackClusterMatch, eicrecon::object_id::cluster>>(
      m, "FilterMatching_Cluster_self_TrackClusterMatch_cluster");
  bind_factory<
      FilterMatching_factory<edm4eic::MCRecoClusterParticleAssociation, eicrecon::object_id::rec,
                             edm4eic::TrackClusterMatch, eicrecon::object_id::cluster>>(
      m, "FilterMatching_MCRecoClusterParticleAssociation_rec_TrackClusterMatch_cluster");
  bind_factory<ClustersToParticles_factory>(m, "ClustersToParticles");
  bind_factory<CollectionCollector_factory<edm4eic::ReconstructedParticle, false>>(
      m, "CollectionCollector_ReconstructedParticle_false");
  bind_factory<CollectionCollector_factory<edm4eic::MCRecoParticleLink, false>>(
      m, "CollectionCollector_MCRecoParticleLink_false");
  bind_factory<Cloner_factory<edm4eic::ReconstructedParticle>>(m, "Cloner_ReconstructedParticle");
  bind_factory<CopyLinks_factory<edm4eic::ReconstructedParticle, edm4eic::MCRecoParticleLink>>(
      m, "CopyLinks_ReconstructedParticle_MCRecoParticleLink");
  bind_factory<TrackClusterMergeSplitter_factory>(m, "TrackClusterMergeSplitter");
  bind_factory<CalorimeterClusterRecoCoG_factory>(m, "CalorimeterClusterRecoCoG");
  bind_factory<CalorimeterClusterShape_factory>(m, "CalorimeterClusterShape");
  bind_factory<TrackProtoClusterMatchPromoter_factory>(m, "TrackProtoClusterMatchPromoter");
  bind_factory<SubDivideCollection_factory<edm4eic::TrackSegment>>(
      m, "SubDivideCollection_TrackSegment");
  bind_factory<TrackClusterSubtractor_factory>(m, "TrackClusterSubtractor");
  bind_factory<CollectionCollector_factory<edm4eic::TrackClusterMatch, false>>(
      m, "CollectionCollector_TrackClusterMatch_false");
  bind_factory<ChargedCandidateMaker_factory>(m, "ChargedCandidateMaker");
  bind_factory<CaloRemnantCombiner_factory>(m, "CaloRemnantCombiner");
  bind_factory<CollectionCollector_factory<edm4eic::Cluster, false>>(
      m, "CollectionCollector_Cluster_false");
  eicrecon_python_extra_particle_flow(m);
}
