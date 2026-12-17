// Fixture for the fixes of eicrecon-unit-consistency: after applying all fixes (including the
// value-changing ones) this file must be identical to unit_fixes.expected.cc.
#include <DD4hep/DD4hepUnits.h>
#include <DD4hep/Objects.h>
#include <cmath>
#include <edm4eic/MutableCluster.h>
#include <edm4hep/MCParticle.h>

double g(const edm4hep::MCParticle& p, const edm4eic::MutableCluster& cl) {
  auto v   = p.getVertex();
  double a = v.x * dd4hep::mm;             // conversion: insert the EDM unit
  double b = dd4hep::mm * v.y;             // conversion, unit first: append the EDM unit
  double c = cl.getEnergy() / dd4hep::GeV; // number: use the EDM unit (same value)
  double d = v.z / dd4hep::mm;             // number: use the EDM unit (value changes)
  double e = 2 * (v.x * dd4hep::cm);       // conversion inside parentheses
  double f = 1 / (v.x * dd4hep::mm);       // inside a divisor: no fix
  dd4hep::Position pos(v.x, v.y + 1, v.z); // EDM values into DD4hep: convert
  return a + b + c + d + e + f + pos.x();
}
