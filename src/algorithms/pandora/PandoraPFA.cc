// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include "PandoraPFA.h"

#include <Api/PandoraApi.h>
#include <DD4hep/Detector.h>
#include <DD4hep/Fields.h>
#include <Evaluator/DD4hepUnits.h>
#include <LCContent.h>
#include <LCPlugins/LCShowerProfilePlugin.h>
#include <Math/GenVector/Cartesian3D.h>
#include <Math/GenVector/DisplacementVector3D.h>
#include <Pandora/PandoraEnumeratedTypes.h>
#include <Pandora/StatusCodes.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <gsl/pointers>
#include <initializer_list>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <vector>

#include "PandoraBFieldPlugin.h"
#include "PandoraInputMapper.h"
#include "PandoraOutputMapper.h"
#include "PandoraParticleIdPlugins.h"
#include "PandoraPseudoLayerPlugin.h"
#include "XmlParameterOverride.h"
#include "algorithms/pandora/PandoraCalorimeterLayers.h"
#include "algorithms/pandora/PandoraCoordinates.h"
#include "algorithms/pandora/PandoraPFAConfig.h"

namespace eicrecon {

namespace {

  /// Turn a failed Pandora call during the setup into an exception which stops the job.
  void require(pandora::StatusCode status, const std::string& what) {
    if (status != pandora::STATUS_CODE_SUCCESS) {
      throw std::runtime_error("PandoraPFA: could not " + what + ": " +
                               pandora::StatusCodeToString(status));
    }
  }

  std::filesystem::path findSettingsFile(const std::filesystem::path& file) {
    if (std::filesystem::exists(file)) {
      return file;
    }
    const auto installed = std::filesystem::path(PANDORA_SETTINGS_DIR) / file;
    if (std::filesystem::exists(installed)) {
      return installed;
    }
    throw std::runtime_error("PandoraPFA: settings file '" + file.string() +
                             "' does not exist, neither does '" + installed.string() + "'");
  }

  /// A file with a unique name, which is removed at the end of its life.
  class TemporaryFile {
  public:
    explicit TemporaryFile(const std::string& content)
        : m_path((std::filesystem::temp_directory_path() / "pandora_settings_XXXXXX").string()) {
      const int fd = mkstemp(m_path.data());
      if (fd == -1) {
        throw std::system_error(errno, std::generic_category(),
                                "PandoraPFA: could not create temporary file");
      }
      close(fd);
      std::ofstream file(m_path);
      file << content;
      file.close();
      if (!file) {
        std::error_code ignored;
        std::filesystem::remove(m_path, ignored);
        throw std::runtime_error("PandoraPFA: could not write '" + m_path + "'");
      }
    }
    ~TemporaryFile() {
      std::error_code ignored;
      std::filesystem::remove(m_path, ignored);
    }
    TemporaryFile(const TemporaryFile&)            = delete;
    TemporaryFile& operator=(const TemporaryFile&) = delete;
    TemporaryFile(TemporaryFile&&)                 = delete;
    TemporaryFile& operator=(TemporaryFile&&)      = delete;

    const std::string& path() const { return m_path; }

