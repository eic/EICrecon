// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2025 Wouter Deconinck

#include "ActsSvc.h"

#include <Acts/Definitions/Units.hpp>
#include <Acts/Geometry/GeometryIdentifier.hpp>
#include <Acts/Material/IMaterialDecorator.hpp>
#include <Acts/Material/ISurfaceMaterial.hpp>
#include <Acts/Material/ProtoSurfaceMaterial.hpp>
#include <Acts/Surfaces/Surface.hpp>
#include <Acts/Utilities/Logger.hpp>
#include <boost/container/detail/std_fwd.hpp>
#if __has_include(<ActsPlugins/Json/JsonMaterialDecorator.hpp>)
#include <ActsPlugins/Json/JsonMaterialDecorator.hpp>
#include <ActsPlugins/Json/MaterialMapJsonConverter.hpp>
#else
#include <Acts/Plugins/Json/JsonMaterialDecorator.hpp>
#include <Acts/Plugins/Json/MaterialMapJsonConverter.hpp>
#endif
#include <DD4hep/Detector.h>
#include <spdlog/common.h>
#include <memory>
#include <ostream>
#include <set>
#include <stdexcept>
#include <utility>

#include "algorithms/tracking/ActsDD4hepDetector.h"
#include "algorithms/tracking/ActsDD4hepDetectorGen1.h"
#include "algorithms/tracking/ActsDD4hepDetectorGen3.h" // defines HAS_GEN3_SUPPORT
#include "extensions/spdlog/SpdlogToActs.h"

namespace algorithms {

namespace {

  /// @brief Material decorator wrapper that tracks per-layer material assignment
  ///
  /// Wraps Acts::JsonMaterialDecorator and, for each decorate() call, records
  /// whether material was assigned to any approach surface in each
  /// (volume, layer) pair. After geometry conversion, layersWithoutMaterial()
  /// returns every layer that was visited but never had material assigned to
  /// any of its approach surfaces.
  class EpicJsonMaterialDecorator : public Acts::IMaterialDecorator {
  public:
    /// Key identifying a layer: (volume id, layer id)
    using LayerKey = std::pair<Acts::GeometryIdentifier::Value, Acts::GeometryIdentifier::Value>;

    EpicJsonMaterialDecorator(const Acts::MaterialMapJsonConverter::Config& rConfig,
                              const std::string& jFileName, Acts::Logging::Level level)
        : m_inner(rConfig, jFileName, level)
        , m_logger(Acts::getDefaultLogger("MaterialDecorator", level)) {}

    void decorate(Acts::Surface& surface) const override {
      m_inner.decorate(surface);
      const auto id = surface.geometryId();
      ACTS_VERBOSE((hasMaterial(surface) ? "Material" : "No material")
                   << " assigned to surface with geometryId=(" << id << ")");
      // Only consider approach surfaces
      if (id.approach() == 0) {
        return;
      }
      const LayerKey key{id.volume(), id.layer()};
      m_decoratedLayers.insert(key);
      if (hasMaterial(surface)) {
        m_layersWithMaterial.insert(key);
      }
    }

    void decorate(Acts::TrackingVolume& volume) const override { m_inner.decorate(volume); }

    /// Every decorated layer that never received material on any approach surface
    std::set<LayerKey> layersWithoutMaterial() const {
      std::set<LayerKey> layers;
      for (const auto& key : m_decoratedLayers) {
        if (!m_layersWithMaterial.contains(key)) {
          layers.insert(key);
        }
      }
      return layers;
    }

  private:
    /// Proto material only marks a surface for material mapping; it carries no material, but Acts
    /// leaves it in place on surfaces that are not in the material map.
    static bool hasMaterial(const Acts::Surface& surface) {
      const auto* material = surface.surfaceMaterial();
      return material != nullptr &&
             dynamic_cast<const Acts::ProtoSurfaceMaterial*>(material) == nullptr &&
             dynamic_cast<const Acts::ProtoGridSurfaceMaterial*>(material) == nullptr;
    }

    const Acts::Logger& logger() const { return *m_logger; }

