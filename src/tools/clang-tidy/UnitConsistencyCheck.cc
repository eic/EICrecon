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

  /// Per-function analysis: fixed-point iteration over variable tags, then a reporting pass.
  class Analyzer {
  public:
    explicit Analyzer(UnitConsistencyCheck& check) : m_check(check) {}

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
    llvm::DenseMap<const VarDecl*, UnitTag> m_vars;
    llvm::DenseSet<const VarDecl*> m_unit_vars; ///< local variables built from unit constants only
    bool m_report  = false;
    bool m_changed = false;
    int m_depth    = 0;

    bool differ(const UnitTag& a, const UnitTag& b) const {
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

    /// Tag for a variable initialised with the expression: only conversion factors may keep
    /// factors of several systems
    UnitTag evalInit(const Expr* init) {
      const UnitTag tag = evalRaw(init);
      return (isMixed(tag) && !(isConversion(tag) && isUnitOnly(init))) ? makeTag(UnitTag::Unknown)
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
        if (system && !name.contains("::")) {
          if (auto dims = unitDims(name)) {
            tag = makeTag(*system, *dims);
          }
        } else if (!system && var->getType().isConstQualified()) {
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
          if (record->getName().starts_with("Vector")) {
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
        return makeTag(UnitTag::Unknown);
      }
    }

    UnitTag evalFreeCall(const CallExpr* call) {
      const auto* callee = call->getDirectCallee();
      if (callee == nullptr || callee->getIdentifier() == nullptr || call->getNumArgs() == 0) {
        return makeTag(UnitTag::Unknown);
      }
      enum class Kind { None, Same, Sqrt, Pow, Pure };
      const Kind kind = llvm::StringSwitch<Kind>(callee->getName())
                            .Cases("abs", "fabs", "hypot", "min", "max", "fmin", "fmax", "copysign",
                                   "fmod", Kind::Same)
                            .Cases("clamp", "magnitude", "magnitudeTransverse",
                                   "magnitudeLongitudinal", "norm", Kind::Same)
                            .Case("sqrt", Kind::Sqrt)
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
        return scale(eval(call->getArg(0)), 1, 2);
      case Kind::Pow: {
        const UnitTag base = eval(call->getArg(0));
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
        return makeTag(UnitTag::Unknown);
      }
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
      if (isKnown(tag) && !isPure(tag) && !hasSystem(tag, DD4HEP)) {
        m_check.diag(arg->getExprLoc(), "value in %0 passed to '%1', which expects DD4hep units")
            << toString(tag) << callee;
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
              m_check.diag(call->getArg(0)->getExprLoc(),
                           "value in %0 passed to '%1', which stores %2")
                  << toString(actual) << method->getName() << toString(expected);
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
        if (isMixed(tag) && !(isConversion(tag) && isUnitOnly(expr))) {
          m_check.diag(expr->getExprLoc(),
                       "product mixes unit systems (%0); convert with 'value / <unit of source "
                       "system> * <unit of target system>'")
              << toString(tag) << expr->getSourceRange();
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
    : ClangTidyCheck(name, context), m_strict(Options.get("StrictDimensionless", false)) {}

void UnitConsistencyCheck::storeOptions(clang::tidy::ClangTidyOptions::OptionMap& opts) {
  Options.store(opts, "StrictDimensionless", m_strict);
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
      Analyzer(*this).run(init);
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
  Analyzer(*this).run(function->getBody(), dyn_cast<CXXConstructorDecl>(function));
}

} // namespace eicrecon::tidy
