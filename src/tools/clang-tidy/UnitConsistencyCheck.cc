// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include "UnitConsistencyCheck.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/ExprCXX.h>
#include <clang/AST/Stmt.h>
#include <clang/AST/StmtCXX.h>
#include <clang/ASTMatchers/ASTMatchFinder.h>
#include <clang/ASTMatchers/ASTMatchers.h>
#include <clang/Lex/Lexer.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/StringSwitch.h>

#include <optional>
#include <string>

using namespace clang;
using namespace clang::ast_matchers;

namespace eicrecon::tidy {

namespace {

  enum System { EDM = 0, DD4HEP = 1, ACTS = 2 };
  enum Dimension { LENGTH = 0, TIME = 1, ENERGY = 2, BFIELD = 3 };
  using Dims = std::array<std::int8_t, UnitTag::NDimensions>;

  constexpr int NSYS = UnitTag::NSystems;
  constexpr int NDIM = UnitTag::NDimensions;

  UnitTag makeTag(UnitTag::Kind kind) {
    UnitTag tag;
    tag.kind = kind;
    return tag;
  }
  UnitTag makeTag(System system, const Dims& dims) {
    UnitTag tag;
    tag.kind = UnitTag::Known;
    for (int i = 0; i < NDIM; ++i) {
      tag.exponents[system * NDIM + i] = dims[i];
    }
    return tag;
  }
  bool hasSystem(const UnitTag& tag, int system) {
    for (int i = 0; i < NDIM; ++i) {
      if (tag.exponents[system * NDIM + i] != 0) {
        return true;
      }
    }
    return false;
  }
  int numSystems(const UnitTag& tag) {
    int n = 0;
    for (int s = 0; s < NSYS; ++s) {
      n += hasSystem(tag, s) ? 1 : 0;
    }
    return n;
  }
  bool isKnown(const UnitTag& tag) { return tag.kind == UnitTag::Known; }
  /// Value in a known unit system with unknown dimension, e.g. the result of an opaque function
  /// called with arguments of one system
  bool isSystemOnly(const UnitTag& tag) { return tag.kind == UnitTag::System; }
  UnitTag makeSystemTag(int system) {
    UnitTag tag;
    tag.kind                     = UnitTag::System;
    tag.exponents[system * NDIM] = 1;
    return tag;
  }
  /// The single unit system of a value, if it has units of exactly one system
  std::optional<int> systemOf(const UnitTag& tag) {
    if ((!isKnown(tag) && !isSystemOnly(tag)) || numSystems(tag) != 1) {
      return std::nullopt;
    }
    for (int s = 0; s < NSYS; ++s) {
      if (hasSystem(tag, s)) {
        return s;
      }
    }
    return std::nullopt;
  }
  bool isPure(const UnitTag& tag) { return isKnown(tag) && numSystems(tag) == 0; }
  bool isMixed(const UnitTag& tag) { return isKnown(tag) && numSystems(tag) > 1; }

  /// Factors of several systems whose dimensions cancel, e.g. DD4hep length / EDM length
  bool isConversion(const UnitTag& tag) {
    if (!isMixed(tag)) {
      return false;
    }
    for (int i = 0; i < NDIM; ++i) {
      int sum = 0;
      for (int s = 0; s < NSYS; ++s) {
        sum += tag.exponents[s * NDIM + i];
      }
      if (sum != 0) {
        return false;
      }
    }
    return true;
  }

  std::string toString(const UnitTag& tag) {
    static const char* const system_names[NSYS] = {"EDM", "DD4hep", "Acts"};
    static const char* const dim_names[NDIM]    = {"length", "time", "energy", "magnetic field"};
    if (isSystemOnly(tag)) {
      return std::string(system_names[*systemOf(tag)]) + " units of unknown dimension";
    }
    if (!isKnown(tag)) {
      return "unknown";
    }
    if (isPure(tag)) {
      return "dimensionless";
    }
    std::string result;
    for (int s = 0; s < NSYS; ++s) {
      if (!hasSystem(tag, s)) {
        continue;
      }
      if (!result.empty()) {
        result += " x ";
      }
      result += system_names[s];
      bool first = true;
      for (int i = 0; i < NDIM; ++i) {
        const int e = tag.exponents[s * NDIM + i];
        if (e == 0) {
          continue;
        }
        result += first ? " " : "*";
        result += dim_names[i];
        if (e != 1) {
          result += "^" + std::to_string(e);
        }
        first = false;
      }
    }
    return result;
  }

  /// Tag of a product (sign = +1) or quotient (sign = -1)
  UnitTag combine(const UnitTag& a, const UnitTag& b, int sign) {
    if (a.kind == UnitTag::Unset || b.kind == UnitTag::Unset) {
      return makeTag(UnitTag::Unset);
    }
    if (a.kind == UnitTag::Unknown || b.kind == UnitTag::Unknown) {
      return makeTag(UnitTag::Unknown);
    }
    if (a.kind == UnitTag::Literal && b.kind == UnitTag::Literal) {
      return a;
    }
    if (isSystemOnly(a) || isSystemOnly(b)) {
      // stays in the system unless units of another system enter (possibly a conversion)
      const UnitTag& system = isSystemOnly(a) ? a : b;
      const UnitTag& other  = isSystemOnly(a) ? b : a;
      const bool same       = other.kind == UnitTag::Literal || isPure(other) ||
                              (systemOf(other) && *systemOf(other) == *systemOf(system));
      return same ? system : makeTag(UnitTag::Unknown);
    }
    UnitTag result = makeTag(UnitTag::Known);
    for (std::size_t i = 0; i < result.exponents.size(); ++i) {
      result.exponents[i] = static_cast<std::int8_t>((isKnown(a) ? a.exponents[i] : 0) +
                                                     sign * (isKnown(b) ? b.exponents[i] : 0));
    }
    return result;
  }

  UnitTag scale(const UnitTag& a, int numerator, int denominator) {
    if (!isKnown(a)) {
      return a;
    }
    UnitTag result = a;
    for (auto& e : result.exponents) {
      if ((e * numerator) % denominator != 0) {
        return makeTag(UnitTag::Unknown);
      }
      e = static_cast<std::int8_t>(e * numerator / denominator);
    }
    return result;
  }

