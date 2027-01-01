# Compile all sources into executable
file(GLOB SOURCES *.cc *.h)

# Define executable
add_executable(eicrecon ${SOURCES})

# Set include directories
target_include_directories(eicrecon PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_include_directories(eicrecon SYSTEM PRIVATE ${JANA_INCLUDE_DIR}
                                                   ${ROOT_INCLUDE_DIRS})

# Link libraries
target_link_libraries(eicrecon PRIVATE ${JANA_LIB} ROOT::Core)

# Set compile definitions
target_compile_definitions(
  eicrecon
  PRIVATE EICRECON_APP_VERSION=${EICRECON_VERSION_FULL}
          JANA_VERSION_MAJOR=${JANA_VERSION_MAJOR}
          JANA_VERSION_MINOR=${JANA_VERSION_MINOR}
          JANA_VERSION_PATCH=${JANA_VERSION_PATCH})

find_package(IRT2 ${IRT2_VERSION_MIN})
if(IRT2_FOUND)
  target_compile_definitions(
    eicrecon
    PRIVATE "IRT2_VERSION_MAJOR=${IRT2_VERSION_MAJOR}"
            "IRT2_VERSION_MINOR=${IRT2_VERSION_MINOR}"
            "IRT2_VERSION_PATCH=${IRT2_VERSION_PATCH}")
endif()

# The pandora plugin is built only with PandoraSDK and LCContent
if(PandoraSDK_FOUND AND LCContent_FOUND)
  target_compile_definitions(eicrecon PRIVATE EICRECON_HAS_PANDORA)
endif()

# Install executable
install(TARGETS eicrecon DESTINATION ${CMAKE_INSTALL_BINDIR})