  private:
    std::string m_path;
  };

} // namespace

void PandoraPFA::init() {
  m_layers.emplace(m_cfg.calorimeters, *m_geo.detector());

  for (const auto* hits :
       {&m_cfg.ecalBarrelImaging, &m_cfg.ecalBarrelScFi, &m_cfg.ecalEndcapN, &m_cfg.ecalEndcapP,
        &m_cfg.hcalBarrel, &m_cfg.hcalEndcapN, &m_cfg.hcalEndcapP, &m_cfg.hcalEndcapPInsert}) {
    if (!(hits->mipEnergy > 0)) {
      throw std::runtime_error("PandoraPFA: MIP energies must be positive");
    }
  }

  m_pandora = std::make_unique<pandora::Pandora>("EICPandora");

  require(LCContent::RegisterAlgorithms(*m_pandora), "register the LCContent algorithms");

  const double bz = m_geo.detector()->field().magneticField({0, 0, 0}).Z() / dd4hep::tesla;
  m_coordinates.emplace(bz);

  // Pandora takes ownership of a plugin, but only if it accepts it. The analyzer does not see that
  // Pandora then deletes it, and reports a leak at the end of the lambda.
  // NOLINTBEGIN(clang-analyzer-cplusplus.NewDeleteLeaks)
  const auto give = [](auto plugin, const auto& accept, const std::string& what) {
    require(accept(plugin.get()), what);
    std::ignore = plugin.release();
  };
  // NOLINTEND(clang-analyzer-cplusplus.NewDeleteLeaks)
  // LCContent::RegisterBasicPlugins is not used, because its pseudo-layer plugin requires a detector
  // which is symmetric in z.
  give(
      std::make_unique<PandoraPseudoLayerPlugin>(*m_layers),
      [this](auto* plugin) { return PandoraApi::SetPseudoLayerPlugin(*m_pandora, plugin); },
      "set the pseudo-layer plugin");
  give(
      std::make_unique<PandoraBFieldPlugin>(bz),
      [this](auto* plugin) { return PandoraApi::SetBFieldPlugin(*m_pandora, plugin); },
      "set the magnetic field plugin");
  give(
      std::make_unique<lc_content::LCShowerProfilePlugin>(),
      [this](auto* plugin) { return PandoraApi::SetShowerProfilePlugin(*m_pandora, plugin); },
      "set the shower profile plugin");
  give(
      std::make_unique<PandoraEmShowerId>(),
      [this](auto* plugin) {
        return PandoraApi::RegisterParticleIdPlugin(*m_pandora, "EmShowerId", plugin);
      },
      "register the electromagnetic shower ID");
  give(
      std::make_unique<PandoraElectronId>(),
      [this](auto* plugin) {
        return PandoraApi::RegisterParticleIdPlugin(*m_pandora, "ElectronId", plugin);
      },
      "register the electron ID");

  // The hits of the ScFi layers have the type DRC_SCINT, for which Pandora has no default
  require(PandoraApi::SetHitTypeGranularity(*m_pandora, pandora::ECAL, pandora::VERY_FINE),
          "set the ECAL granularity");
  require(PandoraApi::SetHitTypeGranularity(*m_pandora, pandora::DRC_SCINT, pandora::FINE),
          "set the ScFi granularity");
  require(PandoraApi::SetHitTypeGranularity(*m_pandora, pandora::HCAL, pandora::COARSE),
          "set the HCAL granularity");

  readSettings();
}

void PandoraPFA::readSettings() const {
  const auto file = findSettingsFile(m_cfg.pandoraSettingsFile);
  info("Loading Pandora settings from '{}'", file.string());

  std::ifstream stream(file);
  std::stringstream content;
  content << stream.rdbuf();
  if (!stream) {
    throw std::runtime_error("PandoraPFA: could not read '" + file.string() + "'");
  }
  std::vector<std::string> changed;
  const auto settings = applyXmlParameterOverrides(content.str(), m_cfg.settingsOverrides,
                                                   pandoraSettingsValues(m_cfg), &changed);
  if (changed.empty()) {
    require(PandoraApi::ReadSettings(*m_pandora, file.string()), "read '" + file.string() + "'");
    return;
  }

  for (const auto& entry : changed) {
    info("Pandora setting which differs from the file: {}", entry);
  }
  // Pandora can only read its settings from a file
  const TemporaryFile modified(settings);
  require(PandoraApi::ReadSettings(*m_pandora, modified.path()),
          "read '" + file.string() + "' with changes");
}

void PandoraPFA::process(const PandoraPFA::Input& input, const PandoraPFA::Output& output) const {
  const auto [ecalBarrelImagingHits, ecalBarrelScFiHits, ecalEndcapNHits, ecalEndcapPHits,
              hcalBarrelHits, hcalEndcapNHits, hcalEndcapPHits, hcalEndcapPInsertHits,
              trackSegments] = input;
  auto [outputParticles]     = output;

  // Owns the objects which Pandora refers to, until after the reset below
  PandoraInputMapper mapper(*m_pandora, *m_coordinates);

  try {
    std::size_t skipped = 0;
    skipped += mapper.addCaloHits(*ecalBarrelImagingHits, pandora::ECAL, pandora::BARREL,
                                  m_cfg.ecalBarrelImaging);
    skipped += mapper.addCaloHits(*ecalBarrelScFiHits, pandora::DRC_SCINT, pandora::BARREL,
                                  m_cfg.ecalBarrelScFi);
    skipped +=
        mapper.addCaloHits(*ecalEndcapNHits, pandora::ECAL, pandora::ENDCAP, m_cfg.ecalEndcapN);
    skipped +=
        mapper.addCaloHits(*ecalEndcapPHits, pandora::ECAL, pandora::ENDCAP, m_cfg.ecalEndcapP);
    skipped +=
        mapper.addCaloHits(*hcalBarrelHits, pandora::HCAL, pandora::BARREL, m_cfg.hcalBarrel);
    skipped +=
        mapper.addCaloHits(*hcalEndcapNHits, pandora::HCAL, pandora::ENDCAP, m_cfg.hcalEndcapN);
    skipped +=
        mapper.addCaloHits(*hcalEndcapPHits, pandora::HCAL, pandora::ENDCAP, m_cfg.hcalEndcapP);
    skipped += mapper.addCaloHits(*hcalEndcapPInsertHits, pandora::HCAL, pandora::ENDCAP,
                                  m_cfg.hcalEndcapPInsert);
    if (skipped > 0) {
      warning("Ignoring {} calorimeter hits without a finite energy", skipped);
    }
    mapper.addTracks(*trackSegments, *m_layers);

    PANDORA_THROW_RESULT_IF(pandora::STATUS_CODE_SUCCESS, !=, PandoraApi::ProcessEvent(*m_pandora));
    PandoraOutputMapper::retrievePFOs(*m_pandora, *m_coordinates, *outputParticles);
  } catch (const pandora::StatusCodeException& e) {
    error("Pandora failed for this event: {}", e.ToString());
  }

  // Always reset, so that a failure does not affect the next event
  require(PandoraApi::Reset(*m_pandora), "reset after an event");

  debug("PandoraPFA produced {} reconstructed particles", outputParticles->size());
}

} // namespace eicrecon
