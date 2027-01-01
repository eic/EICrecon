// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2025 Wouter Deconinck

#include "ActsSvc.h"

#include <Acts/Definitions/Units.hpp>
#include <Acts/Material/IMaterialDecorator.hpp>
#if __has_include(<ActsPlugins/Json/JsonMaterialDecorator.hpp>)
#include <ActsPlugins/Json/JsonMaterialDecorator.hpp>
#include <ActsPlugins/Json/MaterialMapJsonConverter.hpp>
#else
#include <Acts/Plugins/Json/JsonMaterialDecorator.hpp>
#include <Acts/Plugins/Json/MaterialMapJsonConverter.hpp>
#endif
#include <DD4hep/Detector.h>
#include <spdlog/common.h>
#include <stdexcept>
#include <utility>

#include "algorithms/tracking/ActsDD4hepDetector.h"
#include "algorithms/tracking/ActsDD4hepDetectorGen1.h"
#include "extensions/spdlog/SpdlogToActs.h"

namespace algorithms {

void ActsSvc::init(const dd4hep::Detector* dd4hep_detector) {
  try {
    if (dd4hep_detector == nullptr) {
      throw std::invalid_argument("DD4hep detector pointer cannot be null");
    }

    // Convert service log level for Acts
    const auto acts_log_level =
        eicrecon::SpdlogToActsLevel(static_cast<spdlog::level::level_enum>(level()));

    // Load material decorator if specified (empty path disables material map loading)
    const std::string& materialMapPath                           = m_materialMap.value();
    std::shared_ptr<const Acts::IMaterialDecorator> materialDeco = nullptr;
    if (!materialMapPath.empty()) {
      info("Loading material map from file: '{}'", materialMapPath);
      try {
        // Set up the JSON converter config
        Acts::MaterialMapJsonConverter::Config jsonGeoConvConfig;
        // Note: could configure context here if needed

        // Create JSON-based material decorator
        materialDeco = std::make_shared<const Acts::JsonMaterialDecorator>(
            jsonGeoConvConfig, materialMapPath, acts_log_level);

        info("Material map loaded successfully");
      } catch (const std::exception& e) {
        error("Failed to load material map from '{}': {}", materialMapPath, e.what());
        throw;
      }
    }

    // Create the Gen1 (layer-based) geometry
    eicrecon::ActsDD4hepDetectorGen1::Config cfg;
    cfg.setDD4hepDetector(dd4hep_detector);
    cfg.name                  = m_detectorName.value();
    cfg.logLevel              = acts_log_level;
    cfg.materialDecorator     = materialDeco;
    cfg.layerEnvelopeR        = m_layerEnvelopeR.value() * Acts::UnitConstants::mm;
    cfg.layerEnvelopeZ        = m_layerEnvelopeZ.value() * Acts::UnitConstants::mm;
    cfg.defaultLayerThickness = m_defaultLayerThickness.value() * Acts::UnitConstants::mm;

    m_acts_detector = std::make_shared<eicrecon::ActsDD4hepDetectorGen1>(cfg);

    info("Acts geometry created successfully with {} surfaces",
         m_acts_detector->surfaceMap().size());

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
