# EICrecon Development Instructions

EICrecon is a JANA2-based reconstruction software for the ePIC detector.

**ALWAYS follow these instructions first and fallback to additional search and context gathering only if the information in these instructions is incomplete or found to be in error.**

## Design Philosophy

**Reproducibility in Multi-threaded Execution:** EICrecon is designed to produce identical physics results regardless of the number of threads used. This is critical for physics validation and debugging.

## Working Effectively with EICrecon

### PR Branch Hosting Policy

If pull requests need to be opened, prefer pushing feature branches to the upstream `eic/EICrecon` remote and opening PRs from those upstream-hosted branches. Avoid fork-based PR branches by default, because CI execution reliability depends on upstream-hosted branches.

### Essential Setup: Use eic-shell Environment

**Bootstrap the eic-shell environment:**
```bash
curl --location https://get.epic-eic.org | bash
./eic-shell
```

**Alternative if /cvmfs is available:**
```bash
singularity exec /cvmfs/singularity.opensciencegrid.org/eicweb/eic_xl:nightly eic-shell
```

**Setup geometry and clone EICrecon:**
```bash
source /opt/detector/epic-main/bin/thisepic.sh
git clone https://github.com/eic/EICrecon
cd EICrecon
```

### Build Process

**Configure and build (NEVER CANCEL - Build takes 30-60 minutes):**
```bash
cmake -B build -S . -DCMAKE_INSTALL_PREFIX=install
cmake --build build --target install -- -j8
```

**CRITICAL TIMING WARNING: Set timeout to 90+ minutes. Build can take 30-60 minutes even with ccache. NEVER CANCEL long-running builds.**

**Alternative debug build:**
```bash
cmake -B build -S . -DCMAKE_INSTALL_PREFIX=install -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target install -- -j8
```

**Setup environment to use the build:**
```bash
source install/bin/eicrecon-this.sh
```

### Testing

**Run unit tests (NEVER CANCEL - Tests take 15-30 minutes):**
```bash
export LD_LIBRARY_PATH=$PWD/install/lib:$LD_LIBRARY_PATH
export JANA_PLUGIN_PATH=$PWD/install/lib/EICrecon/plugins${JANA_PLUGIN_PATH:+:${JANA_PLUGIN_PATH}}
ctest --test-dir build -V
```

### Manual Validation Scenarios

**ALWAYS perform these validation steps after making changes:**

1. **Basic executable test:**
   ```bash
   eicrecon --version
   eicrecon --configs
   ```

2. **Plugin validation:**
   ```bash
   eicrecon -L  # List factories
   ```

3. **Environment validation:**
   ```bash
   echo $JANA_PLUGIN_PATH
   echo $LD_LIBRARY_PATH
   ldd install/lib/EICrecon/plugins/*.so | grep -v "not found" || echo "Missing dependencies detected"
   ```

### Build Configurations and Sanitizers

**Available build options (use in cmake configure step):**
- `-DCMAKE_BUILD_TYPE=Release` (default, fastest)
- `-DCMAKE_BUILD_TYPE=Debug` (for debugging)
- `-DUSE_ASAN=ON` (Address Sanitizer)
- `-DUSE_TSAN=ON` (Thread Sanitizer - cannot combine with ASAN)
- `-DUSE_UBSAN=ON` (Undefined Behavior Sanitizer)

**Example with sanitizers:**
```bash
cmake -B build -S . -DCMAKE_INSTALL_PREFIX=install -DCMAKE_BUILD_TYPE=Debug -DUSE_ASAN=ON -DUSE_UBSAN=ON
```

### Development Workflow

**After making code changes:**
```bash
# Rebuild (incremental build is faster)
cmake --build build --target install -- -j8

# Run relevant tests
ctest --test-dir build -V -R "specific_test_name"

# Test functionality
source install/bin/eicrecon-this.sh
eicrecon --help
```

**Before committing changes - ALWAYS run:**
```bash
# These must pass or CI will fail
cmake --build build --target install -- -j8
ctest --test-dir build -V
```

## Repository Structure and Navigation

### Key Directories
- `src/algorithms/` - Core physics algorithms
- `src/factories/` - JANA factory implementations
- `src/services/` - Service components
- `src/tests/` - Unit and integration tests
- `docs/` - Documentation and tutorials
- `cmake/` - CMake configuration files

### Important Test Suites
- `src/tests/algorithms_test/` - Algorithm unit tests (uses Catch2)
- `src/tests/omnifactory_test/` - Factory framework tests

### Commonly Modified Files
When making physics algorithm changes:
1. Check `src/algorithms/` for the relevant algorithm
2. Look for corresponding factory in `src/factories/`
3. Check for tests in `src/tests/algorithms_test/`
4. Update documentation in `docs/` if needed

## Code Review Guidelines for Reproducibility

**When reviewing or writing code, pay special attention to:**

1. **Map iteration ordering:** Maps with pointer keys (e.g., `std::map<T*, V>`) produce iteration order that depends on memory allocation and can vary across runs with different thread counts. For maps that are iterated and whose iteration affects output, avoid pointer keys and instead use stable, non-pointer keys or an ordered container with an explicit comparator that does not depend on memory addresses. `std::unordered_map` is only appropriate when the map is not iterated in a way that affects output, and this should be verified.

