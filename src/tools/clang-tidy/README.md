# EICrecon clang-tidy plugin

Project-specific clang-tidy checks, built as a plugin that is loaded with `clang-tidy -load`.
The plugin is not part of the EICrecon build. The file name below is the one on Linux
(`libEICreconTidy.so`); on other platforms use the module that CMake builds. It must be built against the same LLVM version as
the `clang-tidy` that loads it.

```bash
cmake -S src/tools/clang-tidy -B build-tidy -DClang_DIR=$(llvm-config --cmakedir)/../clang
cmake --build build-tidy
ctest --test-dir build-tidy --output-on-failure
run-clang-tidy -p build -load $PWD/build-tidy/libEICreconTidy.so -checks='-*,eicrecon-*'
```

The checks are enabled in the top-level `.clang-tidy`; clang-tidy ignores them when the plugin is
not loaded. The `clang-tidy` CI job builds and loads the plugin.

## `eicrecon-unit-consistency`

Enforces the unit system policy in `AGENTS.md`. Every value gets a tag: for each unit system
(EDM4hep/EDM4eic, DD4hep, Acts) the exponents of length, time, energy and magnetic field.

| Source | Tag |
|---|---|
| `edm4eic::unit::mm`, `dd4hep::ns`, `Acts::UnitConstants::GeV`, `1_mm` (Acts) | that system, that dimension |
| `dd4hep::c_light` | DD4hep length/time |
| angles (`rad`, `mrad`, `deg`), elementary charge | dimensionless (1 in all systems) |
| EDM accessors and members with a conventional unit (`getPosition()`, `getEnergy()`, `getTime()`, ...) | EDM, by name |
| numeric literal | compatible with anything |
| call of a function whose body is visible (inline, `constexpr`, template, same file) | tag of the returned expression, evaluated with the tags of the arguments |
| call of a free function without visible body, with arguments of one unit system | that system, dimension unknown |
| anything else (function parameters, other calls, geometry values) | unknown: never reported |

A value with a known system and unknown dimension is only compared by system: it is reported when
it meets a value of another system in a sum, comparison, assignment, EDM setter or DD4hep call.
In a product with a unit of another system it becomes unknown, since that may be a conversion.

Tags follow `*`, `/`, `sqrt`, `square`, `pow`, `abs`, `hypot`, `min`, `max`, and are propagated within a
function through initialisations, assignments, array elements and vector components. Members of
configuration structs get the tag of their default member initialiser.

Diagnostics:

- **product mixes unit systems**: e.g. `hit.getPosition().x * dd4hep::mm`. Use the conversion
  idiom `value / edm4eic::unit::mm * dd4hep::mm`. Pure conversion factors such as
  `Acts::UnitConstants::mm / edm4eic::unit::mm` are accepted, also when stored in a variable or
  scaled by a dimensionless value (`toActs * m_cfg.hitErrorScale`).
- **sum, comparison or assignment of values with different units**: different systems
  (`pmag < m_cfg.minMomentum` with a default in `dd4hep::GeV`) or different dimensions
  (`hit.getTime() > 5 * edm4eic::unit::mm`).
- **value passed to an EDM setter or to DD4hep** with the wrong system or dimension.

Option `eicrecon-unit-consistency.StrictDimensionless` (default `false`) also reports a
dimensionless value where a dimensioned one is expected, e.g. `setTime(t / dd4hep::ns)` without
`* edm4eic::unit::ns`.

Suggested fixes (shown as suggestions on pull requests, applied by `clang-tidy --fix`):

| Diagnosed code | Fix | Numerical value |
|---|---|---|
| `pos.x * dd4hep::mm` (EDM value converted to another system) | `pos.x / edm4eic::unit::mm * dd4hep::mm` | unchanged |
| `e / dd4hep::GeV` (EDM value as a number in a unit) | `e / edm4eic::unit::GeV` | unchanged for energies, changed for lengths and times |
| `dd4hep::Position(pos.x, ...)` (EDM value passed to DD4hep) | `pos.x / edm4eic::unit::mm * dd4hep::mm` | changed for lengths and times |
| `setTime(t / dd4hep::ns)` (with `StrictDimensionless`) | `t / dd4hep::ns * edm4eic::unit::ns` | unchanged |

`#include <edm4eic/unit_system.h>` is added where needed. There is no fix for comparisons with
configuration parameters in another system, for dimension mismatches, and where more than one
unit constant is involved.

Option `eicrecon-unit-consistency.FixValueChanging` (default `false`; `true` in the top-level
`.clang-tidy`): fixes that change the numerical value are bug fixes that need review. With
`false` they are attached to a note and only applied by `--fix-notes`; with `true` they are
attached to the warning, whose message then says that the value changes.

Limits: the analysis is per function and flow-insensitive. A variable that is reused with another
unit (e.g. a sum of squares that is replaced by its square root) is reported; use a second
variable, or `// NOLINT(eicrecon-unit-consistency)`.
