// Copyright (C) 2022, 2023, Christopher Dilks
// Subject to the terms in the LICENSE file found in the top-level directory.

#include "RichGeo_service.h"

#include <JANA/JException.h>
#include <JANA/Services/JServiceLocator.h>
#include <exception>
#include <gsl/pointers>

#include "services/geometry/dd4hep/DD4hep_service.h"
#include "services/geometry/richgeo/ReadoutGeo.h"
#include "services/log/Log_service.h"

// Services ----------------------------------------------------------
void RichGeo_service::acquire_services(JServiceLocator* srv_locator) {

  // logging service
  auto log_service = srv_locator->get<Log_service>();
  m_log            = log_service->logger("richgeo");

  // DD4Hep geometry service
  auto dd4hep_service = srv_locator->get<DD4hep_service>();
  m_dd4hepGeo         = dd4hep_service->detector();
  m_converter         = dd4hep_service->converter();
}

// ReadoutGeo -----------------------------------------------------------
std::shared_ptr<richgeo::ReadoutGeo> RichGeo_service::GetReadoutGeo(std::string detector_name,
                                                                    std::string readout_class) {
  // initialize, if not yet initialized
  try {
    m_log->debug("Call RichGeo_service::GetReadoutGeo initializer");
    auto initialize = [this, &detector_name, &readout_class]() {
      if (m_dd4hepGeo == nullptr) {
        throw JException("RichGeo_service m_dd4hepGeo==null which should never be!");
      }
      m_readoutGeo = std::make_shared<richgeo::ReadoutGeo>(detector_name, readout_class,
                                                           m_dd4hepGeo, m_converter, m_log);
    };
    std::lock_guard<std::mutex> lock(m_init_lock);
    std::call_once(m_init_readout[detector_name], initialize);
  } catch (std::exception& ex) {
    throw JException(ex.what());
  }
  return m_readoutGeo;
}