  /// Dimension of a unit constant by name (same names in edm4eic::unit, dd4hep, Acts::UnitConstants)
  std::optional<Dims> unitDims(llvm::StringRef name) {
    return llvm::StringSwitch<std::optional<Dims>>(name)
        .Cases("mm", "cm", "m", "um", "nm", "km", "pm", "fm", Dims{1, 0, 0, 0})
        .Cases("millimeter", "centimeter", "meter", "micrometer", "nanometer", Dims{1, 0, 0, 0})
        .Cases("kilometer", "angstrom", "fermi", "micron", Dims{1, 0, 0, 0})
        .Cases("mm2", "cm2", "m2", "km2", "barn", "millibarn", Dims{2, 0, 0, 0})
        .Cases("mm3", "cm3", "m3", Dims{3, 0, 0, 0})
        .Cases("ns", "s", "ms", "us", "ps", "fs", "min", "h", Dims{0, 1, 0, 0})
        .Cases("second", "nanosecond", "millisecond", "microsecond", "picosecond", Dims{0, 1, 0, 0})
        .Cases("eV", "keV", "MeV", "GeV", "TeV", "PeV", Dims{0, 0, 1, 0})
        .Cases("electronvolt", "kiloelectronvolt", "megaelectronvolt", "gigaelectronvolt",
               "teraelectronvolt", Dims{0, 0, 1, 0})
        .Cases("tesla", "gauss", "kilogauss", "T", "Gauss", "kGauss", Dims{0, 0, 0, 1})
        // angles and the elementary charge are 1 in all three systems
        .Cases("rad", "mrad", "urad", "deg", "degree", "radian", "milliradian", "microradian",
               Dims{0, 0, 0, 0})
        .Cases("e", "eplus", Dims{0, 0, 0, 0})
        .Case("c_light", Dims{1, -1, 0, 0})
        .Default(std::nullopt);
  }

  /// Dimension of an EDM4hep/EDM4eic data member or accessor by name (without "get"/"set"),
  /// for members whose unit is fixed by the data model convention.
  std::optional<Dims> edmDims(llvm::StringRef name) {
    return llvm::StringSwitch<std::optional<Dims>>(name.lower())
        .Cases("position", "vertex", "endpoint", "referencepoint", "local", "dimension", "loc",
               Dims{1, 0, 0, 0})
        .Cases("pathlength", "length", "radius", Dims{1, 0, 0, 0})
        // covariance of a position (Cov2f, Cov3f, CovDiag3f)
        .Case("positionerror", Dims{2, 0, 0, 0})
        .Cases("energy", "momentum", "momentumatendpoint", "edep", "mass", "energyerror",
               Dims{0, 0, 1, 0})
        .Cases("time", "timeerror", Dims{0, 1, 0, 0})
        .Case("qoverp", Dims{0, 0, -1, 0})
        .Cases("theta", "phi", "charge", Dims{0, 0, 0, 0})
        .Default(std::nullopt);
  }

  bool isEdmRecord(const CXXRecordDecl* record) {
    if (record == nullptr) {
      return false;
    }
    const std::string name = record->getQualifiedNameAsString();
    return llvm::StringRef(name).starts_with("edm4hep::") ||
           llvm::StringRef(name).starts_with("edm4eic::");
  }
  bool isDD4hepRecord(const CXXRecordDecl* record) {
    return record != nullptr &&
           llvm::StringRef(record->getQualifiedNameAsString()).starts_with("dd4hep::");
  }

  enum class Op { Other, Mul, Div, Additive, Compare, Assign, AddAssign, MulAssign };

  Op classify(BinaryOperatorKind kind) {
    switch (kind) {
    case BO_Mul:
      return Op::Mul;
    case BO_Div:
      return Op::Div;
    case BO_Add:
    case BO_Sub:
      return Op::Additive;
    case BO_LT:
    case BO_GT:
    case BO_LE:
    case BO_GE:
    case BO_EQ:
    case BO_NE:
      return Op::Compare;
    case BO_Assign:
      return Op::Assign;
    case BO_AddAssign:
    case BO_SubAssign:
      return Op::AddAssign;
    case BO_MulAssign:
    case BO_DivAssign:
      return Op::MulAssign;
    default:
      return Op::Other;
    }
  }
  Op classify(OverloadedOperatorKind kind) {
    switch (kind) {
    case OO_Star:
      return Op::Mul;
    case OO_Slash:
      return Op::Div;
    case OO_Plus:
    case OO_Minus:
      return Op::Additive;
    case OO_Less:
    case OO_Greater:
    case OO_LessEqual:
    case OO_GreaterEqual:
    case OO_EqualEqual:
    case OO_ExclaimEqual:
      return Op::Compare;
    case OO_Equal:
      return Op::Assign;
    case OO_PlusEqual:
    case OO_MinusEqual:
      return Op::AddAssign;
    case OO_StarEqual:
    case OO_SlashEqual:
      return Op::MulAssign;
    default:
      return Op::Other;
    }
  }

  const Expr* strip(const Expr* expr) {
    while (expr != nullptr) {
      const Expr* next = expr->IgnoreParenImpCasts()->IgnoreImplicit();
      if (const auto* cast = dyn_cast<ExplicitCastExpr>(next)) {
        next = cast->getSubExpr();
      } else if (const auto* unary = dyn_cast<UnaryOperator>(next);
                 unary != nullptr &&
                 (unary->getOpcode() == UO_Minus || unary->getOpcode() == UO_Plus)) {
        next = unary->getSubExpr();
      }
      if (next == expr) {
        break;
      }
      expr = next;
    }
    return expr;
  }

  struct UnitInfo {
    System system;
    std::string name;
    Dims dims;
  };

  /// System, name and dimension of a unit constant
  std::optional<UnitInfo> unitInfo(const VarDecl* var) {
    const std::string qualified = var->getQualifiedNameAsString();
    llvm::StringRef name(qualified);
    std::optional<System> system;
    if (name.consume_front("edm4eic::unit::")) {
      system = EDM;
    } else if (name.consume_front("Acts::UnitConstants::")) {
      system = ACTS;
    } else if (name.consume_front("dd4hep::units::") || name.consume_front("dd4hep::")) {
      system = DD4HEP;
    }
    if (!system || name.contains("::")) {
      return std::nullopt;
    }
    if (auto dims = unitDims(name)) {
      return UnitInfo{*system, name.str(), *dims};
    }
    return std::nullopt;
  }

  /// Unit of a dimension that is 1 in the EDM system (and exists in edm4eic::unit and dd4hep)
  const char* baseUnit(int dimension) {
    static const char* const names[NDIM] = {"mm", "ns", "GeV", nullptr};
    return names[dimension];
  }

  bool edmHasUnit(llvm::StringRef name) {
    return llvm::StringSwitch<bool>(name)
        .Cases("mm", "cm", "um", "nm", "m", true)
        .Cases("ns", "s", "ms", "us", "ps", true)
        .Cases("GeV", "MeV", "keV", "eV", true)
        .Default(false);
  }

  struct SingleDimension {
    int dimension;
    int exponent;
  };

  /// Tag with a single dimension to the power +1 or -1, in the given system only
  std::optional<SingleDimension> singleDimension(const UnitTag& tag, int system) {
    if (!isKnown(tag) || numSystems(tag) != 1 || !hasSystem(tag, system)) {
      return std::nullopt;
    }
    std::optional<SingleDimension> result;
    for (int i = 0; i < NDIM; ++i) {
      const int e = tag.exponents[system * NDIM + i];
      if (e == 0) {
        continue;
      }
      if (result || (e != 1 && e != -1)) {
        return std::nullopt;
      }
      result = SingleDimension{i, e};
    }
    return result;
  }

  bool isProduct(const Expr* expr) {
    const auto* binary = dyn_cast<BinaryOperator>(expr->IgnoreParenImpCasts());
    return binary != nullptr && (binary->getOpcode() == BO_Mul || binary->getOpcode() == BO_Div);
  }

