set(PLUGIN_NAME "particle_service")

# Function creates ${PLUGIN_NAME}_plugin and ${PLUGIN_NAME}_library targets
# Setting default includes, libraries and installation paths
plugin_add(${PLUGIN_NAME} WITH_SHARED_LIBRARY WITHOUT_PLUGIN)

# The macro grabs sources as *.cc *.cpp *.c and headers as *.h *.hh *.hpp Then
# correctly sets sources for ${_name}_plugin and ${_name}_library targets Adds
# headers to the correct installation directory
plugin_glob_all(${PLUGIN_NAME})

# Add algorithms dependency for Service base class
plugin_add_algorithms(${PLUGIN_NAME})

# The default particle table is taken from the Scikit-HEP particle package and
# embedded into the library, so that no data file has to be located at run time
set(EICRECON_PARTICLE_TABLE
    ""
    CACHE
      FILEPATH
      "Particle table in Scikit-HEP particle CSV format (default: latest one in the Python package 'particle')"
)
if(NOT EICRECON_PARTICLE_TABLE)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  execute_process(
    COMMAND
      ${Python3_EXECUTABLE} -c
      "import pathlib, particle; print(sorted((pathlib.Path(particle.__file__).parent / 'data').glob('particle[0-9][0-9][0-9][0-9].csv'))[-1].as_posix())"
    OUTPUT_VARIABLE PARTICLE_TABLE_FILE
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE PARTICLE_TABLE_RESULT
    ERROR_QUIET)
  if(NOT PARTICLE_TABLE_RESULT EQUAL 0)
    message(
      FATAL_ERROR
        "No particle table: install the Python package 'particle', or set EICRECON_PARTICLE_TABLE to a particleYYYY.csv file"
    )
  endif()
else()
  set(PARTICLE_TABLE_FILE ${EICRECON_PARTICLE_TABLE})
endif()
message(STATUS "Particle table: ${PARTICLE_TABLE_FILE}")
get_filename_component(PARTICLE_TABLE_NAME ${PARTICLE_TABLE_FILE} NAME)
file(READ ${PARTICLE_TABLE_FILE} PARTICLE_TABLE_CONTENT)
set_property(
  DIRECTORY
  APPEND
  PROPERTY CMAKE_CONFIGURE_DEPENDS ${PARTICLE_TABLE_FILE})
configure_file(ParticleTable.h.in ParticleTable.h @ONLY)
target_include_directories(${PLUGIN_NAME}_library
                           PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