2. **PODIO object keys:** Maps with PODIO objects (edm4hep, edm4eic) as keys use pointer-based default ordering. When iterating such maps, provide explicit ordering (e.g., by object ID or physics properties) to ensure reproducible results.

3. **Dangling pointers to PODIO proxy objects:** PODIO collection objects (e.g. `edm4eic::Cluster`, `edm4hep::MCParticle`) are lightweight value-type proxies returned by collection iterators and `operator[]`. Their lifetime is scoped to the loop body or the expression that produced them — **they must not be stored as raw pointers** (`&cl`, `push_back(&cl)`) for use after the enclosing scope ends.

   The canonical failure pattern is:
   ```cpp
   std::vector<const edm4eic::Cluster*> used;
   for (const auto& cl : *clusters) {   // cl is a temporary proxy
       used.push_back(&cl);             // ← stores dangling address after loop body
   }
   // used[i] is now a dangling pointer — UB, non-deterministic in MT
   if (used[i] == &other_cl) { ... }   // ← pointer identity on dangling ptr
   ```

   **Fix:** use `podio::ObjectID` for stable identity:
   ```cpp
   #include <podio/ObjectID.h>
   std::vector<podio::ObjectID> used;
   for (const auto& cl : *clusters) {
       used.push_back(cl.getObjectID());   // value-stable across loop iterations
   }
   // compare with cl.getObjectID() == id
   ```

   Alternatively, store collection **indices** (`size_t`) and access via `(*collection)[idx]` at the point of use.

## Avoiding Dangling PODIO References in Output

PODIO relations are stored as `(collectionID, index)`. If an output collection references another collection that is not written to the file, the reference becomes dangling. When adding output collections or trimming `podio:output_collections`, make sure every collection reached via relations is also included.

CI runs `src/scripts/verify_for_dangling_references.py` on `eicrecon-gun` and `eicrecon-dis` outputs. Currently-known offenders are listed in its `KNOWN_ISSUES` set; remove entries as they are fixed.

## Avoiding NaN in Output

CI runs `src/scripts/verify_for_nan.py` on `eicrecon-gun`, `eicrecon-dis` and `eicrecon-timeframe` outputs, and fails if any floating-point field contains NaN. Guard calculations that can be undefined (e.g. `sqrt` of a negative value, division by zero, `acos` outside [-1, 1]). Currently-known offenders are listed in its `KNOWN_ISSUES` set; remove entries as they are fixed.

## Association and Link Weights

CI runs `src/scripts/verify_association_weights.py` on `eicrecon-gun`, `eicrecon-dis` and `eicrecon-timeframe` outputs, and fails if either of these conventions is broken:

- **Normalization:** the weights of all relations of a reconstructed object to simulated objects are non-negative and sum to 1. Objects without any relation (e.g. noise hits) are allowed.
- **Identity:** `<X>Links` contains the same (from, to, weight) entries as `<X>Associations` (or `<X>Matches`), in any order.

Currently-known unnormalized collections are listed in its `KNOWN_NORMALIZATION_ISSUES` set; remove entries as they are fixed.

## Unit System Policy