  /// Suggested edit for a diagnostic
  struct Fix {
    llvm::SmallVector<FixItHint, 3> hints;
    bool neutral      = true; ///< the fix does not change the numerical value
    bool needs_edm    = false;
    bool needs_dd4hep = false;
  };

  /// Per-function analysis: fixed-point iteration over variable tags, then a reporting pass.
  class Analyzer {
  public:
    Analyzer(UnitConsistencyCheck& check, ASTContext& context)
        : m_check(check), m_context(context) {}

    void run(const Stmt* body, const CXXConstructorDecl* constructor = nullptr) {
      // One pass over the body resolves chains where definitions precede their uses. More
      // passes are only needed for variables that are assigned after they are used (loops).
      // Tags only move Unset -> Literal -> Known -> Unknown, so the iteration terminates; the
      // cap bounds the cost for pathological functions, where remaining tags become unknown.
      static constexpr int max_passes = 32;
      for (int iteration = 0; iteration < max_passes; ++iteration) {
        m_changed = false;
        visitAll(body, constructor);
        if (!m_changed) {
          break;
        }
      }
      m_report = true;
      visitAll(body, constructor);
    }

  private:
    UnitConsistencyCheck& m_check;
    ASTContext& m_context;
    llvm::DenseMap<const VarDecl*, UnitTag> m_vars;
    llvm::DenseSet<const VarDecl*> m_unit_vars; ///< local variables built from unit constants only
    bool m_report  = false;
    bool m_changed = false;
    int m_depth    = 0;

    bool differ(const UnitTag& a, const UnitTag& b) const {
      if (isSystemOnly(a) || isSystemOnly(b)) {
        // dimension unknown: only the unit systems can be compared
        const auto system_a = systemOf(a);
        const auto system_b = systemOf(b);
        return system_a && system_b && *system_a != *system_b;
      }
      if (!isKnown(a) || !isKnown(b) || a == b) {
        return false;
      }
      return m_check.strict() || (!isPure(a) && !isPure(b));
    }

    /// Common tag of values that should agree (sum, min/max, vector components)
    UnitTag join(const UnitTag& a, const UnitTag& b) const {
      if (a.kind == UnitTag::Unset || b.kind == UnitTag::Unset) {
        return makeTag(UnitTag::Unset);
      }
      if (a.kind == UnitTag::Unknown || b.kind == UnitTag::Unknown) {
        return makeTag(UnitTag::Unknown);
      }
      if (a.kind == UnitTag::Literal) {
        return b;
      }
      if (b.kind == UnitTag::Literal || a == b) {
        return a;
      }
      if (isSystemOnly(a) || isSystemOnly(b)) {
        const UnitTag& system = isSystemOnly(a) ? a : b;
        const UnitTag& other  = isSystemOnly(a) ? b : a;
        if (!m_check.strict() && isPure(other)) {
          return system;
        }
        if (systemOf(other) && *systemOf(other) == *systemOf(system)) {
          return isKnown(other) ? other : system;
        }
        return makeTag(UnitTag::Unknown);
      }
      if (!m_check.strict() && isPure(a)) {
        return b;
      }
      if (!m_check.strict() && isPure(b)) {
        return a;
      }
      return makeTag(UnitTag::Unknown);
    }

    template <typename Range> UnitTag joinArgs(const Range& args) {
      UnitTag result = makeTag(UnitTag::Literal);
      for (const Expr* arg : args) {
        result = join(result, eval(arg));
      }
      return result;
    }

    /// Expression built from unit constants and literals only, i.e. a unit or a conversion
    /// factor between systems such as `Acts::UnitConstants::mm / edm4eic::unit::mm`
    bool isUnitOnly(const Expr* expr) {
      expr = strip(expr);
      if (expr == nullptr) {
        return false;
      }
      if (isa<IntegerLiteral>(expr) || isa<FloatingLiteral>(expr)) {
        return true;
      }
      if (const auto* ref = dyn_cast<DeclRefExpr>(expr)) {
        const auto* var = dyn_cast<VarDecl>(ref->getDecl());
        if (var == nullptr || isa<ParmVarDecl>(var)) {
          return false;
        }
        if (var->isLocalVarDecl()) {
          return m_unit_vars.contains(var);
        }
        return isKnown(globalTag(var));
      }
      if (const auto* binary = dyn_cast<BinaryOperator>(expr)) {
        const Op op = classify(binary->getOpcode());
        return (op == Op::Mul || op == Op::Div) && isUnitOnly(binary->getLHS()) &&
               isUnitOnly(binary->getRHS());
      }
      return false;
    }

    /// Value without units: a literal, or a known value in which all units cancel
    bool isDimensionless(const Expr* expr) {
      const UnitTag tag = eval(expr);
      return tag.kind == UnitTag::Literal || isPure(tag);
    }

    /// Conversion factor, possibly scaled by dimensionless values, e.g.
    /// `Acts::UnitConstants::mm / edm4eic::unit::mm * m_cfg.scale`
    bool isScaledUnit(const Expr* expr) {
      if (isUnitOnly(expr)) {
        return true;
      }
      const auto* binary = dyn_cast_or_null<BinaryOperator>(strip(expr));
      if (binary == nullptr) {
        return false;
      }
      const Op op = classify(binary->getOpcode());
      if (op != Op::Mul && op != Op::Div) {
        return false;
      }
      const bool lhs = isScaledUnit(binary->getLHS());
      const bool rhs = isScaledUnit(binary->getRHS());
      return (lhs && rhs) || (lhs && isDimensionless(binary->getRHS())) ||
             (rhs && isDimensionless(binary->getLHS()));
    }

    /// Tag for a variable initialised with the expression, or for the argument of a power: only
    /// conversion factors may keep factors of several systems
    UnitTag evalInit(const Expr* init) {
      const UnitTag tag = evalRaw(init);
      return (isMixed(tag) && !(isConversion(tag) && isScaledUnit(init)))
                 ? makeTag(UnitTag::Unknown)
                 : tag;
    }

    UnitTag globalTag(const ValueDecl* decl) {
      auto& cache = m_check.globals();
      if (auto it = cache.find(decl); it != cache.end()) {
        return it->second;
      }
      cache[decl]      = makeTag(UnitTag::Unknown); // recursion guard
      UnitTag tag      = makeTag(UnitTag::Unknown);
      const Expr* init = nullptr;
      if (const auto* var = dyn_cast<VarDecl>(decl)) {
        if (auto unit = unitInfo(var)) {
          tag = makeTag(unit->system, unit->dims);
        } else if (!llvm::StringRef(var->getQualifiedNameAsString()).starts_with("dd4hep::") &&
                   var->getType().isConstQualified()) {
          init = var->getAnyInitializer();
        }
      } else if (const auto* field = dyn_cast<FieldDecl>(decl)) {
        init = field->getInClassInitializer();
      }
      if (init != nullptr) {
        tag = evalInit(init);
        if (tag.kind == UnitTag::Unset) {
          tag = makeTag(UnitTag::Unknown);
        }
      }
      cache[decl] = tag;
      return tag;
    }

