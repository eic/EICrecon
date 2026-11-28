# Ensure GNU filesystem layout
include(GNUInstallDirs)

# Install RPATH of a target installed to _install_dir (relative to the prefix):
# the EICrecon library and plugin directories, relative to the target ($ORIGIN),
# so that a moved installation still finds them. Paths of external dependencies
# are added by CMAKE_INSTALL_RPATH_USE_LINK_PATH.
function(eicrecon_relative_install_rpath _target _install_dir)
  cmake_path(
    ABSOLUTE_PATH
    _install_dir
    BASE_DIRECTORY
    "${CMAKE_INSTALL_PREFIX}"
    NORMALIZE
    OUTPUT_VARIABLE
    _from)
  set(_rpath)
  foreach(_dir ${PLUGIN_LIBRARY_OUTPUT_DIRECTORY} ${PLUGIN_OUTPUT_DIRECTORY})
    cmake_path(
      ABSOLUTE_PATH
      _dir
      BASE_DIRECTORY
      "${CMAKE_INSTALL_PREFIX}"
      NORMALIZE
      OUTPUT_VARIABLE
      _to)
    file(RELATIVE_PATH _relative "${_from}" "${_to}")
    if(_relative STREQUAL "")
      list(APPEND _rpath "$ORIGIN")
    else()
      list(APPEND _rpath "$ORIGIN/${_relative}")
    endif()
  endforeach()
  set_target_properties(${_target} PROPERTIES INSTALL_RPATH "${_rpath}")
endfunction()

# Sets up properties common for plugin "library" library or "plugin" library
macro(_plugin_common_target_properties _target)
  target_include_directories(
    ${_target}
    PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/src>
           $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/${PROJECT_NAME}>)
  target_include_directories(${_target} SYSTEM PUBLIC ${JANA_INCLUDE_DIR})
  target_link_libraries(
    ${_target}
    PUBLIC ${JANA_LIB} podio::podio podio::podioRootIO spdlog::spdlog
    PRIVATE fmt::fmt Microsoft.GSL::GSL)

  target_compile_definitions(
    ${_target}
    PRIVATE "JANA_VERSION_MAJOR=${JANA_VERSION_MAJOR}"
            "JANA_VERSION_MINOR=${JANA_VERSION_MINOR}"
            "JANA_VERSION_PATCH=${JANA_VERSION_PATCH}")
endmacro()

# Common macro to add plugins
macro(plugin_add _name)

  # Default to plugin without library
  set(${_name}_WITH_LIBRARY OFF)
  set(${_name}_WITH_PLUGIN ON)

  # Check if build with library
  foreach(arg IN ITEMS ${ARGN})
    if(${arg} STREQUAL "WITH_STATIC_LIBRARY")
      set(${_name}_WITH_LIBRARY ON)
      set(${_name}_LIBRARY_TYPE STATIC)
    endif()
    if(${arg} STREQUAL "WITH_SHARED_LIBRARY")
      set(${_name}_WITH_LIBRARY ON)
      set(${_name}_LIBRARY_TYPE SHARED)
    endif()
    if(${arg} STREQUAL "WITHOUT_PLUGIN")
      set(${_name}_WITH_PLUGIN OFF)
    endif()
  endforeach()

  # Define plugin
  if(${_name}_WITH_PLUGIN)
    add_library(${_name}_plugin SHARED)

    _plugin_common_target_properties(${_name}_plugin)

    set_target_properties(
      ${_name}_plugin
      PROPERTIES PREFIX ""
                 OUTPUT_NAME "${_name}"
                 SUFFIX ".so"
                 LINK_WHAT_YOU_USE "${CMAKE_LINK_WHAT_YOU_USE}")

    # Install plugin
    eicrecon_relative_install_rpath(${_name}_plugin ${PLUGIN_OUTPUT_DIRECTORY})
    install(
      TARGETS ${_name}_plugin
      EXPORT EICreconTargets
      DESTINATION ${PLUGIN_OUTPUT_DIRECTORY})
  endif(${_name}_WITH_PLUGIN)

  # Define library
  if(${_name}_WITH_LIBRARY)
    add_library(${_name}_library ${${_name}_LIBRARY_TYPE} "")

    _plugin_common_target_properties(${_name}_library)

    if(${_name}_LIBRARY_TYPE STREQUAL "STATIC")
      set(suffix ".a")
    endif()
    if(${_name}_LIBRARY_TYPE STREQUAL "SHARED")
      set(suffix ".so")
    endif()
    set_target_properties(
      ${_name}_library
      PROPERTIES PREFIX "lib"
                 OUTPUT_NAME "${_name}"
                 SUFFIX ${suffix}
                 LINK_WHAT_YOU_USE "${CMAKE_LINK_WHAT_YOU_USE}")

    # Install library
    eicrecon_relative_install_rpath(${_name}_library
                                    ${PLUGIN_LIBRARY_OUTPUT_DIRECTORY})
    install(
      TARGETS ${_name}_library
      EXPORT EICreconTargets
      DESTINATION ${PLUGIN_LIBRARY_OUTPUT_DIRECTORY})
  endif(${_name}_WITH_LIBRARY)

  if(${_name}_WITH_LIBRARY AND ${_name}_WITH_PLUGIN)
    # Ensure that whenever a plugin is loaded its library is loaded as well
    if(CXX_LINKER_HAS_no_as_needed)
      target_link_libraries(
        ${_name}_plugin PRIVATE $<LINK_LIBRARY:NO_AS_NEEDED,${_name}_library>)
    else()
      target_link_libraries(${_name}_plugin PRIVATE ${_name}_library)
    endif()
  endif()
