// Copyright 2023, Alex Jentsch
// Subject to the terms in the LICENSE file found in the top-level directory.
//
//

#include <Evaluator/DD4hepUnits.h>
#include <JANA/JApplicationFwd.h>
#include <JANA/Utils/JTypeInfo.h>
#include <string>
#include <vector>
#include <edm4eic/unit_system.h>

#include "algorithms/fardetectors/MatrixTransferStaticConfig.h"
#include "extensions/jana/JOmniFactoryGeneratorT.h"
#include "factories/digi/SiliconTrackerDigi_factory.h"
#include "factories/fardetectors/MatrixTransferStatic_factory.h"
#include "factories/tracking/TrackerHitReconstruction_factory.h"
#include "factories/reco/TransformLocalFFFrameToLabFrame_factory.h"

extern "C" {
void InitPlugin(JApplication* app) {
  InitJANAPlugin(app);
  using namespace eicrecon;

  //Digitized hits, especially for thresholds
  app->Add(new JOmniFactoryGeneratorT<SiliconTrackerDigi_factory>(
      "ForwardOffMTrackerRawHits", {"EventHeader", "ForwardOffMTrackerHits"},
      {"ForwardOffMTrackerRawHits", "ForwardOffMTrackerRawHitLinks",
       "ForwardOffMTrackerRawHitAssociations"},
      {
          .threshold      = 10.0 * dd4hep::keV,
          .timeResolution = 30 * edm4eic::unit::ps,
      },
      app));

  app->Add(new JOmniFactoryGeneratorT<TrackerHitReconstruction_factory>(
      "ForwardOffMTrackerRecHits", {"ForwardOffMTrackerRawHits"}, {"ForwardOffMTrackerRecHits"},
      {
          .timeResolution = 30 * edm4eic::unit::ps,
      },
      app));

  app->Add(new JOmniFactoryGeneratorT<MatrixTransferStatic_factory>(
      "ForwardOffMRecParticles", {"MCParticles", "ForwardOffMTrackerRecHits"},
      {"ForwardOffMRecParticles"},
      {
          .matrix_configs = {{
              .nomMomentum = 130.0,

              .aX =
                  {
                      {2.08344, 5.37571},
                      {0.188756, -2.90941},
                  },

              .aY =
                  {
                      {-0.977013, -35.7785},
                      {-0.0812252, -2.86315},
                  },

              .local_x_offset       = -1032.2,
              .local_y_offset       = 0.00462829,
              .local_x_slope_offset = -59.7363,
              .local_y_slope_offset = -0.0030213,

          }},

          .hit1detector = "ForwardOffMTracker_station_1",
          .hit1layer    = 1,
          .hit2detector = "ForwardOffMTracker_station_4",
          .hit2layer    = 1,

          .readout = "ForwardOffMTrackerHits",
      },
      app));

  app->Add(new JOmniFactoryGeneratorT<TransformLocalFFFrameToLabFrame_factory>(
      "ForwardOffMRecLabFrameParticles", {"ForwardOffMRecParticles"},
      {"ForwardOffMRecLabFrameParticles"}, {}, app));
}
}