    /// Tag of an expression; products may carry factors of several systems.
    UnitTag evalRaw(const Expr* expr) {
      struct DepthGuard {
        int& depth;
        explicit DepthGuard(int& d) : depth(d) { ++depth; }
        ~DepthGuard() { --depth; }
      } guard(m_depth);
      expr = strip(expr);
      if (expr == nullptr || m_depth > 100 || expr->isTypeDependent()) {
        return makeTag(UnitTag::Unknown);
      }
      if (isa<IntegerLiteral>(expr) || isa<FloatingLiteral>(expr) ||
          isa<CXXBoolLiteralExpr>(expr)) {
        return makeTag(UnitTag::Literal);
      }
      if (const auto* ref = dyn_cast<DeclRefExpr>(expr)) {
        const auto* var = dyn_cast<VarDecl>(ref->getDecl());
        if (var == nullptr) {
          return makeTag(UnitTag::Unknown);
        }
        if (auto it = m_vars.find(var); it != m_vars.end()) {
          if (it->second.kind == UnitTag::Unset && m_report) {
            return makeTag(UnitTag::Unknown);
          }
          return it->second;
        }
        if (isa<ParmVarDecl>(var)) {
          return makeTag(UnitTag::Unknown);
        }
        if (var->isLocalVarDecl()) {
          return makeTag(m_report ? UnitTag::Unknown : UnitTag::Unset);
        }
        return globalTag(var);
      }
      if (const auto* member = dyn_cast<MemberExpr>(expr)) {
        const auto* field = dyn_cast<FieldDecl>(member->getMemberDecl());
        if (field == nullptr) {
          return makeTag(UnitTag::Unknown);
        }
        const auto* record = dyn_cast<CXXRecordDecl>(field->getParent());
        if (isEdmRecord(record)) {
          // components have the unit of the vector; position covariances have one unit for
          // all components (not Cov4f and Cov6f, which mix dimensions)
          if (record->getName().starts_with("Vector") ||
              llvm::StringSwitch<bool>(record->getName())
                  .Cases("Cov2f", "Cov3f", "CovDiag3f", true)
                  .Default(false)) {
            return eval(member->getBase());
          }
          if (auto dims = edmDims(field->getName())) {
            return makeTag(EDM, *dims);
          }
          return makeTag(UnitTag::Unknown);
        }
        return globalTag(field);
      }
      if (const auto* subscript = dyn_cast<ArraySubscriptExpr>(expr)) {
        return eval(subscript->getBase());
      }
      if (const auto* unary = dyn_cast<UnaryOperator>(expr)) {
        if (unary->getOpcode() == UO_Deref) {
          return eval(unary->getSubExpr());
        }
        return makeTag(UnitTag::Unknown);
      }
      if (const auto* binary = dyn_cast<BinaryOperator>(expr)) {
        return evalBinary(classify(binary->getOpcode()), binary->getLHS(), binary->getRHS());
      }
      if (const auto* conditional = dyn_cast<ConditionalOperator>(expr)) {
        return join(eval(conditional->getTrueExpr()), eval(conditional->getFalseExpr()));
      }
      if (const auto* call = dyn_cast<CXXOperatorCallExpr>(expr)) {
        if (call->getNumArgs() == 2) {
          if (call->getOperator() == OO_Subscript || call->getOperator() == OO_Call) {
            return eval(call->getArg(0));
          }
          return evalBinary(classify(call->getOperator()), call->getArg(0), call->getArg(1));
        }
        if (call->getNumArgs() == 1 &&
            (call->getOperator() == OO_Star || call->getOperator() == OO_Minus)) {
          return eval(call->getArg(0));
        }
        return makeTag(UnitTag::Unknown);
      }
      if (const auto* literal = dyn_cast<UserDefinedLiteral>(expr)) {
        const auto* callee = literal->getDirectCallee();
        const auto* suffix = literal->getUDSuffix();
        if (callee != nullptr && suffix != nullptr &&
            llvm::StringRef(callee->getQualifiedNameAsString()).starts_with("Acts::UnitLiterals")) {
          if (auto dims = unitDims(suffix->getName().ltrim('_'))) {
            return makeTag(ACTS, *dims);
          }
        }
        return makeTag(UnitTag::Unknown);
      }
      if (const auto* call = dyn_cast<CXXMemberCallExpr>(expr)) {
        return evalMemberCall(call);
      }
      if (const auto* call = dyn_cast<CallExpr>(expr)) {
        return evalFreeCall(call);
      }
      if (const auto* construct = dyn_cast<CXXConstructExpr>(expr)) {
        if (construct->getNumArgs() == 0) {
          return makeTag(UnitTag::Literal);
        }
        return joinArgs(construct->arguments());
      }
      if (const auto* list = dyn_cast<InitListExpr>(expr)) {
        return joinArgs(list->inits());
      }
      return makeTag(UnitTag::Unknown);
    }

    /// Tag of an expression that is consumed as a value: a product with factors of several
    /// systems is reported where it is formed, and unknown afterwards.
    UnitTag eval(const Expr* expr) {
      const UnitTag tag = evalRaw(expr);
      return isMixed(tag) ? makeTag(UnitTag::Unknown) : tag;
    }

    UnitTag evalBinary(Op op, const Expr* lhs, const Expr* rhs) {
      switch (op) {
      case Op::Mul:
        return combine(evalRaw(lhs), evalRaw(rhs), +1);
      case Op::Div:
        return combine(evalRaw(lhs), evalRaw(rhs), -1);
      case Op::Additive:
        return join(eval(lhs), eval(rhs));
      case Op::Assign:
      case Op::AddAssign: {
        // the value of an assignment is the assigned-to object: `x = 0` keeps the unit of x
        const UnitTag value = eval(rhs);
        return value.kind == UnitTag::Literal ? eval(lhs) : value;
      }
      default:
        return makeTag(UnitTag::Unknown);
      }
    }

    UnitTag evalMemberCall(const CXXMemberCallExpr* call) {
      const auto* method = call->getMethodDecl();
      if (method == nullptr || method->getIdentifier() == nullptr) {
        return makeTag(UnitTag::Unknown);
      }
      llvm::StringRef name = method->getName();
      if (isEdmRecord(method->getParent())) {
        if (name.consume_front("get")) {
          if (auto dims = edmDims(name)) {
            return makeTag(EDM, *dims);
          }
        }
        return makeTag(UnitTag::Unknown);
      }
      enum class Kind { None, Component, Square, Pure };
      const Kind kind =
          llvm::StringSwitch<Kind>(name)
              .Cases("x", "y", "z", "X", "Y", "Z", "r", "R", Kind::Component)
              .Cases("mag", "Mag", "rho", "Rho", "perp", "Perp", "norm", "Pt", Kind::Component)
              .Cases("begin", "end", "front", "back", "at", "value", Kind::Component)
              .Cases("mag2", "Mag2", "perp2", "Perp2", "squaredNorm", Kind::Square)
              .Cases("theta", "Theta", "phi", "Phi", "eta", "Eta", "unit", "Unit", "normalized",
                     Kind::Pure)
              .Default(Kind::None);
      switch (kind) {
      case Kind::Component:
        return eval(call->getImplicitObjectArgument());
      case Kind::Square: {
        const UnitTag tag = eval(call->getImplicitObjectArgument());
        return combine(tag, tag, +1);
      }
      case Kind::Pure:
        return makeTag(UnitTag::Known);
      default:
        return evalBody(method, call);
      }
    }