endmacro()

# add_dependencies for both a plugin and a library
macro(plugin_add_dependencies _name)
  if(${_name}_WITH_PLUGIN)
    add_dependencies(${_name}_plugin ${ARGN})
  endif(${_name}_WITH_PLUGIN)

  if(${_name}_WITH_LIBRARY)
    add_dependencies(${_name}_library ${ARGN})
  endif(${_name}_WITH_LIBRARY)
endmacro()

# target_link_libraries for both a plugin and a library (PRIVATE visibility for
# plugins and PUBLIC visibility for libraries). Do not include visibility
# keywords (PUBLIC/PRIVATE/INTERFACE) in the arguments
macro(plugin_link_libraries _name)
  if(${_name}_WITH_PLUGIN)
    target_link_libraries(${_name}_plugin PRIVATE ${ARGN})
  endif(${_name}_WITH_PLUGIN)

  if(${_name}_WITH_LIBRARY)
    target_link_libraries(${_name}_library PUBLIC ${ARGN})
  endif(${_name}_WITH_LIBRARY)
endmacro()

# target_include_directories for both a plugin and a library
macro(plugin_include_directories _name)
  if(${_name}_WITH_PLUGIN)
    target_include_directories(${_name}_plugin ${ARGN})
  endif(${_name}_WITH_PLUGIN)

  if(${_name}_WITH_LIBRARY)
    target_include_directories(${_name}_library ${ARGN})
  endif(${_name}_WITH_LIBRARY)
endmacro()

# runs target_sources both for library and a plugin
macro(plugin_sources _name)
  # This is needed as this is a macro (see cmake macro documentation)
  set(SOURCES ${ARGN})

  # Add sources to plugin
  target_sources(${_name}_plugin PRIVATE ${SOURCES})

  if(${_name}_WITH_LIBRARY)
    # Library don't need <plugin_name>.cc in library
    set(PLUGIN_CC_FILE ${_name}.cc)
    get_filename_component(
      PLUGIN_CC_FILE "${CMAKE_CURRENT_LIST_DIR}/${PLUGIN_CC_FILE}" ABSOLUTE)
    list(REMOVE_ITEM SOURCES ${PLUGIN_CC_FILE})

    # Add sources to library
    target_sources(${_name}_library PRIVATE ${SOURCES})
  endif(${_name}_WITH_LIBRARY)
endmacro()

