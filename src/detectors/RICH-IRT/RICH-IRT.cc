// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024, 2025, 2026, Alexander Kiselev

#if IRT2_VERSION_MAJOR > 2 || (IRT2_VERSION_MAJOR == 2 && IRT2_VERSION_MINOR >= 2)

#include <DD4hep/DetElement.h>
#include <DD4hep/Detector.h>
#include <DD4hep/Volumes.h>
#include <Evaluator/DD4hepUnits.h>
#include <IRT2/CherenkovDetector.h>
#include <IRT2/CherenkovDetectorCollection.h>
#include <IRT2/CherenkovRadiator.h>
#include <IRT2/ParametricSurface.h>
#include <JANA/JApplication.h>
#include <JANA/JApplicationFwd.h>
#include <JANA/JException.h>
#include <JANA/Utils/JTypeInfo.h>
#include <TGeoVolume.h>
#include <TString.h>
#include <TVector3.h>
#include <cctype>
#include <edm4eic/TrackPoint.h>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>
#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <gsl/pointers>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "algorithms/pid/IrtInterfaceConfig.h"
// ACTS projection algorithm configuration;
#include "algorithms/tracking/TrackPropagationConfig.h"
// JANA;
#include "extensions/jana/JOmniFactoryGeneratorT.h"
// Factories;
#include "factories/tracking/TrackPropagation_factory.h"
#include "global/pid/IrtInterface_factory.h"
// DD4HEP geometry services;
#include "services/geometry/dd4hep/DD4hep_service.h"

using json = nlohmann::json;

// Have to start hardcoding known RICH detectors in some way, before trying
// to pull their configuration data out; for the time being the list is:
//
// PFRICH: ePIC backward proximity focusing RICH
//  DRICH: ePIC forward dual radiator RICH
//
static const std::vector<std::string> RICHes = {"DRICH", "PFRICH"};

using namespace eicrecon;

