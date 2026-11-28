# Python frontend (see docs/design/python_frontend.md).
#
# Installs the eicrecon Python package to <prefix>/python/eicrecon: pure-Python
# graph definitions and CLI, the _core extension module (JApplication handle,
# units) and one extension module _<domain> per factory domain
# (bindings/<domain>/, factory types for eicrecon.factories.<domain>). The
# eicrecon-py launcher goes to <prefix>/bin.

find_package(Python 3.9 COMPONENTS Interpreter Development.Module)
# Only look for pybind11 if Python was found: pybind11's own Python discovery
# would otherwise retry with REQUIRED and abort the configuration
if(Python_FOUND)
  find_package(pybind11 CONFIG QUIET)
  find_package(Boost 1.84 QUIET) # Boost.PFR with field names (header-only)
endif()
if(NOT Python_FOUND
   OR NOT pybind11_FOUND
   OR NOT Boost_FOUND)
  message(
    WARNING
      "Python frontend (eicrecon-py) not built: needs Python development files "
      "(found: ${Python_FOUND}), pybind11 (found: ${pybind11_FOUND}) and Boost >= 1.84 "
      "(found: ${Boost_FOUND}). Set -DEICRECON_PYTHON=OFF to silence this warning."
  )
  return()
endif()

pybind11_add_module(eicrecon_python_core MODULE bindings/core.cc)
set_target_properties(eicrecon_python_core PROPERTIES OUTPUT_NAME "_core")
target_include_directories(eicrecon_python_core
                           PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(eicrecon_python_core SYSTEM
                           PRIVATE ${JANA_INCLUDE_DIR})
target_compile_definitions(
  eicrecon_python_core
  PRIVATE "EICRECON_APP_VERSION_STR=\"${EICRECON_VERSION_FULL}\""
          "JANA_VERSION_MAJOR=${JANA_VERSION_MAJOR}"
          "JANA_VERSION_MINOR=${JANA_VERSION_MINOR}"
          "JANA_VERSION_PATCH=${JANA_VERSION_PATCH}")
target_link_libraries(
  eicrecon_python_core
  PRIVATE ${JANA_LIB}
          ROOT::Core
          Boost::headers
          DD4hep::DDCore
          EDM4EIC::edm4eic
          podio::podio
          dd4hep_library
          log_library
          Microsoft.GSL::GSL)

foreach(_target eicrecon_python_core)
  # pybind11_add_module defaults to -fvisibility=hidden. That gives each
  # extension module a private copy of header-defined singletons (e.g.
  # algorithms::GeoSvc::instance(), used in algorithm default member
  # initializers), which are then never initialized by the algorithms_init
  # plugin. Use default visibility, like the JANA plugins.
  set_target_properties(
    ${_target}
    PROPERTIES CXX_VISIBILITY_PRESET default
               VISIBILITY_INLINES_HIDDEN OFF
               INSTALL_RPATH
               "${CMAKE_INSTALL_PREFIX}/${PLUGIN_LIBRARY_OUTPUT_DIRECTORY}")
  install(TARGETS ${_target}
          DESTINATION ${EICRECON_PYTHON_INSTALL_DIR}/eicrecon)
endforeach()

# One extension module per factory domain (plugin_add_python_factories)
foreach(
  _domain
  calorimetry
  digi
  fardetectors
  meta
  particle_flow
  pid
  pid_lut
  reco
  tracking)
  add_subdirectory(bindings/${_domain})
endforeach()

install(
  DIRECTORY eicrecon
  DESTINATION ${EICRECON_PYTHON_INSTALL_DIR}
  FILES_MATCHING
  PATTERN "*.py")
install(PROGRAMS scripts/eicrecon-py DESTINATION ${CMAKE_INSTALL_BINDIR})

# Unit test of the pure-Python graph layer and the command line (no event
# processing). Python itself is not instrumented, so sanitizer builds preload
# the sanitizer runtime.
set(_py_test_env "PYTHONPATH=${CMAKE_CURRENT_BINARY_DIR}/test_package")
set(_py_test_env_modification)
if(USE_ASAN OR USE_UBSAN)
  if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(_sanitizer_runtime_names libclang_rt.asan-x86_64.so)
  else()
    set(_sanitizer_runtime_names libasan.so libubsan.so)
  endif()
  set(_sanitizer_runtimes)
  foreach(_name ${_sanitizer_runtime_names})
    execute_process(
      COMMAND ${CMAKE_CXX_COMPILER} -print-file-name=${_name}
      OUTPUT_VARIABLE _path
      OUTPUT_STRIP_TRAILING_WHITESPACE)
    list(APPEND _sanitizer_runtimes ${_path})
  endforeach()
  list(JOIN _sanitizer_runtimes ":" _sanitizer_preload)
  list(APPEND _py_test_env "LD_PRELOAD=${_sanitizer_preload}")
  # Extend ASAN_OPTIONS from the environment (CI suppressions and options)
  # instead of replacing it:
  #
  # * prepended, so the environment can override it: report ODR violations only
  #   for globals of different sizes (detect_odr_violation=1, as in CI). C++17
  #   inline variables of the standard library (e.g. std::piecewise_construct)
  #   are instrumented in each extension module and would otherwise be reported.
  # * appended, so that they take effect: python3 is not instrumented (no link
  #   order check) and leaks of the interpreter are not of interest here.
  list(APPEND _py_test_env_modification
       "ASAN_OPTIONS=string_prepend:detect_odr_violation=1:"
       "ASAN_OPTIONS=string_append::detect_leaks=0:verify_asan_link_order=0")
endif()
if(NOT USE_TSAN)
  # Assemble an importable package in the build tree: Python sources plus
  # extension modules
  get_property(_factory_targets GLOBAL PROPERTY EICRECON_PYTHON_FACTORY_TARGETS)
  set(_factory_files)
  foreach(_target ${_factory_targets})
    list(APPEND _factory_files $<TARGET_FILE:${_target}>)
  endforeach()
  add_custom_target(
    eicrecon_python_test_package ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory
            ${CMAKE_CURRENT_BINARY_DIR}/test_package/eicrecon
    COMMAND
      ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/eicrecon
      ${CMAKE_CURRENT_BINARY_DIR}/test_package/eicrecon
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:eicrecon_python_core>
            ${_factory_files} ${CMAKE_CURRENT_BINARY_DIR}/test_package/eicrecon
    DEPENDS eicrecon_python_core ${_factory_targets}
    COMMENT "Assembling the eicrecon Python package for tests")
  add_test(
    NAME t_python_frontend
    COMMAND ${Python_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_graph.py
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR})
  set_tests_properties(
    t_python_frontend
    PROPERTIES ENVIRONMENT "${_py_test_env}" ENVIRONMENT_MODIFICATION
               "${_py_test_env_modification}")
endif()