    /// Tag of the value returned by a call of a function whose body is visible: the body is
    /// analysed with the tags of the arguments bound to the parameters.
    UnitTag evalBody(const FunctionDecl* callee, const CallExpr* call) {
      static constexpr int max_call_depth = 4;
      const FunctionDecl* definition      = nullptr;
      if (!callee->hasBody(definition) || definition == nullptr ||
          definition->isDependentContext() || definition->isVariadic() ||
          definition->isInStdNamespace() || !definition->getReturnType()->isFloatingType() ||
          definition->getNumParams() != call->getNumArgs() ||
          m_check.callDepth() >= max_call_depth) {
        return makeTag(UnitTag::Unknown);
      }
      std::string key(reinterpret_cast<const char*>(&definition), sizeof(definition));
      llvm::SmallVector<UnitTag, 4> args;
      for (const Expr* arg : call->arguments()) {
        const UnitTag tag = evalInit(arg);
        if (tag.kind == UnitTag::Unset) {
          return tag;
        }
        args.push_back(tag);
        key.push_back(static_cast<char>(tag.kind));
        key.append(reinterpret_cast<const char*>(tag.exponents.data()), tag.exponents.size());
      }
      auto& cache = m_check.calls();
      if (auto it = cache.find(key); it != cache.end()) {
        return it->second;
      }
      cache[key] = makeTag(UnitTag::Unknown); // recursion guard
      Analyzer body(m_check, m_context);
      for (unsigned i = 0; i < definition->getNumParams(); ++i) {
        body.m_vars[definition->getParamDecl(i)] = args[i];
      }
      ++m_check.callDepth();
      const UnitTag tag = body.returnTag(definition->getBody());
      --m_check.callDepth();
      cache[key] = tag;
      return tag;
    }

    /// Common tag of the values returned from a function body
    UnitTag returnTag(const Stmt* body) {
      static constexpr int max_passes = 32;
      for (int iteration = 0; iteration < max_passes; ++iteration) {
        m_changed = false;
        visit(body, false);
        if (!m_changed) {
          break;
        }
      }
      UnitTag result = makeTag(UnitTag::Literal);
      bool found     = false;
      collectReturns(body, result, found);
      return (found && result.kind != UnitTag::Unset) ? result : makeTag(UnitTag::Unknown);
    }

    void collectReturns(const Stmt* stmt, UnitTag& result, bool& found) {
      if (stmt == nullptr || isa<LambdaExpr>(stmt)) {
        return;
      }
      if (const auto* ret = dyn_cast<ReturnStmt>(stmt)) {
        if (ret->getRetValue() != nullptr) {
          result =
              found ? join(result, evalInit(ret->getRetValue())) : evalInit(ret->getRetValue());
          found = true;
        }
        return;
      }
      for (const Stmt* child : stmt->children()) {
        collectReturns(child, result, found);
      }
    }

    UnitTag evalFreeCall(const CallExpr* call) {
      const auto* callee = call->getDirectCallee();
      if (callee == nullptr || callee->getIdentifier() == nullptr || call->getNumArgs() == 0) {
        return makeTag(UnitTag::Unknown);
      }
      enum class Kind { None, Same, Sqrt, Square, Pow, Pure };
      const Kind kind = llvm::StringSwitch<Kind>(callee->getName())
                            .Cases("abs", "fabs", "hypot", "min", "max", "fmin", "fmax", "copysign",
                                   "fmod", Kind::Same)
                            .Cases("clamp", "magnitude", "magnitudeTransverse",
                                   "magnitudeLongitudinal", "norm", Kind::Same)
                            .Case("sqrt", Kind::Sqrt)
                            .Case("square", Kind::Square)
                            .Case("pow", Kind::Pow)
                            .Cases("sin", "cos", "tan", "asin", "acos", "atan", "atan2", "exp",
                                   "log", "log10", Kind::Pure)
                            .Cases("sinh", "cosh", "tanh", "eta", "anglePolar", "angleAzimuthal",
                                   "angleBetween", Kind::Pure)
                            .Default(Kind::None);
      switch (kind) {
      case Kind::Same:
        return joinArgs(call->arguments());
      case Kind::Sqrt:
        return scale(evalInit(call->getArg(0)), 1, 2);
      case Kind::Square:
        return scale(evalInit(call->getArg(0)), 2, 1);
      case Kind::Pow: {
        const UnitTag base = evalInit(call->getArg(0));
        if (!isKnown(base) || isPure(base)) {
          return base;
        }
        Expr::EvalResult exponent;
        if (call->getNumArgs() == 2 && !call->getArg(1)->isValueDependent() &&
            call->getArg(1)->EvaluateAsInt(exponent, callee->getASTContext())) {
          return scale(base, static_cast<int>(exponent.Val.getInt().getExtValue()), 1);
        }
        return makeTag(UnitTag::Unknown);
      }
      case Kind::Pure:
        return makeTag(UnitTag::Known);
      default:
        break;
      }
      const FunctionDecl* definition = nullptr;
      if (callee->hasBody(definition) && !callee->isInStdNamespace()) {
        return evalBody(callee, call);
      }
      // No visible body. A function without object state that is called with values of one
      // unit system returns a value in that system, of unknown dimension.
      if (const auto* method = dyn_cast<CXXMethodDecl>(callee);
          (method != nullptr && !method->isStatic()) || isa<CXXOperatorCallExpr>(call) ||
          !callee->getReturnType()->isFloatingType()) {
        return makeTag(UnitTag::Unknown);
      }
      std::optional<int> system;
      for (const Expr* arg : call->arguments()) {
        const UnitTag tag = eval(arg);
        if (tag.kind == UnitTag::Unset) {
          return tag;
        }
        if (tag.kind == UnitTag::Literal || isPure(tag)) {
          continue;
        }
        const auto arg_system = systemOf(tag);
        if (!arg_system || (system && *system != *arg_system)) {
          return makeTag(UnitTag::Unknown);
        }
        system = arg_system;
      }
      return system ? makeSystemTag(*system) : makeTag(UnitTag::Unknown);
    }

