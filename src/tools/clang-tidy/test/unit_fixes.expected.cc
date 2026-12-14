// Expected result of applying all fixes of eicrecon-unit-consistency to unit_fixes.cc
// (compared ignoring whitespace).
#include <DD4hep/DD4hepUnits.h>
#include <DD4hep/Objects.h>
#include <cmath>
#include <edm4eic/MutableCluster.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/MCParticle.h>

double g(const edm4hep::MCParticle& p, const edm4eic::MutableCluster& cl) {
  auto v   = p.getVertex();
  double a = v.x / edm4eic::unit::mm * dd4hep::mm; // conversion: insert the EDM unit
  double b = dd4hep::mm * v.y / edm4eic::unit::mm; // conversion, unit first: append the EDM unit
  double c = cl.getEnergy() / edm4eic::unit::GeV;  // number: use the EDM unit (same value)
  double d = v.z / edm4eic::unit::mm;              // number: use the EDM unit (value changes)
  double e = 2 * (v.x / edm4eic::unit::mm * dd4hep::cm); // conversion inside parentheses
  double f = 1 / (v.x * dd4hep::mm);                     // inside a divisor: no fix
  dd4hep::Position pos(v.x / edm4eic::unit::mm * dd4hep::mm,
                       (v.y + 1) / edm4eic::unit::mm * dd4hep::mm,
                       v.z / edm4eic::unit::mm * dd4hep::mm); // EDM values into DD4hep: convert
  return a + b + c + d + e + f + pos.x();
}
