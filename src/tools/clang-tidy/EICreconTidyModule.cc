// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include "UnitConsistencyCheck.h"

#include <clang-tidy/ClangTidyModule.h>
#include <clang-tidy/ClangTidyModuleRegistry.h>

namespace eicrecon::tidy {

class EICreconModule : public clang::tidy::ClangTidyModule {
public:
  void addCheckFactories(clang::tidy::ClangTidyCheckFactories& factories) override {
    factories.registerCheck<UnitConsistencyCheck>("eicrecon-unit-consistency");
  }
};

} // namespace eicrecon::tidy

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
static clang::tidy::ClangTidyModuleRegistry::Add<eicrecon::tidy::EICreconModule>
    X("eicrecon-module", "EICrecon-specific checks.");