    /// Local variable that an assignment target or output argument refers to
    static const VarDecl* targetVar(const Expr* expr) {
      while (expr != nullptr) {
        expr = expr->IgnoreParenImpCasts();
        if (const auto* ref = dyn_cast<DeclRefExpr>(expr)) {
          const auto* var = dyn_cast<VarDecl>(ref->getDecl());
          return (var != nullptr && (var->isLocalVarDecl() || isa<ParmVarDecl>(var))) ? var
                                                                                      : nullptr;
        }
        if (const auto* unary = dyn_cast<UnaryOperator>(expr);
            unary != nullptr && unary->getOpcode() == UO_AddrOf) {
          expr = unary->getSubExpr();
        } else if (const auto* subscript = dyn_cast<ArraySubscriptExpr>(expr)) {
          expr = subscript->getBase();
        } else if (const auto* call = dyn_cast<CXXOperatorCallExpr>(expr);
                   call != nullptr && call->getOperator() == OO_Subscript) {
          expr = call->getArg(0);
        } else if (const auto* member = dyn_cast<MemberExpr>(expr);
                   member != nullptr && llvm::StringSwitch<bool>(member->getMemberDecl()->getName())
                                            .Cases("x", "y", "z", true)
                                            .Default(false)) {
          expr = member->getBase();
        } else {
          return nullptr;
        }
      }
      return nullptr;
    }

    void setVar(const VarDecl* var, UnitTag tag, SourceLocation loc) {
      if (var == nullptr || tag.kind == UnitTag::Unset) {
        return;
      }
      UnitTag& current = m_vars.try_emplace(var, makeTag(UnitTag::Unset)).first->second;
      if (current.kind == UnitTag::Unknown) {
        return;
      }
      if (tag.kind == UnitTag::Literal) {
        if (current.kind == UnitTag::Unset) {
          current   = tag;
          m_changed = true;
        }
        return;
      }
      if (tag.kind != UnitTag::Unknown && (isSystemOnly(tag) || isSystemOnly(current))) {
        // Unset -> Literal -> dimensionless -> System -> Known: only move forward
        const bool forward =
            isSystemOnly(tag)
                ? (current.kind == UnitTag::Unset || current.kind == UnitTag::Literal ||
                   (isPure(current) && !m_check.strict()))
                : (systemOf(tag) && *systemOf(tag) == *systemOf(current));
        if (forward) {
          current   = tag;
          m_changed = true;
        } else if (m_report && differ(current, tag)) {
          m_check.diag(loc, "'%0' holds a value in %1 but is assigned a value in %2")
              << var->getName() << toString(current) << toString(tag);
        }
        return;
      }
      if (tag.kind == UnitTag::Unknown || !isKnown(current) ||
          (isPure(current) && !m_check.strict() && !(current == tag))) {
        current   = tag;
        m_changed = true;
        return;
      }
      if (m_report && differ(current, tag)) {
        m_check.diag(loc, "'%0' holds a value in %1 but is assigned a value in %2")
            << var->getName() << toString(current) << toString(tag);
      }
    }

    // ---- suggested fixes ----

    SourceLocation endOf(const Expr* expr) const {
      return Lexer::getLocForEndOfToken(expr->getEndLoc(), 0, m_context.getSourceManager(),
                                        m_context.getLangOpts());
    }

    static bool inMacro(const Expr* expr) {
      return expr->getBeginLoc().isMacroID() || expr->getEndLoc().isMacroID();
    }

    /// Append `suffix` to the expression, in parentheses where precedence requires it
    std::optional<Fix> suffixFix(const Expr* expr, const std::string& suffix) const {
      const SourceLocation end = endOf(expr);
      if (inMacro(expr) || end.isInvalid()) {
        return std::nullopt;
      }
      Fix fix;
      const Expr* inner = expr->IgnoreImplicit();
      bool parens       = isa<ConditionalOperator>(inner);
      if (const auto* binary = dyn_cast<BinaryOperator>(inner)) {
        parens = !isProduct(binary);
      } else if (const auto* call = dyn_cast<CXXOperatorCallExpr>(inner)) {
        parens = call->getNumArgs() == 2 && call->getOperator() != OO_Star &&
                 call->getOperator() != OO_Slash && call->getOperator() != OO_Subscript &&
                 call->getOperator() != OO_Call;
      }
      if (parens) {
        fix.hints.push_back(FixItHint::CreateInsertion(expr->getBeginLoc(), "("));
        fix.hints.push_back(FixItHint::CreateInsertion(end, ")" + suffix));
      } else {
        fix.hints.push_back(FixItHint::CreateInsertion(end, suffix));
      }
      return fix;
    }

    struct Factor {
      const Expr* expr;
      int sign;              ///< +1: multiplies the product, -1: divides it
      SourceLocation op_loc; ///< operator in front of the factor (invalid for the first factor)
      bool insertable;       ///< a factor inserted at op_loc multiplies the whole product
    };

    void flatten(const Expr* expr, int sign, SourceLocation op_loc, bool insertable,
                 llvm::SmallVectorImpl<Factor>& factors) {
      const auto* binary = dyn_cast<BinaryOperator>(expr->IgnoreParenImpCasts());
      if (binary == nullptr || (binary->getOpcode() != BO_Mul && binary->getOpcode() != BO_Div)) {
        factors.push_back({expr, sign, op_loc, insertable});
        return;
      }
      const bool divide = binary->getOpcode() == BO_Div;
      flatten(binary->getLHS(), sign, op_loc, insertable, factors);
      // inside a parenthesised divisor, multiplication and division are swapped
      flatten(binary->getRHS(), divide ? -sign : sign, binary->getOperatorLoc(),
              insertable && !(divide && isProduct(binary->getRHS())), factors);
    }

    /// Fix for an EDM value that is multiplied or divided by a unit of another system:
    ///  - conversion `x * dd4hep::mm`: insert the EDM unit, `x / edm4eic::unit::mm * dd4hep::mm`
    ///  - number `x / dd4hep::GeV`: use the EDM unit, `x / edm4eic::unit::GeV`
    std::optional<Fix> productFix(const Expr* root) {
      llvm::SmallVector<Factor, 8> factors;
      flatten(root, +1, SourceLocation(), true, factors);
      UnitTag value = makeTag(UnitTag::Literal);
      std::optional<UnitInfo> unit;
      const Factor* unit_factor   = nullptr;
      const DeclRefExpr* unit_ref = nullptr;
      for (const Factor& factor : factors) {
        const auto* ref = dyn_cast<DeclRefExpr>(factor.expr->IgnoreParenImpCasts());
        const auto* var = ref != nullptr ? dyn_cast<VarDecl>(ref->getDecl()) : nullptr;
        if (auto info = var != nullptr ? unitInfo(var) : std::nullopt) {
          if (unit) {
            return std::nullopt; // more than one unit: ambiguous
          }
          unit        = info;
          unit_factor = &factor;
          unit_ref    = ref;
        } else {
          value = combine(value, evalRaw(factor.expr), factor.sign);
        }
      }
      const auto dim = singleDimension(value, EDM);
      if (!unit || unit->system == EDM || !dim || baseUnit(dim->dimension) == nullptr ||
          inMacro(root) || inMacro(unit_ref)) {
        return std::nullopt;
      }
      for (int i = 0; i < NDIM; ++i) {
        if (unit->dims[i] != (i == dim->dimension ? 1 : 0)) {
          return std::nullopt;
        }
      }
      Fix fix;
      fix.needs_edm = true;
      if (unit_factor->sign == dim->exponent) {
        // conversion to the unit's system
        if (!unit_factor->insertable) {
          return std::nullopt;
        }
        const std::string factor = std::string(dim->exponent > 0 ? "/ " : "* ") +
                                   "edm4eic::unit::" + baseUnit(dim->dimension);
        if (unit_factor->op_loc.isValid()) {
          fix.hints.push_back(FixItHint::CreateInsertion(unit_factor->op_loc, factor + " "));
        } else if (const SourceLocation end = endOf(root); end.isValid()) {
          fix.hints.push_back(FixItHint::CreateInsertion(end, " " + factor));
        } else {
          return std::nullopt;
        }
        return fix;
      }
      // value expressed as a number in the unit: the unit must be the EDM one
      if (!edmHasUnit(unit->name)) {
        return std::nullopt;
      }
      fix.hints.push_back(
          FixItHint::CreateReplacement(CharSourceRange::getTokenRange(unit_ref->getSourceRange()),
                                       "edm4eic::unit::" + unit->name));
      fix.neutral =
          (unit->system == DD4HEP && dim->dimension == ENERGY) ||
          (unit->system == ACTS && (dim->dimension == LENGTH || dim->dimension == ENERGY));
      return fix;
    }