EICrecon mixes three unit systems. They are **not interchangeable**:
- `edm4eic::unit` and `Acts::UnitConstants` are millimeter/GeV-based (mm = GeV = 1, matching EDM4hep's native convention), but Acts uses a speed of light of 1 so time is expressed as a length scale, e.g. `Acts::UnitConstants::ns = 299.792458 * Acts::UnitConstants::mm`, while EDM4hep and EDM4eic generally store times with ns = 1, i.e. `edm4eic::unit::ns` = 1.
- `dd4hep` is centimeter/GeV/second-based (`dd4hep::mm` = 0.1, `dd4hep::GeV` = 1, `dd4hep::s` = 1).

Using the wrong system often still gives numerically correct results by accident, so intent must be made explicit.

**Rules:**

1. **EDM4hep/EDM4eic object fields → `edm4eic::unit`.** Any literal, cut, or comparison involving a field read from (or written to) an `edm4hep`/`edm4eic` object (positions, momenta, energies, times, shape parameters, vertices, config parameters compared against them) MUST use `edm4eic::unit::{mm,cm,um,ns,GeV,MeV,keV,eV,...}` — unless that specific field is documented to carry exceptional units, in which case add a comment.

2. **Geometry values → `dd4hep`.** Values obtained from the detector geometry (`dd4hep::Position`, `detector()->constant<double>(...)`, cell dimensions, surface bounds) are in dd4hep native units. Use `dd4hep::` to interpret them, and convert to EDM units with the canonical idiom `value * edm4eic::unit::mm / dd4hep::mm` (or the inverse `field / edm4eic::unit::mm * dd4hep::mm`).

3. **Acts EDM / configuration → `Acts::UnitConstants`.** Values passed to or read from Acts (bound track parameters, seeding config, covariances, surface tolerances) MUST use `Acts::UnitConstants::`. Convert EDM fields at the boundary, e.g. `getQOverP() / Acts::UnitConstants::GeV`, and geometry→Acts as `x / dd4hep::mm * Acts::UnitConstants::mm`.

**Anti-patterns to flag in review** — applying `dd4hep::` units to an EDM object field, e.g.:

```cpp
if (std::abs(v.x) * dd4hep::mm > m_cfg.maxVertexX) ...   // v = MCParticle::getVertex() (EDM, mm)
if (pmag * dd4hep::GeV < m_cfg.minMomentum) ...          // pmag from getMomentum() (EDM, GeV)
xn.SetXYZ(rn.x * dd4hep::mm, ...);                       // rn = Cluster::getPosition() (EDM, mm)
if (P < 1 * dd4hep::MeV) ...                             // P from EDM momentum
```

These should use `edm4eic::unit::mm` / `edm4eic::unit::GeV` / `edm4eic::unit::MeV` instead. Correct reference: `PrimaryVertices.cc` (`v.x / edm4eic::unit::mm`) and `SimCalorimeterHitProcessor.cc` (`constant<double>(...) * edm4eic::unit::mm / dd4hep::mm`).

## Timing Expectations and Critical Warnings

**NEVER CANCEL these operations - they are expected to take significant time:**

| Operation | Expected Time | Minimum Timeout |
|-----------|---------------|-----------------|
| Initial build | 30-60 minutes | 90 minutes |
| Incremental build | 5-15 minutes | 30 minutes |
| Full test suite | 15-30 minutes | 45 minutes |
| Individual test | 1-5 minutes | 10 minutes |
| Manual dependency build | 4-8 hours | Not recommended |

**Use appropriate timeouts for all long-running commands. The CI system uses ccache and parallel builds which can still take significant time.**

## Common Issues and Solutions

**Build fails with missing dependencies:**
- Ensure you're in eic-shell environment
- Run `source /opt/detector/epic-main/bin/thisepic.sh`
- Check CMake configuration output for specific missing packages

**Tests fail:**
- Verify environment setup: `source install/bin/eicrecon-this.sh`
- Check library paths are correct
- Run individual failing tests for detailed output

## Data Files and Physics Validation

**Physics reconstruction requires specific input data formats:**
- Input: `.edm4hep.root` files (simulated physics events)
- Output: `.edm4eic.root` files (reconstructed physics data)

**Sample reconstruction command:**
```bash
export DETECTOR_CONFIG=${DETECTOR}_craterlake
eicrecon -Ppodio:output_file=output.edm4eic.root input_simulation.edm4hep.root
```

For physics validation, you need appropriate simulation files. Generate one for single particles using:

    ddsim --compactFile $DETECTOR_PATH/$DETECTOR_CONFIG.xml --numberOfEvents 10 --enableGun --gun.thetaMin 'pi/2' --gun.thetaMax 'pi/2' --gun.distribution uniform --gun.phiMin '0*deg' --gun.phiMax '0*deg' --gun.energy '1*GeV' --gun.particle 'e-' --outputFile sim.edm4hep.root

or using full physics events with multiple particles:

    ddsim --compactFile $DETECTOR_PATH/$DETECTOR_CONFIG.xml --numberOfEvents 10 --inputFiles root://dtn2304.jlab.org:8443//jlab-osdf-ro/eic/EPIC/volatile/EVGEN/DIS/NC/10x100/minQ2=10/pythia8NCDIS_10x100_minQ2=10_beamEffects_xAngle=-0.025_hiDiv_1.hepmc3.tree.root --outputFile sim.edm4hep.root


## Conventional Commits and Breaking Changes

### Commit Message Format

It is acceptable to use [Conventional Commits specification](https://www.conventionalcommits.org/en/v1.0.0/)

**Standard commit message format:**
```
<type>[optional scope]: <description>

[optional body]

[optional footer(s)]
```

**Common commit types:**
- `feat:` - New features
- `fix:` - Bug fixes
- `docs:` - Documentation changes
- `style:` - Code style changes (formatting, etc.)
- `refactor:` - Code refactoring without functional changes
- `test:` - Adding or modifying tests
- `chore:` - Maintenance tasks, build changes
- `perf:` - Performance improvements

### Breaking Changes in EICrecon Context

**CRITICAL: Use `BREAKING CHANGE:` footer or `!` suffix for any changes that affect user workflows.**

**Consider as breaking changes:**

1. **Command-line interface changes:**
   - Changes to argument parsing that affect existing scripts
   - Modifications to configuration parameter names or behavior
   - Changes to plugin loading syntax or requirements

2. **Output collection changes:**
   - Renaming of output collection names (e.g., `EcalBarrelClusters` → `ECALClusters`)
   - Removal of existing output collections that users depend on
   - Significant changes to collection content structure or data members
   - Changes to default output file naming conventions

**Non-breaking changes (safe to implement without `BREAKING CHANGE`):**
- Algorithm improvements that produce better but compatible results
- Addition of new optional command-line arguments
- Addition of new output collections alongside existing ones
- Performance optimizations that don't change interfaces
- Internal refactoring that doesn't affect user-facing APIs