extern "C" {
void InitPlugin(JApplication* app) {
  InitJANAPlugin(app);

  auto dd4hep_service = app->GetService<DD4hep_service>();
  auto det            = dd4hep_service->detector();

  // Loop through all known RICH detectors handled by IRT 2.0 algorithm through this plugin;
  for (const auto& RICH : RICHes) {
    // First a sanity cross-check: detector with this name should be present in the geometry;
    {
      bool exists = false;

      // FIXME: is there a way to poll a detector existence without a segfault?;
      // For now resort to using a loop; assume RICH detector category is "tracker"
      // (it presently is); FIXME: may want to loop through all types?;
      for (const auto& detElem : det->detectors("tracker")) {
        if (RICH == detElem.volume()->GetName()) {
          exists = true;
          break;
        }
      } //for detElem

      // Detector was not present in the geometry -> throw error
      if (!exists) {
        continue;
      }
    }

    // Check command line options; expect a "config" key with a JSON configuration file name;
    {
      std::string rich_lowercase = RICH;
      std::ranges::transform(rich_lowercase.begin(), rich_lowercase.end(), rich_lowercase.begin(),
                             ::tolower);
      static std::map<std::string, std::string> config_files;
      std::string& config_file = config_files[RICH];
      config_file              = std::format("calibrations/irt2/{}-reco_v2.json", rich_lowercase);
      app->SetDefaultParameter(std::format("{}:config", RICH), config_file,
                               std::format("Path to config file for {}", RICH));

      if (config_file.empty()) {
        throw JException("RICH detector '%s' requires a config file", RICH.c_str());
      }

      IrtConfig config;
      config.m_detector_name         = RICH;
      config.m_json_config_file_name = config_file;

      // Import JSON configuration file; sanity checks for several keys which are supposed
      // to be present; FIXME: add warning / error printouts;
      {
        std::ifstream fcfg(config_file);
        if (!fcfg) {
          throw JException("RICH detector '%s' cannot open config file '%s'", RICH.c_str(),
                           config_file.c_str());
        }
        auto json_config = json::parse(fcfg);
        // For less typing;
        json* jptr = &json_config;

        // An entry describing a nominal acceptance should be present;
        if (jptr->find("Acceptance") == jptr->end()) {
          throw JException("RICH detector '%s' config missing 'Acceptance' section", RICH.c_str());
        }
        {
          const auto& aconfig = (*jptr)["Acceptance"];

          if (aconfig.find("eta-min") == aconfig.end() ||
              aconfig.find("eta-max") == aconfig.end()) {
            throw JException(
                "RICH detector '%s' config missing 'eta-min' or 'eta-max' in Acceptance section",
                RICH.c_str());
          }

          config.m_eta_min = aconfig["eta-min"].template get<double>();
          config.m_eta_max = aconfig["eta-max"].template get<double>();
          // FIXME: it will for now (and perhaps forever) be assumed that these min
          // and max values have the same sign (and are therefore usable to identify
          // what endcap the detector belongs to);
          if (config.m_eta_min * config.m_eta_max < 0.0) {
            throw JException(
                "RICH detector '%s' eta-min and eta-max must have same sign, got %f and %f",
                RICH.c_str(), config.m_eta_min, config.m_eta_max);
          }
        }

        // And a group of entries describing various radiator parameters;
        if (jptr->find("Radiators") == jptr->end()) {
          throw JException("RICH detector '%s' config missing 'Radiators' section", RICH.c_str());
        }
        const auto& rconfig = (*jptr)["Radiators"];

        // Obtain a handle to a Cherenkov detector optics configuration;
        {
          auto* irt_geometry = IRT2::CherenkovDetectorCollection::Instance();
          if (irt_geometry == nullptr) {
            throw JException(
                "RICH detector '%s' failed to get CherenkovDetectorCollection instance",
                RICH.c_str());
          }

          auto* cdet = irt_geometry->GetDetector(RICH.c_str());
          if (cdet == nullptr) {
            throw JException("RICH detector '%s' not found in IRT geometry collection",
                             RICH.c_str());
          }

          //
          // Everything is fine, proceed with the essential part;
          //

          // Track propagation config;
          TrackPropagationConfig track_cfg;

          // Eventually do all this in a proper way: consider all sectors, and make use
          // of eta boundaries to define a Z-range for a particular radiator; reorder radiators in Z if needed;
          std::map<double, std::pair<double, double>> disks;

          for (auto [name, radiator] : cdet->Radiators()) {
            // There should be an entry in JSON file; skip otherwise;
            if (rconfig.find(name.Data()) == rconfig.end()) {
              continue;
            }

            const auto& rrconfig = rconfig[name.Data()];
            // FIXME: per default assume that all defined radiators participate in ring imaging?;
            if (rrconfig.find("imaging") != rrconfig.end() &&
                rrconfig["imaging"].template get<std::string>() == "no") {
              continue;
            }

            // Well, this option which instructs ACTS where to build track projections must be present;
            if (rrconfig.find("acts-planes") == rrconfig.end()) {
              continue;
            }

            unsigned numPlanes = rrconfig["acts-planes"].template get<int>();
            if (numPlanes == 0) {
              throw JException("RICH detector '%s' radiator '%s' has zero acts-planes",
                               RICH.c_str(), name.Data());
            }

            double theta_min = 2 * std::atan(exp(-config.m_eta_min));
            double theta_max = 2 * std::atan(exp(-config.m_eta_max));

            // Estimate a required Z-range;
            double zmin = 0.0;
            double zmax = 0.0;
            for (unsigned iq = 0; iq < 2; iq++) {
              double theta = iq != 0 ? theta_max : theta_min;
              TVector3 x0(0, 0, 0);
              TVector3 n0(0.0, sin(theta), cos(theta));
              TVector3 from;
              TVector3 to;
              unsigned isec = cdet->GetSector(n0);

              auto* sf = radiator->GetFrontSide(isec);
              auto* sr = radiator->GetRearSide(isec);

              // FIXME: may want to check return codes?;
              [[maybe_unused]] bool bf = sf->GetCrossing(x0, n0, &from, false);
              [[maybe_unused]] bool br = sr->GetCrossing(x0, n0, &to, false);

              double zf = from.Z();
              double zr = to.Z();
              if (iq == 0 || fabs(zf) < fabs(zmin)) {
                zmin = zf;
              }
              if (iq == 0 || fabs(zr) > fabs(zmax)) {
                zmax = zr;
              }
            } //for iq

            // "+1": avoid a "coordinate at the boundary condition"; essentially make 'numPlanes'
            // bins and use bin centers;
            double zmid = (zmin + zmax) / 2 * dd4hep::mm;
            double step = fabs(zmax - zmin) / (numPlanes + 1) * dd4hep::mm;

            for (unsigned i = 0; i < numPlanes; i++) {
              auto zCoord =
                  zmid + step * (static_cast<int>(i) - (static_cast<int>(numPlanes) - 1) / 2.);
              double rmin = fabs(zCoord * tan(theta_min));
              double rmax = fabs(zCoord * tan(theta_max));
              if (rmax < rmin) {
                std::swap(rmin, rmax);
              }

              // Yes, prefer to order in ascending fabs(z) order in both endcaps; FIXME: implicitly assume
              // all these coordinates are >0 in the hadron-going endcap and <0 in the electron-going one;
              disks[fabs(zCoord)] = std::make_pair(rmin, rmax);
            } //for i
          } //for radiators

          const char* tag = config.m_eta_min > 0.0 ? "ForwardRICH_ID" : "BackwardRICH_ID";
          // Will be ordered along the track direction (assuming IP is the origin),
          // no matter ACTS performs reordering internally or not;
          for (auto disk : disks) {
            double z    = (config.m_eta_min > 0.0 ? 1.0 : -1.0) * disk.first;
            double rmin = disk.second.first;
            double rmax = disk.second.second;

            track_cfg.target_surfaces.emplace_back(
                eicrecon::DiscSurfaceConfig{.id = tag, .zmin = z, .rmin = rmin, .rmax = rmax});
          } //for disk

          // FIXME: this should be fine?;
          track_cfg.filter_surfaces.push_back(track_cfg.target_surfaces.back());

          // FIXME: may not be a good idea for dRICH;
          track_cfg.track_point_cut =
              std::function<bool(edm4eic::TrackPoint)>([](edm4eic::TrackPoint) { return true; });

          // Eventually define the factories and collections to be used;
          {
            TString RICHstr(RICH);
            TString RICHtracks = RICHstr + "Tracks";

            // Charged particle track projections;
            app->Add(new JOmniFactoryGeneratorT<TrackPropagation_factory>(
                RICHtracks.Data(),
                {"CentralCKFTracks", "CentralCKFActsTrackStates", "CentralCKFActsTracks"},
                {RICHtracks.Data()}, track_cfg, app));

            // A unified IRT 2.1 algorithm; FIXME: split digitization step off later;
            app->Add(new JOmniFactoryGeneratorT<IrtInterface_factory>(
                (RICHstr + "IrtInterface").Data(),
                {"EventHeader", "MCParticles", "CentralCKFTracks", "CentralCKFTrackLinks",
                 RICHtracks.Data(), (RICHstr + "Hits").Data()},
                {(RICHstr + "IrtRadiatorInfo").Data(), (RICHstr + "IrtParticles").Data()}, config,
                app));
          }
        }
      }
    }
  } //for RICH
}
}

#endif