    /// Emit a warning with its fix: on the warning itself if the fix keeps the numerical value
    /// (or the FixValueChanging option is set), otherwise on a note.
    template <typename... Args>
    void report(SourceLocation loc, const std::optional<Fix>& fix, llvm::StringRef message,
                const Args&... args) {
      const bool on_warning  = fix && (fix->neutral || m_check.fixValueChanging());
      const std::string text = (message + ((fix && !fix->neutral && on_warning)
                                               ? " (the suggested fix changes the numerical value)"
                                               : ""))
                                   .str();
      {
        auto builder = m_check.diag(loc, text);
        (builder << ... << args);
        if (on_warning) {
          addHints(builder, *fix, loc);
        }
      }
      if (fix && !on_warning) {
        auto note =
            m_check.diag(loc, "the suggested fix changes the numerical value", DiagnosticIDs::Note);
        addHints(note, *fix, loc);
      }
    }

    void addHints(DiagnosticBuilder& builder, const Fix& fix, SourceLocation loc) {
      for (const FixItHint& hint : fix.hints) {
        builder << hint;
      }
      const SourceManager& sm = m_context.getSourceManager();
      const FileID file       = sm.getFileID(sm.getExpansionLoc(loc));
      if (fix.needs_edm) {
        if (auto include = m_check.includeFix(file, "<edm4eic/unit_system.h>")) {
          builder << *include;
        }
      }
      if (fix.needs_dd4hep) {
        if (auto include = m_check.includeFix(file, "<DD4hep/DD4hepUnits.h>")) {
          builder << *include;
        }
      }
    }

    void checkSame(const Expr* lhs, const Expr* rhs, SourceLocation loc, llvm::StringRef what) {
      if (!m_report) {
        return;
      }
      const UnitTag a = eval(lhs);
      const UnitTag b = eval(rhs);
      if (differ(a, b)) {
        m_check.diag(loc, "%0 of values with different units: %1 and %2")
            << what << toString(a) << toString(b);
      }
    }

    /// Values handed to DD4hep must not carry another system's units
    void checkDD4hepArgument(const Expr* arg, llvm::StringRef callee) {
      arg = strip(arg);
      if (arg == nullptr) {
        return;
      }
      if (const auto* list = dyn_cast<InitListExpr>(arg)) {
        for (const Expr* init : list->inits()) {
          checkDD4hepArgument(init, callee);
        }
        return;
      }
      if (const auto* construct = dyn_cast<CXXConstructExpr>(arg);
          construct != nullptr && construct->getNumArgs() > 1) {
        for (const Expr* sub : construct->arguments()) {
          checkDD4hepArgument(sub, callee);
        }
        return;
      }
      const UnitTag tag = eval(arg);
      if (((isKnown(tag) && !isPure(tag)) || isSystemOnly(tag)) && !hasSystem(tag, DD4HEP)) {
        std::optional<Fix> fix;
        if (const auto dim = singleDimension(tag, EDM);
            dim && dim->exponent == 1 && baseUnit(dim->dimension) != nullptr) {
          const std::string unit = baseUnit(dim->dimension);
          fix = suffixFix(arg, " / edm4eic::unit::" + unit + " * dd4hep::" + unit);
          if (fix) {
            fix->neutral      = dim->dimension == ENERGY;
            fix->needs_edm    = true;
            fix->needs_dd4hep = true;
          }
        }
        report(arg->getExprLoc(), fix, "value in %0 passed to '%1', which expects DD4hep units",
               toString(tag), callee);
      }
    }

    void handleBinary(Op op, const Expr* lhs, const Expr* rhs, SourceLocation loc) {
      switch (op) {
      case Op::Additive:
        checkSame(lhs, rhs, loc, "sum or difference");
        break;
      case Op::Compare:
        checkSame(lhs, rhs, loc, "comparison");
        break;
      case Op::Assign:
      case Op::AddAssign:
        if (const VarDecl* var = targetVar(lhs)) {
          setVar(var, eval(rhs), loc);
        } else {
          checkSame(lhs, rhs, loc, "assignment");
        }
        break;
      case Op::MulAssign: {
        const UnitTag tag = eval(rhs);
        if (tag.kind != UnitTag::Literal && !isPure(tag)) {
          setVar(targetVar(lhs), makeTag(UnitTag::Unknown), loc);
        }
        break;
      }
      default:
        break;
      }
    }

    void handleCall(const CallExpr* call) {
      const auto* callee = call->getDirectCallee();
      if (callee == nullptr) {
        return;
      }
      // output arguments lose their tag (not for function templates: forwarding references of
      // e.g. logging calls would discard the tag of every logged variable)
      const bool check_outputs = callee->getPrimaryTemplate() == nullptr;
      const unsigned offset =
          (isa<CXXOperatorCallExpr>(call) && isa<CXXMethodDecl>(callee)) ? 1 : 0;
      for (unsigned i = offset; check_outputs && i < call->getNumArgs(); ++i) {
        if (i - offset >= callee->getNumParams()) {
          break;
        }
        const QualType type = callee->getParamDecl(i - offset)->getType();
        const bool is_output =
            (type->isLValueReferenceType() && !type.getNonReferenceType().isConstQualified()) ||
            (type->isPointerType() && !type->getPointeeType().isConstQualified());
        if (is_output) {
          setVar(targetVar(call->getArg(i)), makeTag(UnitTag::Unknown), call->getExprLoc());
        }
      }
      const auto* member_call = dyn_cast<CXXMemberCallExpr>(call);
      if (member_call == nullptr) {
        if (m_report && callee->getIdentifier() != nullptr && call->getNumArgs() == 2 &&
            llvm::StringSwitch<bool>(callee->getName())
                .Cases("min", "max", "fmin", "fmax", "hypot", "atan2", true)
                .Default(false)) {
          checkSame(call->getArg(0), call->getArg(1), call->getExprLoc(), "arguments");
        }
        return;
      }
      const auto* method = member_call->getMethodDecl();
      if (method == nullptr || method->getIdentifier() == nullptr) {
        return;
      }
      llvm::StringRef name = method->getName();
      if (isEdmRecord(method->getParent())) {
        // EDM setters
        if (m_report && call->getNumArgs() == 1 && name.consume_front("set")) {
          if (auto dims = edmDims(name)) {
            const UnitTag expected = makeTag(EDM, *dims);
            const UnitTag actual   = eval(call->getArg(0));
            if (differ(expected, actual)) {
              std::optional<Fix> fix;
              if (const auto dim = singleDimension(expected, EDM);
                  dim && isPure(actual) && baseUnit(dim->dimension) != nullptr) {
                // a plain number: state the EDM unit it is in
                fix = suffixFix(call->getArg(0), std::string(dim->exponent > 0 ? " * " : " / ") +
                                                     "edm4eic::unit::" + baseUnit(dim->dimension));
                if (fix) {
                  fix->needs_edm = true;
                }
              }
              report(call->getArg(0)->getExprLoc(), fix,
                     "value in %0 passed to '%1', which stores %2", toString(actual),
                     method->getName(), toString(expected));
            }
          }
        }
        return;
      }
      if (isDD4hepRecord(method->getParent())) {
        if (m_report) {
          for (const Expr* arg : call->arguments()) {
            checkDD4hepArgument(arg, method->getQualifiedNameAsString());
          }
        }
        return;
      }
      // setters of local vectors and containers
      if (llvm::StringSwitch<bool>(name)
              .Cases("SetXYZ", "SetX", "SetY", "SetZ", "SetCoordinates", "push_back", true)
              .Default(false)) {
        setVar(targetVar(member_call->getImplicitObjectArgument()), joinArgs(call->arguments()),
               call->getExprLoc());
      }
    }

