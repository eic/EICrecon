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
  tracking_ActsGeometryProvider.cc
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

# Pandora is an optional dependency
if(PandoraSDK_FOUND AND LCContent_FOUND)
  target_sources(${TEST_NAME} PRIVATE pandora_PandoraPFA.cc)
  target_compile_definitions(
    ${TEST_NAME}
    PRIVATE
      PANDORA_TEST_SETTINGS="${PROJECT_SOURCE_DIR}/src/algorithms/pandora/data/PandoraPFASettings.xml"
  )
  target_link_libraries(${TEST_NAME} PRIVATE algorithms_pandora_library)
endif()

# Install executable
install(TARGETS ${TEST_NAME} DESTINATION bin)

add_test(NAME t_${TEST_NAME} COMMAND env LLVM_PROFILE_FILE=${TEST_NAME}.profraw
                                     $<TARGET_FILE:${TEST_NAME}>)