# installs headers in current directory
macro(plugin_headers_only _name)
  # get all headers
  file(GLOB HEADER_FILES CONFIGURE_DEPENDS *.h *.hh *.hpp)

  # We need plugin relative path for correct headers installation (FIXME cmake
  # 3.20: cmake_path)
  file(RELATIVE_PATH PLUGIN_RELATIVE_PATH ${PROJECT_SOURCE_DIR}/src
       ${CMAKE_CURRENT_SOURCE_DIR})

  # FIXME cmake 3.23: define FILE_SET on target_sources
  install(
    FILES ${HEADER_FILES}
    DESTINATION
      ${CMAKE_INSTALL_INCLUDEDIR}/${PROJECT_NAME}/${PLUGIN_RELATIVE_PATH})
endmacro()

# The macro grabs sources as *.cc *.cpp *.c and headers as *.h *.hh *.hpp Then
# correctly sets sources for ${_name}_plugin and ${_name}_library targets Adds
# headers to the correct installation directory
macro(plugin_glob_all _name)

  # But... GLOB here makes this file just hot pluggable
  file(GLOB LIB_SRC_FILES CONFIGURE_DEPENDS *.cc *.cpp *.c)
  if(${_name}_WITH_LIBRARY)
    file(GLOB PLUGIN_SRC_FILES CONFIGURE_DEPENDS ${_name}.cc)
  else()
    file(GLOB PLUGIN_SRC_FILES CONFIGURE_DEPENDS *.cc *.cpp *.c)
  endif()
  file(GLOB HEADER_FILES CONFIGURE_DEPENDS *.h *.hh *.hpp)

  # We need plugin relative path for correct headers installation (FIXME cmake
  # 3.20: cmake_path)
  file(RELATIVE_PATH PLUGIN_RELATIVE_PATH ${PROJECT_SOURCE_DIR}/src
       ${CMAKE_CURRENT_SOURCE_DIR})

  # Add sources to plugin
  if(TARGET ${_name}_plugin)
    target_sources(${_name}_plugin PRIVATE ${PLUGIN_SRC_FILES})
  endif()

  # FIXME cmake 3.23: define FILE_SET on target_sources
  install(
    FILES ${HEADER_FILES}
    DESTINATION
      ${CMAKE_INSTALL_INCLUDEDIR}/${PROJECT_NAME}/${PLUGIN_RELATIVE_PATH})

  if(${_name}_WITH_LIBRARY)
    # Library don't need <plugin_name>.cc but Plugin does
    set(PLUGIN_CC_FILE ${_name}.cc)

    # Make the path absolute as GLOB files will be absolute paths
    get_filename_component(
      PLUGIN_CC_FILE_ABS "${CMAKE_CURRENT_LIST_DIR}/${PLUGIN_CC_FILE}" ABSOLUTE)

    # Remove plugin.cc file from libraries
    list(REMOVE_ITEM LIB_SRC_FILES ${PLUGIN_CC_FILE_ABS})

    # Finally add sources to library
    target_sources(${_name}_library PRIVATE ${LIB_SRC_FILES})

    # Debug output if needed
    message(VERBOSE
            "plugin_glob_all:${_name}: PLUGIN_CC_FILE   ${PLUGIN_CC_FILE}")
  endif(${_name}_WITH_LIBRARY)

  # Debug output if needed
  message(VERBOSE "plugin_glob_all:${_name}: LIB_SRC_FILES    ${LIB_SRC_FILES}")
  message(VERBOSE
          "plugin_glob_all:${_name}: PLUGIN_SRC_FILES ${PLUGIN_SRC_FILES}")
  message(VERBOSE "plugin_glob_all:${_name}: HEADER_FILES     ${HEADER_FILES}")
  message(VERBOSE
          "plugin_glob_all:${_name}: PLUGIN_RLTV_PATH ${PLUGIN_RELATIVE_PATH}")

endmacro()

