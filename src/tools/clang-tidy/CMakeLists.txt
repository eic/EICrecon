# SPDX-License-Identifier: LGPL-3.0-or-later
#
# Copyright (C) 2026 Wouter Deconinck

# Standalone build of the EICrecon clang-tidy plugin (not part of the main
# build), see README.md.
cmake_minimum_required(VERSION 3.24)
project(EICreconTidy LANGUAGES C CXX) # LLVMConfig.cmake needs C

find_package(Clang REQUIRED CONFIG)

add_library(EICreconTidy MODULE EICreconTidyModule.cc UnitConsistencyCheck.cc)
target_compile_features(EICreconTidy PRIVATE cxx_std_17)
target_include_directories(EICreconTidy SYSTEM PRIVATE ${LLVM_INCLUDE_DIRS}
                                                       ${CLANG_INCLUDE_DIRS})
# LLVM is built without RTTI; symbols are resolved from the clang-tidy
# executable at load time.
target_compile_options(EICreconTidy PRIVATE -fno-rtti -Wall -Wextra)

# Test: the lines of the fixture marked with a trailing "warn" comment, and only
# those, must be diagnosed.
enable_testing()
find_program(
  CLANG_TIDY_EXECUTABLE
  NAMES clang-tidy-${LLVM_VERSION_MAJOR} clang-tidy
  HINTS ${LLVM_TOOLS_BINARY_DIR})
find_path(EDM4EIC_INCLUDE_DIR edm4eic/unit_system.h)
find_path(EDM4HEP_INCLUDE_DIR edm4hep/MCParticle.h)
find_path(PODIO_INCLUDE_DIR podio/ObjectID.h)
find_path(DD4HEP_INCLUDE_DIR DD4hep/DD4hepUnits.h)
find_path(ROOT_INCLUDE_DIR TObject.h PATH_SUFFIXES root)
if(CLANG_TIDY_EXECUTABLE
   AND EDM4EIC_INCLUDE_DIR
   AND EDM4HEP_INCLUDE_DIR
   AND PODIO_INCLUDE_DIR
   AND DD4HEP_INCLUDE_DIR
   AND ROOT_INCLUDE_DIR)
  add_test(
    NAME unit_consistency
    COMMAND
      ${CMAKE_CURRENT_SOURCE_DIR}/test/run.sh ${CLANG_TIDY_EXECUTABLE}
      $<TARGET_FILE:EICreconTidy> -I${EDM4EIC_INCLUDE_DIR}
      -I${EDM4HEP_INCLUDE_DIR} -I${PODIO_INCLUDE_DIR} -I${DD4HEP_INCLUDE_DIR}
      -I${ROOT_INCLUDE_DIR})
else()
  message(
    STATUS
      "clang-tidy or EDM4eic/EDM4hep/podio/DD4hep/ROOT headers not found: no test"
  )
endif()
