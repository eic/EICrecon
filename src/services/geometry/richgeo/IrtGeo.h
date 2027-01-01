// Copyright (C) 2022, 2023, Christopher Dilks
// Subject to the terms in the LICENSE file found in the top-level directory.

// bind IRT and DD4hep geometries for the RICHes
#pragma once

#include <DD4hep/DetElement.h>
#include <DD4hep/Detector.h>
#include <DD4hep/Objects.h>
#include <DDRec/CellIDPositionConverter.h>
#include <DDRec/DetectorData.h>
#include <IRT/CherenkovDetector.h>
#include <IRT/CherenkovDetectorCollection.h>
#include <IRT/IRT.h>
#include <IRT/ParametricSurface.h>
#include <Math/GenVector/Cartesian3D.h>
#include <Math/GenVector/DisplacementVector3D.h>
#include <TObject.h>
#include <spdlog/logger.h>
#include <gsl/pointers>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

// local
#include "RichGeo.h"

namespace richgeo {
class IrtGeo {
public:
  // constructor: creates IRT-DD4hep bindings using main `Detector` handle `*det_`
  IrtGeo(std::string detName_, gsl::not_null<const dd4hep::Detector*> det_,
         gsl::not_null<const dd4hep::rec::CellIDPositionConverter*> conv_,
         std::shared_ptr<spdlog::logger> log_);
  virtual ~IrtGeo();
  IrtGeo(const IrtGeo&)            = delete;
  IrtGeo& operator=(const IrtGeo&) = delete;

  // access the full IRT geometry
  CherenkovDetectorCollection* GetIrtDetectorCollection() const { return m_irtDetectorCollection; }

protected:
  // protected methods
  virtual void DD4hep_to_IRT() = 0; // given DD4hep geometry, produce IRT geometry
  void
  SetReadoutIDToPositionLambda(); // define the `cell ID -> pixel position` converter, correcting to sensor surface
  void SetRefractiveIndexTable(); // fill table of refractive indices
  // read `VariantParameters` for a vector
  template <class VecT>
  VecT GetVectorFromVariantParameters(dd4hep::rec::VariantParameters* pars, std::string key) const {
    return VecT(pars->get<double>(key + "_x"), pars->get<double>(key + "_y"),
                pars->get<double>(key + "_z"));
  }

  // IRT stores raw pointers but never deletes the objects it is given, nor most of those it
  // allocates itself; therefore `IrtGeo` keeps ownership of them, for as long as the IRT geometry
  // exists. Each object must be registered only once.
  template <class SurfaceT> SurfaceT* OwnSurface(SurfaceT* surface) {
    m_irtSurfaces.emplace_back(surface);
    return surface;
  }
  // own the objects which `CherenkovDetector::CreatePhotonDetectorInstance` allocated for a sensor
  void OwnPhotonDetectorInstance(IRT* irt) {
    m_irtObjects.emplace_back(irt->tail()); // the sensor's own `OpticalBoundary`
    m_irtObjects.emplace_back(irt);
  }

  // inputs
  std::string m_detName;

  // DD4hep geometry handles
  gsl::not_null<const dd4hep::Detector*> m_det;
  dd4hep::DetElement m_detRich;
  dd4hep::Position m_posRich;

  // cell ID conversion
  gsl::not_null<const dd4hep::rec::CellIDPositionConverter*> m_converter;
  std::unordered_map<int, richgeo::Sensor> m_sensor_info; // sensor ID -> sensor info

  // IRT geometry handles
  CherenkovDetectorCollection* m_irtDetectorCollection{};
  CherenkovDetector* m_irtDetector{};

  // logger
  std::shared_ptr<spdlog::logger> m_log;

private:
  // objects referred to by the IRT geometry; destroyed after the body of `~IrtGeo`
  std::vector<std::unique_ptr<ParametricSurface>> m_irtSurfaces;
  std::vector<std::unique_ptr<TObject>> m_irtObjects;

  // set all geometry handles
  void Bind();
};
} // namespace richgeo
