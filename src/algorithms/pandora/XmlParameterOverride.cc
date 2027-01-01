// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include "XmlParameterOverride.h"

#include <Xml/tinyxml.h>
#include <fmt/format.h>
#include <cstddef>
#include <stdexcept>

#include "algorithms/pandora/PandoraPFAConfig.h"

namespace eicrecon {

namespace {

  /// One "Section/Parameter=value"
  struct Entry {
    std::string section;
    std::string parameter;
    std::string value;
  };

  Entry parse(const std::string& entry) {
    const auto slash  = entry.find('/');
    const auto equals = entry.find('=');
    if (slash == 0 || equals == std::string::npos || slash >= equals || equals - slash == 1) {
      throw std::runtime_error("Pandora settings '" + entry +
                               "' is not of the form Section/Parameter=value");
    }
    return {.section   = entry.substr(0, slash),
            .parameter = entry.substr(slash + 1, equals - slash - 1),
            .value     = entry.substr(equals + 1)};
  }

  /// Whether two values are the same text, or the same number
  bool sameValue(const std::string& a, const std::string& b) {
    if (a == b) {
      return true;
    }
    try {
      std::size_t endA     = 0;
      std::size_t endB     = 0;
      const double numberA = std::stod(a, &endA);
      const double numberB = std::stod(b, &endB);
      return endA == a.size() && endB == b.size() && numberA == numberB;
    } catch (const std::logic_error&) {
      return false;
    }
  }

  /// Set a parameter in all algorithms or plugins with the given section name below @p parent.
  /// @param add whether to add the parameter to a section which does not have it
  /// @return The number of values which were set.
  unsigned int setParameter(pandora::TiXmlElement& parent, const Entry& entry, bool add,
                            std::vector<std::string>* changed) {
    unsigned int count = 0;
    for (auto* child = parent.FirstChildElement(); child != nullptr;
         child       = child->NextSiblingElement()) {
      // An algorithm has a type, the section of a plugin only has a name
      const char* type = child->Attribute("type");
      if (entry.section == (type != nullptr ? type : child->Value())) {
        if (add && child->FirstChildElement(entry.parameter) == nullptr) {
          child->InsertEndChild(pandora::TiXmlElement(entry.parameter));
        }
        for (auto* element = child->FirstChildElement(entry.parameter); element != nullptr;
             element       = element->NextSiblingElement(entry.parameter)) {
          const char* text      = element->GetText();
          const std::string old = text != nullptr ? text : "";
          if (changed != nullptr && !sameValue(old, entry.value)) {
            changed->push_back(entry.section + "/" + entry.parameter + ": " +
                               (old.empty() ? "not set" : old) + " -> " + entry.value);
          }
          element->Clear();
          element->InsertEndChild(pandora::TiXmlText(entry.value));
          ++count;
        }
      }
      count += setParameter(*child, entry, add, changed);
    }
    return count;
  }

  std::string text(double value) { return fmt::format("{}", value); }
  std::string text(unsigned int value) { return fmt::format("{}", value); }

} // namespace

std::vector<std::string> pandoraSettingsValues(const PandoraPFAConfig& cfg) {
  std::vector<std::string> values;
  const auto add = [&values](const std::string& section, const std::string& parameter,
                             const auto& value) {
    values.push_back(section + "/" + parameter + "=" + text(value));
  };

  add("EmShowerId", "MaxHadronicFraction", cfg.emShowerId.maxHadronicFraction);

  add("ElectronId", "MaxHadronicFraction", cfg.electronId.maxHadronicFraction);
  add("ElectronId", "MinEnergyOverMomentum", cfg.electronId.minEnergyOverMomentum);
  add("ElectronId", "MaxEnergyOverMomentum", cfg.electronId.maxEnergyOverMomentum);

  const auto& cone = cfg.coneClustering;
  add("ConeClustering", "LayersToStepBackFine", cone.layersToStepBackFine);
  add("ConeClustering", "LayersToStepBackCoarse", cone.layersToStepBackCoarse);
  add("ConeClustering", "SameLayerPadWidthsFine", cone.sameLayerPadWidthsFine);
  add("ConeClustering", "SameLayerPadWidthsCoarse", cone.sameLayerPadWidthsCoarse);
  add("ConeClustering", "ConeApproachMaxSeparation", cone.coneApproachMaxSeparation);
  add("ConeClustering", "MaxClusterDirProjection", cone.maxClusterDirProjection);
  add("ConeClustering", "MinClusterDirProjection", cone.minClusterDirProjection);
  add("ConeClustering", "TanConeAngleFine", cone.tanConeAngleFine);
  add("ConeClustering", "TanConeAngleCoarse", cone.tanConeAngleCoarse);
  add("ConeClustering", "AdditionalPadWidthsFine", cone.additionalPadWidthsFine);
  add("ConeClustering", "AdditionalPadWidthsCoarse", cone.additionalPadWidthsCoarse);
  add("ConeClustering", "MaxTrackSeedSeparation", cone.maxTrackSeedSeparation);
  add("ConeClustering", "MaxLayersToTrackSeed", cone.maxLayersToTrackSeed);
  add("ConeClustering", "MaxLayersToTrackLikeHit", cone.maxLayersToTrackLikeHit);
  add("ConeClustering", "TrackPathWidth", cone.trackPathWidth);

  const auto& association = cfg.trackClusterAssociation;
  add("TrackClusterAssociation", "MaxTrackClusterDistance", association.maxTrackClusterDistance);
  add("TrackClusterAssociation", "MaxSearchLayer", association.maxSearchLayer);
  add("TrackClusterAssociation", "ParallelDistanceCut", association.parallelDistanceCut);
  add("TrackClusterAssociation", "MinTrackClusterCosAngle", association.minTrackClusterCosAngle);
  add("TrackClusterAssociation", "LowEnergyCut", association.lowEnergyCut);

  const auto& pfo = cfg.pfoCreation;
  add("PfoCreation", "MinClusterHadronicEnergy", pfo.minClusterHadronicEnergy);
  add("PfoCreation", "MinClusterElectromagneticEnergy", pfo.minClusterElectromagneticEnergy);
  add("PfoCreation", "MinHitsInCluster", pfo.minHitsInCluster);

  return values;
}

std::string applyXmlParameterOverrides(const std::string& xmlContent,
                                       const std::vector<std::string>& overrides,
                                       const std::vector<std::string>& values,
                                       std::vector<std::string>* changed) {
  pandora::TiXmlDocument document;
  document.Parse(xmlContent.c_str());
  if (document.Error() || document.RootElement() == nullptr) {
    throw std::runtime_error(std::string("Pandora settings are not valid XML: ") +
                             document.ErrorDesc());
  }

  for (const auto& entry : values) {
    setParameter(*document.RootElement(), parse(entry), true, changed);
  }
  for (const auto& entry : overrides) {
    if (setParameter(*document.RootElement(), parse(entry), false, changed) == 0) {
      throw std::runtime_error("Pandora settings override '" + entry +
                               "' does not match any parameter in the settings file");
    }
  }

  pandora::TiXmlPrinter printer;
  document.Accept(&printer);
  return printer.Str();
}

} // namespace eicrecon
