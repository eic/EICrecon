// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include "PandoraPFA.h"

#include <Api/PandoraApi.h>
#include <LCContent.h>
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

#include "PandoraInputMapper.h"
#include "PandoraOutputMapper.h"
#include "PandoraPseudoLayerPlugin.h"
#include "XmlParameterOverride.h"
#include "algorithms/pandora/PandoraCalorimeterLayers.h"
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

  // Pandora takes ownership of the plugin. LCContent::RegisterBasicPlugins is not used, because its
  // pseudo-layer plugin requires a detector which is symmetric in z.
  require(PandoraApi::SetPseudoLayerPlugin(*m_pandora, new PandoraPseudoLayerPlugin(*m_layers)),
          "set the pseudo-layer plugin");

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

  if (m_cfg.settingsOverrides.empty()) {
    require(PandoraApi::ReadSettings(*m_pandora, file.string()), "read '" + file.string() + "'");
    return;
  }

  for (const auto& entry : m_cfg.settingsOverrides) {
    info("Pandora settings override: {}", entry);
  }
  std::ifstream stream(file);
  std::stringstream content;
  content << stream.rdbuf();
  if (!stream) {
    throw std::runtime_error("PandoraPFA: could not read '" + file.string() + "'");
  }
  // Pandora can only read its settings from a file
  const TemporaryFile modified(applyXmlParameterOverrides(content.str(), m_cfg.settingsOverrides));
  require(PandoraApi::ReadSettings(*m_pandora, modified.path()),
          "read '" + file.string() + "' with overrides");
}

void PandoraPFA::process(const PandoraPFA::Input& input, const PandoraPFA::Output& output) const {
  const auto [ecalBarrelImagingHits, ecalBarrelScFiHits, ecalEndcapNHits, ecalEndcapPHits,
              hcalBarrelHits, hcalEndcapNHits, hcalEndcapPHits, hcalEndcapPInsertHits,
              trackSegments] = input;
  auto [outputParticles]     = output;

  // Owns the objects which Pandora refers to, until after the reset below
  PandoraInputMapper mapper(*m_pandora);

  try {
    mapper.addCaloHits(*ecalBarrelImagingHits, pandora::ECAL, pandora::BARREL,
                       m_cfg.ecalBarrelImaging);
    mapper.addCaloHits(*ecalBarrelScFiHits, pandora::DRC_SCINT, pandora::BARREL,
                       m_cfg.ecalBarrelScFi);
    mapper.addCaloHits(*ecalEndcapNHits, pandora::ECAL, pandora::ENDCAP, m_cfg.ecalEndcapN);
    mapper.addCaloHits(*ecalEndcapPHits, pandora::ECAL, pandora::ENDCAP, m_cfg.ecalEndcapP);
    mapper.addCaloHits(*hcalBarrelHits, pandora::HCAL, pandora::BARREL, m_cfg.hcalBarrel);
    mapper.addCaloHits(*hcalEndcapNHits, pandora::HCAL, pandora::ENDCAP, m_cfg.hcalEndcapN);
    mapper.addCaloHits(*hcalEndcapPHits, pandora::HCAL, pandora::ENDCAP, m_cfg.hcalEndcapP);
    mapper.addCaloHits(*hcalEndcapPInsertHits, pandora::HCAL, pandora::ENDCAP,
                       m_cfg.hcalEndcapPInsert);
    mapper.addTracks(*trackSegments, *m_layers);

    PANDORA_THROW_RESULT_IF(pandora::STATUS_CODE_SUCCESS, !=, PandoraApi::ProcessEvent(*m_pandora));
    PandoraOutputMapper::retrievePFOs(*m_pandora, *outputParticles);
  } catch (const pandora::StatusCodeException& e) {
    error("Pandora failed for this event: {}", e.ToString());
  }

  // Always reset, so that a failure does not affect the next event
  require(PandoraApi::Reset(*m_pandora), "reset after an event");

  debug("PandoraPFA produced {} reconstructed particles", outputParticles->size());
}

} // namespace eicrecon
