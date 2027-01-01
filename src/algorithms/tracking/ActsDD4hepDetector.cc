// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2025 Wouter Deconinck

#include "ActsDD4hepDetector.h"

#include <Acts/Geometry/GeometryIdentifier.hpp>
#include <Acts/Surfaces/Surface.hpp>
#include <Acts/Surfaces/SurfacePlacementBase.hpp>
#include <Acts/Utilities/Logger.hpp>
#include <DD4hep/DetElement.h>
#include <DD4hep/Volumes.h>
#include <ActsPlugins/DD4hep/DD4hepDetectorElement.hpp>
#include <ActsPlugins/DD4hep/DD4hepFieldAdapter.hpp>
#include <DD4hep/Detector.h>
#include <DD4hep/Readout.h>
#include <DD4hep/VolumeManager.h>
#include <fmt/format.h>
#include <algorithm>
#include <functional>
#include <map>
#include <ranges>
#include <stdexcept>

namespace eicrecon {

// ActsDD4hepDetector implementation
ActsDD4hepDetector::ActsDD4hepDetector(const Config& cfg)
    : m_cfg(cfg), m_logger(Acts::getDefaultLogger(cfg.name, cfg.logLevel)) {

  if (m_cfg.dd4hepDetector == nullptr) {
    throw std::invalid_argument("DD4hep detector pointer cannot be null");
  }

  // Store the DD4hep detector
  m_detector = m_cfg.dd4hepDetector;

  // Set default geometry identifier hook if not provided
  if (m_cfg.geometryIdentifierHook == nullptr) {
    m_cfg.geometryIdentifierHook = std::make_shared<GeometryIdentifierHook>();
  }
}

dd4hep::Detector& ActsDD4hepDetector::dd4hepDetector() {
  if (!m_detector) {
    throw std::runtime_error("DD4hep detector not initialized");
  }
  return *m_detector;
}

const dd4hep::Detector& ActsDD4hepDetector::dd4hepDetector() const {
  if (!m_detector) {
    throw std::runtime_error("DD4hep detector not initialized");
  }
  return *m_detector;
}

std::shared_ptr<ActsPlugins::DD4hepFieldAdapter> ActsDD4hepDetector::field() const {
  if (!m_detector) {
    throw std::runtime_error("DD4hep detector not initialized");
  }
  std::call_once(m_field_once, [this]() {
    m_field = std::make_shared<ActsPlugins::DD4hepFieldAdapter>(m_detector->field());
  });
  return m_field;
}

TGeoNode& ActsDD4hepDetector::tgeoGeometry() {
  if (!m_detector) {
    throw std::runtime_error("DD4hep detector not initialized");
  }
  auto world = m_detector->world();
  if (!world.isValid()) {
    throw std::runtime_error("DD4hep world DetElement is invalid");
  }
  auto placement = world.placement();
  if (!placement.isValid() || placement.ptr() == nullptr) {
    throw std::runtime_error("DD4hep world placement does not contain a valid TGeoNode");
  }
  return *placement.ptr();
}

const TGeoNode& ActsDD4hepDetector::tgeoGeometry() const {
  if (!m_detector) {
    throw std::runtime_error("DD4hep detector not initialized");
  }
  auto world = m_detector->world();
  if (!world.isValid()) {
    throw std::runtime_error("DD4hep world DetElement is invalid");
  }
  auto placement = world.placement();
  if (!placement.isValid() || placement.ptr() == nullptr) {
    throw std::runtime_error("DD4hep world placement does not contain a valid TGeoNode");
  }
  return *placement.ptr();
}

void ActsDD4hepDetector::buildSurfaceMap(
    std::shared_ptr<const Acts::TrackingGeometry> trackingGeo) {

  if (!trackingGeo) {
    logger().log(Acts::Logging::WARNING, "Cannot build surface map: tracking geometry is null");
    return;
  }

  m_surfaces.clear();

  // Visit all surfaces and build the map
  trackingGeo->visitSurfaces([this](const Acts::Surface* surface) { this->visitSurface(surface); });

  logger().log(Acts::Logging::INFO,
               "Built surface map with " + std::to_string(m_surfaces.size()) + " surfaces");
}

void ActsDD4hepDetector::visitSurface(const Acts::Surface* surface) {
  // Require a valid surface
  if (surface == nullptr) {
    return;
  }

  // Get the DD4hep detector element
  const auto* placement   = surface->surfacePlacement();
  const auto* det_element = dynamic_cast<const ActsPlugins::DD4hepDetectorElement*>(placement);

  if (det_element == nullptr) {
    // For Gen3: Surfaces don't have detector elements attached the same way
    // Skip surfaces without detector elements - they won't be used for hit-to-surface matching
    return;
  }

  // Look up the volume ID from DD4hep
  auto volman   = dd4hepDetector().volumeManager();
  auto* vol_ctx = volman.lookupContext(det_element->identifier());
  if (vol_ctx == nullptr) {
    return;
  }
  auto vol_id = vol_ctx->identifier;

  // Add to the surface map
  m_surfaces.insert_or_assign(vol_id, surface);
}

Acts::GeometryIdentifier
ActsDD4hepDetector::GeometryIdentifierHook::decorateIdentifier(Acts::GeometryIdentifier identifier,
                                                               const Acts::Surface& surface) const {

  const auto* placement = surface.surfacePlacement();
  const auto* dd4hep_det_element =
      dynamic_cast<const ActsPlugins::DD4hepDetectorElement*>(placement);

  if (dd4hep_det_element == nullptr) {
    return identifier;
  }

  // Set 8-bit extra field to 8-bit DD4hep detector ID
  return identifier.withExtra(geometryIdExtra(dd4hep_det_element->identifier()));
}

std::set<std::uint8_t>
ActsDD4hepDetector::geometryIdExtrasForReadouts(const dd4hep::Detector& detector,
                                                const std::vector<std::string>& readouts) {
  std::set<std::uint8_t> extras;
  // System ID that each extra value was obtained from, to detect truncation collisions
  std::map<std::uint8_t, std::uint64_t> systemIDs;
  for (const auto& readout : readouts) {
    // Sensitive detectors are named after the DetElement they belong to
    std::vector<std::string> detectorNames;
    for (const auto& [name, handle] : detector.sensitiveDetectors()) {
      const dd4hep::SensitiveDetector sd{handle};
      if (sd.isValid() && sd.readout().isValid() && sd.readout().name() == readout) {
        detectorNames.push_back(name);
      }
    }

    // DetElements may be nested in assemblies, so search the whole tree by name
    bool found                                                 = false;
    const std::function<void(const dd4hep::DetElement&)> visit = [&](const dd4hep::DetElement& de) {
      if (std::ranges::find(detectorNames, de.name()) != detectorNames.end()) {
        const std::uint64_t systemID = de.id();
        const std::uint8_t extra     = geometryIdExtra(systemID);
        const auto [it, inserted]    = systemIDs.emplace(extra, systemID);
        if (!inserted && it->second != systemID) {
          throw std::runtime_error(
              fmt::format("System IDs {} and {} map to the same geometry identifier extra {}",
                          it->second, systemID, extra));
        }
        extras.insert(extra);
        found = true;
        return;
      }
      for (const auto& [_, child] : de.children()) {
        visit(child);
      }
    };
    visit(detector.world());

    if (!found) {
      throw std::runtime_error(
          fmt::format("Readout \"{}\" is not used by any detector in the geometry", readout));
    }
  }
  return extras;
}

} // namespace eicrecon