# Adds algorithms for a plugin
macro(plugin_add_algorithms _name)

  if(NOT algorithms_FOUND)
    find_package(algorithms ${algorithms_VERSION_MIN} REQUIRED)
  endif()

  if(${_name}_WITH_LIBRARY)
    target_compile_definitions(
      ${_name}_library
      PRIVATE "algorithms_VERSION_MAJOR=${algorithms_VERSION_MAJOR}"
              "algorithms_VERSION_MINOR=${algorithms_VERSION_MINOR}")
  endif()
  if(${_name}_WITH_PLUGIN)
    target_compile_definitions(
      ${_name}_plugin
      PRIVATE "algorithms_VERSION_MAJOR=${algorithms_VERSION_MAJOR}"
              "algorithms_VERSION_MINOR=${algorithms_VERSION_MINOR}")
  endif()

  plugin_link_libraries(${_name} algorithms::algocore)

endmacro()

# Adds dd4hep for a plugin
macro(plugin_add_dd4hep _name)

  if(NOT DD4hep_FOUND)
    find_package(DD4hep ${DD4hep_VERSION_MIN} REQUIRED COMPONENTS DDCore DDRec)
  endif()

  plugin_link_libraries(${_name} DD4hep::DDCore DD4hep::DDRec)

endmacro()

# Adds Eigen3 for a plugin
macro(plugin_add_eigen3 _name)

  if(NOT Eigen3_FOUND)
    find_package(Eigen3 ${Eigen3_VERSION_MIN} REQUIRED)
  endif()

  plugin_link_libraries(${_name} Eigen3::Eigen)

endmacro()

# Adds ACTS tracking package for a plugin
macro(plugin_add_acts _name)

  if(NOT Acts_FOUND)
    find_package(
      Acts REQUIRED
      COMPONENTS Core PluginDD4hep PluginJson
      OPTIONAL_COMPONENTS PluginEDM4hep PluginPodio)
    set(Acts_VERSION
        "${Acts_VERSION_MAJOR}.${Acts_VERSION_MINOR}.${Acts_VERSION_PATCH}")
    if(${Acts_VERSION} VERSION_LESS ${Acts_VERSION_MIN})
      message(
        FATAL_ERROR
          "Acts version ${Acts_VERSION_MIN} or higher required, but ${Acts_VERSION} found"
      )
    endif()
  endif()

  # Get ActsExamples base
  get_target_property(ActsCore_LOCATION Acts::Core LOCATION)
  get_filename_component(ActsCore_PATH ${ActsCore_LOCATION} DIRECTORY)

  # Add libraries (works same as target_include_directories)
  plugin_link_libraries(
    ${_name}
    Acts::Core
    Acts::PluginDD4hep
    Acts::PluginJson
    $<TARGET_NAME_IF_EXISTS:Acts::PluginEDM4hep>
    $<TARGET_NAME_IF_EXISTS:Acts::PluginPodio>
    ${ActsCore_PATH}/${CMAKE_SHARED_LIBRARY_PREFIX}ActsExamplesFramework${CMAKE_SHARED_LIBRARY_SUFFIX}
  )
  if(${_name}_WITH_LIBRARY)
    target_compile_definitions(
      ${_name}_library PRIVATE "Acts_VERSION_MAJOR=${Acts_VERSION_MAJOR}"
                               "Acts_VERSION_MINOR=${Acts_VERSION_MINOR}")
  endif()
  if(${_name}_WITH_PLUGIN)
    target_compile_definitions(
      ${_name}_plugin PRIVATE "Acts_VERSION_MAJOR=${Acts_VERSION_MAJOR}"
                              "Acts_VERSION_MINOR=${Acts_VERSION_MINOR}")
  endif()

endmacro()

# Adds IRT PID reconstruction package for a plugin
macro(plugin_add_irt _name)

  if(NOT IRT_FOUND)
    find_package(IRT ${IRT_VERSION_MIN} REQUIRED)
  endif()

  # FIXME: IRTConfig.cmake sets INTERFACE_INCLUDE_DIRECTORIES to
  # <prefix>/include/IRT instead of <prefix>/include, allowing for short-form
  # #include <CherenkovDetector.h>
  get_target_property(IRT_INTERFACE_INCLUDE_DIRECTORIES IRT
                      INTERFACE_INCLUDE_DIRECTORIES)
  list(TRANSFORM IRT_INTERFACE_INCLUDE_DIRECTORIES REPLACE "/IRT$" "")
  list(REMOVE_DUPLICATES IRT_INTERFACE_INCLUDE_DIRECTORIES)
  set_target_properties(IRT PROPERTIES INTERFACE_INCLUDE_DIRECTORIES
                                       "${IRT_INTERFACE_INCLUDE_DIRECTORIES}")

  plugin_link_libraries(${_name} IRT)

