# Automatically set plugin name the same as the directory name
get_filename_component(TEST_NAME ${CMAKE_CURRENT_LIST_DIR} NAME)

# These tests can use the Catch2-provided main
add_executable(
  ${TEST_NAME}
  algorithmsInit.cc
  calorimetry_CalorimeterIslandCluster.cc
  calorimetry_ImagingTopoCluster.cc
  tracking_SiliconSimpleCluster.cc
  calorimetry_CalorimeterHitDigi.cc
  calorimetry_CalorimeterClusterRecoCoG.cc
  calorimetry_CalorimeterClusterShape.cc
  calorimetry_HEXPLIT.cc
  calorimetry_CalorimeterTruthClustering.cc
  digi_EICROCDigitization.cc
  fardetectors_FarDetectorTransportationPostML.cc
  digi_PulseGeneration.cc
  meta_SubDivide.cc
  digi_CALOROCDigitization.cc
  calorimetry_CalorimeterCALOROCReco.cc
  calorimetry_EnergyPositionClusterMerger.cc
  calorimetry_TruthEnergyPositionClusterMerger.cc
  tracking_MPGDHitReconstruction.cc
  tracking_TrackerHitReconstruction.cc
  tracking_ActsDD4hepDetector.cc
  digi_MPGDTrackerDigi.cc
  digi_SiliconTrackerDigi.cc
  digi_SiliconChargeSharing.cc
  interfaces_BestAssociation.cc
  interfaces_UniqueIDGenSvc.cc
  tracking_B0TrackSeeding.cc
  tracking_TrackParamTruthInit.cc
  tracking_TrackSeeding.cc
  tracking_EventT0FromVertex.cc
  tracking_ParticleHypothesisFromPdg.cc
  pid_MergeTracks.cc
  particle_ChargedCandidateMaker.cc
  particle_flow_CaloRemnantCombiner.cc
  particle_flow_TrackProtoClusterMatchPromoter.cc
  pid_MatchToRICHPID.cc
  pid_MergeParticleID.cc
  pid_lut_PIDLookup.cc
  meta_Cloner.cc
  meta_CopyLinks.cc
  meta_SortSubsetCollection.cc
  podio_CollectionMatching.cc
  reco_ChargedLambdaReconstruction.cc
  reco_ClustersToParticles.cc
  reco_InclusiveKinematicsESigma.cc
  reco_InclusiveKinematicsElectron.cc
  reco_InclusiveKinematicsTruth.cc
  reco_ScatteredElectronsTruth.cc
  calorimetry_CalorimeterCALOROCRecoLRMerger.cc)

# Add Acts version definitions to test executable
target_compile_definitions(
  ${TEST_NAME} PRIVATE "Acts_VERSION_MAJOR=${Acts_VERSION_MAJOR}"
                       "Acts_VERSION_MINOR=${Acts_VERSION_MINOR}")

# Explicit linking to podio::podio is needed due to
# https://github.com/JeffersonLab/JANA2/issues/151
target_link_libraries(
  ${TEST_NAME}
  PRIVATE Catch2::Catch2WithMain
          algorithms_interfaces_library
          algorithms_calorimetry_library
          algorithms_fardetectors_library
          algorithms_particle_flow_library
          algorithms_pid_library
          algorithms_pid_lut_library
          algorithms_reco_library
          algorithms_digi_library
          algorithms_tracking_library
          evaluator_library
          particle_service_library
          pid_lut_library
          podio::podio
          podio::podioIO)

# Install executable
install(TARGETS ${TEST_NAME} DESTINATION bin)

add_test(
  NAME t_${TEST_NAME}
  COMMAND
    env LLVM_PROFILE_FILE=${TEST_NAME}.profraw
    LD_LIBRARY_PATH=${CMAKE_BINARY_DIR}/src/algorithms/interfaces:${CMAKE_BINARY_DIR}/src/algorithms/tracking:${CMAKE_BINARY_DIR}/src/algorithms/calorimetry:${CMAKE_BINARY_DIR}/src/algorithms/pid:${CMAKE_BINARY_DIR}/src/algorithms/fardetectors:${CMAKE_BINARY_DIR}/src/algorithms/pid_lut:${CMAKE_BINARY_DIR}/src/algorithms/digi:${CMAKE_BINARY_DIR}/src/algorithms/reco:${CMAKE_BINARY_DIR}/src/services/evaluator:${CMAKE_BINARY_DIR}/src/services/pid_lut:${CMAKE_BINARY_DIR}/src/services/particle:$ENV{LD_LIBRARY_PATH}
    $<TARGET_FILE:${TEST_NAME}>)
