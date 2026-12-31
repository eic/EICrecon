// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#pragma once

#include <clang-tidy/ClangTidyCheck.h>
#include <clang-tidy/utils/IncludeInserter.h>
#include <llvm/ADT/DenseMap.h>

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace eicrecon::tidy {

/// Unit tag of an expression: for each unit system (EDM4eic, DD4hep, Acts) the exponents of the
/// base dimensions (length, time, energy, magnetic field).
struct UnitTag {
  enum Kind : std::uint8_t {
    Unset,   ///< not yet computed (during the fixed-point iteration)
    Literal, ///< bare numeric literal: compatible with anything
    System,  ///< unit system known (marked in the exponents), dimension unknown
    Known,   ///< exponents are meaningful (all zero: dimensionless)
    Unknown, ///< cannot be determined
  };
  static constexpr int NSystems    = 3;
  static constexpr int NDimensions = 4;

  Kind kind = Unknown;
  std::array<std::int8_t, NSystems * NDimensions> exponents{};

  bool operator==(const UnitTag& other) const {
    return kind == other.kind && exponents == other.exponents;
  }
};

/// Tracks unit system and dimension of values through expressions, initialisations and
/// assignments within a function, and through calls of functions with a visible body, and reports
///  - products that leave factors of more than one unit system (e.g. an EDM length times
///    dd4hep::mm, which is not the conversion idiom `x / edm4eic::unit::mm * dd4hep::mm`),
///  - sums, comparisons and assignments of values with different tags (e.g. an EDM length
///    with a DD4hep length, or a DD4hep length with a DD4hep time),
///  - arguments with the wrong tag passed to EDM setters and to DD4hep geometry calls.
///
/// Options:
///  - StrictDimensionless (default false): also report a dimensionless value where a
///    dimensioned one is expected (e.g. `setPosition(x / dd4hep::mm)` without
///    `* edm4eic::unit::mm`).
///  - FixValueChanging (default false): where a suggested fix changes the numerical value (e.g.
///    `x / dd4hep::mm` on an EDM length becomes `x / edm4eic::unit::mm`), attach it to the
///    warning, so that it is shown as a suggestion and applied by `--fix`. By default such
///    fixes are attached to a note and only applied by `--fix-notes`. Fixes that keep the
///    numerical value are always attached to the warning.
class UnitConsistencyCheck : public clang::tidy::ClangTidyCheck {
public:
  UnitConsistencyCheck(llvm::StringRef name, clang::tidy::ClangTidyContext* context);
  bool isLanguageVersionSupported(const clang::LangOptions& lang_opts) const override {
    return lang_opts.CPlusPlus;
  }
  void storeOptions(clang::tidy::ClangTidyOptions::OptionMap& opts) override;
  void registerPPCallbacks(const clang::SourceManager& source_manager, clang::Preprocessor* pp,
                           clang::Preprocessor* module_expander) override;
  void registerMatchers(clang::ast_matchers::MatchFinder* finder) override;
  void check(const clang::ast_matchers::MatchFinder::MatchResult& result) override;

  bool strict() const { return m_strict; }
  bool fixValueChanging() const { return m_fix_value_changing; }
  /// Fix that adds `#include <header>` to the file, unless it is already included
  std::optional<clang::FixItHint> includeFix(clang::FileID file, llvm::StringRef header) {
    return m_inserter.createIncludeInsertion(file, header);
  }
  llvm::DenseMap<const clang::ValueDecl*, UnitTag>& globals() { return m_globals; }
  std::map<std::string, UnitTag>& calls() { return m_calls; }
  int& callDepth() { return m_call_depth; }

private:
  bool m_strict;
  bool m_fix_value_changing;
  clang::tidy::utils::IncludeInserter m_inserter;
  /// Tags of unit constants, namespace-scope constants and class members (per translation unit)
  llvm::DenseMap<const clang::ValueDecl*, UnitTag> m_globals;
  /// Tags of the values returned by functions with a visible body, by function and argument tags
  std::map<std::string, UnitTag> m_calls;
  int m_call_depth = 0;
};

} // namespace eicrecon::tidy