endmacro()

# Adds IRT PID reconstruction package for a plugin
macro(plugin_add_irt2 _name)

  if(NOT IRT2_FOUND)
    find_package(IRT2 ${IRT2_VERSION_MIN})
    if(IRT2_FOUND)
      if(${_name}_WITH_LIBRARY)
        target_compile_definitions(
          ${PLUGIN_NAME}_library
          PRIVATE "IRT2_VERSION_MAJOR=${IRT2_VERSION_MAJOR}"
                  "IRT2_VERSION_MINOR=${IRT2_VERSION_MINOR}"
                  "IRT2_VERSION_PATCH=${IRT2_VERSION_PATCH}")
      endif()
      if(${_name}_WITH_PLUGIN)
        target_compile_definitions(
          ${PLUGIN_NAME}_plugin
          PRIVATE "IRT2_VERSION_MAJOR=${IRT2_VERSION_MAJOR}"
                  "IRT2_VERSION_MINOR=${IRT2_VERSION_MINOR}"
                  "IRT2_VERSION_PATCH=${IRT2_VERSION_PATCH}")
      endif()
      plugin_link_libraries(${PLUGIN_NAME} IRT2)
    endif()
  endif()

endmacro()

# Adds podio, edm4hep, edm4eic for a plugin
macro(plugin_add_event_model _name)

  if(NOT podio_FOUND)
    find_package(podio ${podio_VERSION_MIN} REQUIRED)
  endif()

  if(NOT EDM4HEP_FOUND)
    find_package(EDM4HEP ${EDM4HEP_VERSION_MIN} REQUIRED)
  endif()

  if(NOT EDM4EIC_FOUND)
    find_package(EDM4EIC ${EDM4EIC_VERSION_MIN} REQUIRED)
  endif()

  # Add include directories
  plugin_include_directories(
    ${_name} PUBLIC $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/${PROJECT_NAME}>)

  # Add libraries (same as target_include_directories but for both plugin and
  # library)
  plugin_link_libraries(${_name} podio::podio EDM4EIC::edm4eic EDM4HEP::edm4hep)

endmacro()

# Adds cern ROOT for a plugin
macro(plugin_add_cern_root _name)

  if(NOT ROOT_FOUND)
    find_package(ROOT ${ROOT_VERSION_MIN} REQUIRED)
  endif()

  # Add libraries
  plugin_link_libraries(${_name} ROOT::Core)

endmacro()

# Adds FastJet for a plugin
macro(plugin_add_fastjet _name)

  if(NOT FASTJET_FOUND)
    find_package(FastJet ${FastJet_VERSION_MIN} REQUIRED)
  endif()

  # Add include directories
  plugin_include_directories(${_name} SYSTEM PUBLIC ${FASTJET_INCLUDE_DIRS})

  # Add libraries
  plugin_link_libraries(${_name} ${FASTJET_LIBRARIES})

endmacro()

# Adds FastJetTools for a plugin
macro(plugin_add_fastjettools _name)

  if(NOT FJTOOLS_FOUND)
    find_package(FastJetTools ${FastJet_VERSION_MIN} REQUIRED)
  endif()

  # Add include directories
  plugin_include_directories(${_name} SYSTEM PUBLIC ${FJTOOLS_INCLUDE_DIRS})

  # Add libraries
  plugin_link_libraries(${_name} ${FJTOOLS_LIBRARIES})

endmacro()

# Adds FastJetContrib for a plugin
macro(plugin_add_fastjetcontrib _name)

  if(NOT FJCONTRIB_FOUND)
    find_package(FastJetContrib ${FastJetContrib_VERSION_MIN} REQUIRED)
  endif()

  # Add include directories
  plugin_include_directories(${_name} SYSTEM PUBLIC ${FJCONTRIB_INCLUDE_DIRS})

  # Add libraries
  plugin_link_libraries(${_name} ${FJCONTRIB_LIBRARIES})

