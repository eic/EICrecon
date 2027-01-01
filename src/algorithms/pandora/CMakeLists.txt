set(PLUGIN_NAME "algorithms_pandora")

# Function creates ${PLUGIN_NAME}_plugin and ${PLUGIN_NAME}_library targets
# Setting default includes, libraries and installation paths
plugin_add(${PLUGIN_NAME} WITH_SHARED_LIBRARY WITHOUT_PLUGIN)

# The macro grabs sources as *.cc *.cpp *.c and headers as *.h *.hh *.hpp Then
# correctly sets sources for ${_name}_plugin and ${_name}_library targets Adds
# headers to the correct installation directory
plugin_glob_all(${PLUGIN_NAME})

# Find dependencies
plugin_add_algorithms(${PLUGIN_NAME})
plugin_add_event_model(${PLUGIN_NAME})

# Add libraries (same as target_include_directories but for both plugin and
# library)
plugin_link_libraries(
  ${PLUGIN_NAME} PandoraPFA::PandoraSDK LCContent::LCContent DD4hep::DDRec
  particle_service_library)

# Default Pandora settings, and the directory where they are found at run time
set(PANDORA_SETTINGS_SUBDIR ${CMAKE_PROJECT_NAME}/pandora)
target_compile_definitions(
  ${PLUGIN_NAME}_library
  PRIVATE
    PANDORA_SETTINGS_DIR="${CMAKE_INSTALL_FULL_DATADIR}/${PANDORA_SETTINGS_SUBDIR}"
)
install(FILES data/PandoraPFASettings.xml
        DESTINATION ${CMAKE_INSTALL_DATADIR}/${PANDORA_SETTINGS_SUBDIR})