    void visitAll(const Stmt* body, const CXXConstructorDecl* constructor) {
      if (constructor != nullptr) {
        for (const auto* init : constructor->inits()) {
          if (init->isWritten()) {
            visit(init->getInit(), false);
          }
        }
      }
      visit(body, false);
    }

    void visit(const Stmt* stmt, bool parent_is_product) {
      if (stmt == nullptr) {
        return;
      }
      if (const auto* lambda = dyn_cast<LambdaExpr>(stmt)) {
        visit(lambda->getBody(), false);
        return;
      }
      bool is_product = false;
      if (const auto* decl_stmt = dyn_cast<DeclStmt>(stmt)) {
        for (const auto* decl : decl_stmt->decls()) {
          if (const auto* var = dyn_cast<VarDecl>(decl); var != nullptr && var->hasInit()) {
            if (isUnitOnly(var->getInit())) {
              m_unit_vars.insert(var);
            }
            setVar(var, evalInit(var->getInit()), var->getLocation());
          }
        }
      } else if (const auto* binary = dyn_cast<BinaryOperator>(stmt)) {
        const Op op = classify(binary->getOpcode());
        is_product  = (op == Op::Mul || op == Op::Div);
        handleBinary(op, binary->getLHS(), binary->getRHS(), binary->getOperatorLoc());
      } else if (const auto* call = dyn_cast<CallExpr>(stmt)) {
        if (const auto* op_call = dyn_cast<CXXOperatorCallExpr>(call);
            op_call != nullptr && op_call->getNumArgs() == 2) {
          const Op op = classify(op_call->getOperator());
          is_product  = (op == Op::Mul || op == Op::Div);
          handleBinary(op, op_call->getArg(0), op_call->getArg(1), op_call->getOperatorLoc());
        }
        handleCall(call);
      } else if (const auto* construct = dyn_cast<CXXConstructExpr>(stmt)) {
        if (m_report && construct->getNumArgs() > 1 &&
            llvm::StringRef(construct->getType().getAsString()).contains("dd4hep::")) {
          for (const Expr* arg : construct->arguments()) {
            checkDD4hepArgument(arg, construct->getType().getAsString());
          }
        }
      }
      if (is_product && !parent_is_product && m_report) {
        const auto* expr  = cast<Expr>(stmt);
        const UnitTag tag = evalRaw(expr);
        if (isMixed(tag) && !(isConversion(tag) && isScaledUnit(expr))) {
          report(expr->getExprLoc(), productFix(expr),
                 "product mixes unit systems (%0); convert with 'value / <unit of source "
                 "system> * <unit of target system>'",
                 toString(tag));
        }
      }
      bool transparent = isa<ParenExpr>(stmt) || isa<ImplicitCastExpr>(stmt) ||
                         isa<MaterializeTemporaryExpr>(stmt) || isa<ExprWithCleanups>(stmt) ||
                         isa<CXXBindTemporaryExpr>(stmt);
      if (const auto* unary = dyn_cast<UnaryOperator>(stmt)) {
        transparent = unary->getOpcode() == UO_Minus || unary->getOpcode() == UO_Plus;
      }
      for (const Stmt* child : stmt->children()) {
        visit(child, is_product || (transparent && parent_is_product));
      }
    }
  };

} // namespace

UnitConsistencyCheck::UnitConsistencyCheck(llvm::StringRef name,
                                           clang::tidy::ClangTidyContext* context)
    : ClangTidyCheck(name, context)
    , m_strict(Options.get("StrictDimensionless", false))
    , m_fix_value_changing(Options.get("FixValueChanging", false))
    , m_inserter(clang::tidy::utils::IncludeSorter::IS_LLVM, areDiagsSelfContained()) {}

void UnitConsistencyCheck::registerPPCallbacks(const SourceManager& /*source_manager*/,
                                               Preprocessor* pp,
                                               Preprocessor* /*module_expander*/) {
  m_inserter.registerPreprocessor(pp);
}

void UnitConsistencyCheck::storeOptions(clang::tidy::ClangTidyOptions::OptionMap& opts) {
  Options.store(opts, "StrictDimensionless", m_strict);
  Options.store(opts, "FixValueChanging", m_fix_value_changing);
}

void UnitConsistencyCheck::registerMatchers(MatchFinder* finder) {
  finder->addMatcher(
      functionDecl(isDefinition(), unless(isImplicit()), unless(isExpansionInSystemHeader()))
          .bind("function"),
      this);
  finder->addMatcher(
      fieldDecl(hasInClassInitializer(expr().bind("init")), unless(isExpansionInSystemHeader())),
      this);
}

void UnitConsistencyCheck::check(const MatchFinder::MatchResult& result) {
  if (const auto* init = result.Nodes.getNodeAs<Expr>("init")) {
    if (!init->isInstantiationDependent()) {
      Analyzer(*this, *result.Context).run(init);
    }
    return;
  }
  const auto* function = result.Nodes.getNodeAs<FunctionDecl>("function");
  if (function == nullptr || function->isDependentContext() || !function->hasBody()) {
    return;
  }
  // lambdas are analysed as part of the enclosing function, where captured variables are known
  if (const auto* method = dyn_cast<CXXMethodDecl>(function);
      method != nullptr && method->getParent()->isLambda()) {
    return;
  }
  Analyzer(*this, *result.Context).run(function->getBody(), dyn_cast<CXXConstructorDecl>(function));
}

} // namespace eicrecon::tidy