    Acts::JsonMaterialDecorator m_inner;
    std::unique_ptr<const Acts::Logger> m_logger;
    /// All (volume, layer) pairs seen during decoration
    mutable std::set<LayerKey> m_decoratedLayers;
    /// Subset of decorated layers that had at least one surface with material
    mutable std::set<LayerKey> m_layersWithMaterial;
  };

} // namespace

void ActsSvc::init(const dd4hep::Detector* dd4hep_detector) {
  try {
    if (dd4hep_detector == nullptr) {
      throw std::invalid_argument("DD4hep detector pointer cannot be null");
    }

    // Convert service log level for Acts
    const auto acts_log_level =
        eicrecon::SpdlogToActsLevel(static_cast<spdlog::level::level_enum>(level()));

    // Load material decorator if specified (empty path disables material map loading)
    const std::string& materialMapPath                            = m_materialMap.value();
    std::shared_ptr<const EpicJsonMaterialDecorator> materialDeco = nullptr;
    if (!materialMapPath.empty()) {
      info("Loading material map from file: '{}'", materialMapPath);
      try {
        // Set up the JSON converter config
        Acts::MaterialMapJsonConverter::Config jsonGeoConvConfig;
        // Note: could configure context here if needed

        // Create JSON-based material decorator, wrapped to report undecorated layers
        materialDeco = std::make_shared<const EpicJsonMaterialDecorator>(
            jsonGeoConvConfig, materialMapPath, acts_log_level);

        info("Material map loaded successfully");
      } catch (const std::exception& e) {
        error("Failed to load material map from '{}': {}", materialMapPath, e.what());
        throw;
      }
    }

    // Choose generation based on property
    int generation = m_generation.value();

    // Auto-detect if generation is 0
    if (generation == 0) {
#if HAS_GEN3_SUPPORT
      generation = 3;
      info("Auto-detecting Acts geometry generation: using Gen3 (Acts >= v47.2)");
#else
      generation = 1;
      info("Auto-detecting Acts geometry generation: using Gen1 by default");
#endif
    }

    if (generation == 1) {
      // Gen1: Explicit selection
      info("Creating Acts geometry using Gen1");

      eicrecon::ActsDD4hepDetectorGen1::Config cfg;
      cfg.setDD4hepDetector(dd4hep_detector);
      cfg.name                  = m_detectorName.value();
      cfg.logLevel              = acts_log_level;
      cfg.materialDecorator     = materialDeco;
      cfg.layerEnvelopeR        = m_layerEnvelopeR.value() * Acts::UnitConstants::mm;
      cfg.layerEnvelopeZ        = m_layerEnvelopeZ.value() * Acts::UnitConstants::mm;
      cfg.defaultLayerThickness = m_defaultLayerThickness.value() * Acts::UnitConstants::mm;

      m_acts_detector = std::make_shared<eicrecon::ActsDD4hepDetectorGen1>(cfg);

    } else if (generation == 3) {
#if HAS_GEN3_SUPPORT
      // Gen3: Blueprint
      info("Creating Acts geometry using Gen3 (blueprint)");

      eicrecon::ActsDD4hepDetectorGen3::Config cfg;
      cfg.setDD4hepDetector(dd4hep_detector);
      cfg.name                   = m_detectorName.value();
      cfg.logLevel               = acts_log_level;
      cfg.materialDecorator      = materialDeco;
      cfg.detectorElementFactory = eicrecon::ActsDD4hepDetectorGen3::defaultDetectorElementFactory;

      m_acts_detector = std::make_shared<eicrecon::ActsDD4hepDetectorGen3>(cfg);
#else
      throw std::runtime_error(
          "Gen3 (Blueprint) geometry requested but not available. "
          "This version of Acts is older than v47.2 or lacks DD4hep BlueprintBuilder support. "
          "Please use Generation=0 or Generation=1, or upgrade to Acts v47.2 or later.");
#endif

    } else {
      throw std::runtime_error("Invalid Acts generation: " + std::to_string(generation) +
                               " (must be 0, 1, or 3)");
    }

    info("Acts geometry created successfully with {} surfaces",
         m_acts_detector->surfaceMap().size());

    // Report layers that were visited but never had material assigned
    if (materialDeco != nullptr) {
      for (const auto& [volume, layer] : materialDeco->layersWithoutMaterial()) {
        critical("No material assigned to any approach surface in layer (volume={}, layer={})",
                 volume, layer);
      }
    }

  } catch (const std::exception& e) {
    error("Failed to create Acts geometry: {}", e.what());
    init(std::current_exception());
  } catch (...) {
    error("Failed to create Acts geometry: unknown exception");
    init(std::current_exception());
  }
}

void ActsSvc::init(std::shared_ptr<const eicrecon::ActsDD4hepDetector> acts_detector) {
  if (acts_detector) {
    info("ActsSvc initialized with pre-created detector");
    m_acts_detector = acts_detector;
  } else {
    throw std::invalid_argument("ActsSvc initialized with null detector");
  }
}

void ActsSvc::init(std::exception_ptr&& _failure) {
  failure = std::move(_failure);
  error("ActsSvc initialization failed - exception stored");
}

} // namespace algorithms