endmacro()

# Adds ONNX Runtime for a plugin
macro(plugin_add_onnxruntime _name)

  if(NOT onnxruntime_FOUND)
    find_package(onnxruntime ${onnxruntime_MIN_VERSION} CONFIG)
  endif()

  # Add libraries
  plugin_link_libraries(${_name} onnxruntime::onnxruntime)

endmacro()

# Adds ZeroMQ for a plugin
macro(plugin_add_zeromq _name)

  if(NOT TARGET libzmq)
    # This and set_target_properties below addresses a discrepancy between
    # https://github.com/zeromq/cppzmq/blob/master/libzmq-pkg-config/FindZeroMQ.cmake
    # and
    # https://github.com/JeffersonLab/JANA2/blob/master/cmake/FindZeroMQ.cmake
    add_library(libzmq UNKNOWN IMPORTED)

    if(NOT cppzmq_FOUND)
      find_package(cppzmq REQUIRED)
    endif()

    set_target_properties(
      libzmq PROPERTIES IMPORTED_LOCATION ${ZeroMQ_LIBRARIES}
                        INTERFACE_INCLUDE_DIRECTORIES ${ZeroMQ_INCLUDE_DIRS})
  endif()

  # Add include directories
  plugin_include_directories(${_name} SYSTEM PUBLIC ${ZeroMQ_INCLUDE_DIRS})

  # Add libraries - use cppzmq target which includes zmq.hpp
  plugin_link_libraries(${_name} cppzmq ${ZeroMQ_LIBRARIES})

  # Add library directories
  if(${_name}_WITH_PLUGIN)
    target_link_directories(${_name}_plugin PRIVATE ${ZeroMQ_LIBRARY_DIRS})
  endif(${_name}_WITH_PLUGIN)

  if(${_name}_WITH_LIBRARY)
    target_link_directories(${_name}_library PUBLIC ${ZeroMQ_LIBRARY_DIRS})
  endif(${_name}_WITH_LIBRARY)

endmacro()

# Python binding module for the wiring of a plugin (replaces the JANA plugin of
# a detector or global plugin whose factories are wired in Python,
# src/python/eicrecon/plugins/<name>.py). Creates ${_name}_plugin as the Python
# extension module eicrecon._wiring_<name>, so that the usual plugin_add_*() and
# plugin_link_libraries() calls declare its dependencies, and plugin_glob_all()
# adds the binding source (<name>.cc) and installs the headers.
macro(plugin_add_python_wiring _name)
  set(${_name}_WITH_LIBRARY OFF)
  set(${_name}_WITH_PLUGIN ON)
  string(MAKE_C_IDENTIFIER ${_name} _python_module)

  pybind11_add_module(${_name}_plugin MODULE)
  _plugin_common_target_properties(${_name}_plugin)
  target_include_directories(${_name}_plugin
                             PRIVATE ${PROJECT_SOURCE_DIR}/src/python/bindings)
  target_link_libraries(${_name}_plugin PRIVATE Boost::headers)
  # Default visibility: header-defined singletons (e.g.
  # algorithms::GeoSvc::instance()) must be shared with the JANA plugins, not
  # duplicated in this module
  set_target_properties(
    ${_name}_plugin
    PROPERTIES OUTPUT_NAME "_wiring_${_python_module}"
               CXX_VISIBILITY_PRESET default
               VISIBILITY_INLINES_HIDDEN OFF)
  eicrecon_relative_install_rpath(${_name}_plugin
                                  ${EICRECON_PYTHON_INSTALL_DIR}/eicrecon)
  install(TARGETS ${_name}_plugin
          DESTINATION ${EICRECON_PYTHON_INSTALL_DIR}/eicrecon)
  set_property(GLOBAL APPEND PROPERTY EICRECON_PYTHON_WIRING_TARGETS
                                      ${_name}_plugin)
endmacro()
