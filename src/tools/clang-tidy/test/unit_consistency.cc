// Fixture for eicrecon-unit-consistency: exactly the lines with a trailing warn marker must be diagnosed.
#include <DD4hep/DD4hepUnits.h>
#include <DD4hep/Objects.h>
#include <edm4eic/Cluster.h>
#include <edm4eic/MutableCluster.h>
#include <edm4eic/unit_system.h>
#include <edm4hep/MCParticle.h>
#include <edm4hep/SimTrackerHit.h>
#include <algorithm>
#include <cmath>

template <typename T> constexpr T square(T x) { return x * x; }

double opaque(double x);
inline double twice(double x) { return 2 * x; }
inline double toDD4hep(double x) {
  const double scaled = x / edm4eic::unit::mm;
  return scaled * dd4hep::mm;
}

struct Config {
  double maxVertexX  = 80 * dd4hep::mm;
  double minMomentum = 100 * edm4eic::unit::MeV;
  double timeWindow  = 10 * edm4eic::unit::ns;
  double badMixed    = 5 * dd4hep::mm / edm4eic::unit::ns; // warn
  float errorScale   = 3.;
};

double f(const edm4hep::MCParticle& p, const edm4eic::Cluster& cl,
         const edm4hep::SimTrackerHit& hit, const Config& cfg, double geom) {
  // --- unit system ---
  auto v          = p.getVertex();
  double bad1     = std::abs(v.x) * dd4hep::mm; // warn
  const auto& mom = p.getMomentum();
  const auto pmag = std::hypot(mom.x, mom.y, mom.z);
  bool bad2       = pmag * dd4hep::GeV < cfg.minMomentum; // warn
  bool bad3       = pmag < 1 * dd4hep::MeV;               // warn
  bool bad4       = std::abs(v.x) > cfg.maxVertexX;       // warn
  double ok1      = cl.getPosition().x / edm4eic::unit::mm * dd4hep::mm;
  double ok2      = geom * edm4eic::unit::mm / dd4hep::mm;
  double ok3      = geom / dd4hep::cm;
  bool ok4        = pmag > cfg.minMomentum;
  bool ok5        = cl.getEnergy() > 5 * edm4eic::unit::GeV;
  bool ok6        = cl.getEnergy() > 0;

  // --- assignment chains ---
  double lmom[3];
  lmom[0]  = mom.x;
  lmom[1]  = mom.y;
  lmom[2]  = mom.z;
  double P = std::sqrt(lmom[0] * lmom[0] + lmom[1] * lmom[1] + lmom[2] * lmom[2]);
  double Q = P;
  Q += pmag;
  bool bad5 = Q < 10 * dd4hep::MeV; // warn
  double x  = v.x / edm4eic::unit::mm * dd4hep::mm;
  double y  = x;
  bool ok7  = y < cfg.maxVertexX;
  y         = v.y; // warn

  // --- dimension within one system ---
  bool bad6    = hit.getTime() > 5 * edm4eic::unit::mm; // warn
  bool bad7    = cl.getEnergy() < cl.getPosition().z;   // warn
  double bad8  = hit.getPathLength() + hit.getTime();   // warn
  double gap   = 2 * dd4hep::mm;
  bool bad9    = gap > 3 * dd4hep::ns; // warn
  double speed = hit.getPathLength() / hit.getTime();
  bool ok8     = speed * cfg.timeWindow < hit.getPathLength();
  double r2    = v.x * v.x + v.y * v.y;
  bool ok9     = std::sqrt(r2) < 5 * edm4eic::unit::cm;
  bool bad10   = r2 < 5 * edm4eic::unit::cm; // warn
  double tof   = hit.getPathLength() / edm4eic::unit::mm * dd4hep::mm / dd4hep::c_light;
  bool ok10    = tof < 3 * dd4hep::ns;
  bool bad11   = tof < cfg.timeWindow; // warn

  // --- conversion factors ---
  constexpr double toDD = dd4hep::mm / edm4eic::unit::mm;
  double ok12           = v.x * toDD;
  bool ok13             = ok12 < cfg.maxVertexX;
  bool bad13            = ok12 < 5 * edm4eic::unit::mm; // warn
  double ok14           = square(toDD * cfg.errorScale) * square(v.x);
  bool ok15             = ok14 < square(cfg.maxVertexX);
  bool bad14            = ok14 < cfg.maxVertexX;                   // warn
  bool bad15            = square(v.x) < 5 * edm4eic::unit::mm;     // warn
  double bad16          = toDD * cfg.errorScale * cfg.minMomentum; // warn

  // --- function calls: visible bodies are evaluated ---
  bool ok16  = twice(v.x) < 5 * edm4eic::unit::mm;
  bool bad17 = twice(v.x) < cfg.maxVertexX; // warn
  bool bad18 = twice(v.x) < cfg.timeWindow; // warn
  bool ok17  = toDD4hep(v.x) < cfg.maxVertexX;
  bool bad19 = toDD4hep(v.x) < 5 * edm4eic::unit::mm; // warn
  // --- function calls: without a body the result stays in the system of the arguments ---
  bool ok18   = opaque(v.x) < cfg.minMomentum;
  bool bad20  = opaque(v.x) < cfg.maxVertexX; // warn
  bool ok19   = opaque(geom) < cfg.maxVertexX;
  double ok20 = opaque(v.x) / edm4eic::unit::mm * dd4hep::mm;
  double ok21 = opaque(v.x);
  ok21        = opaque(v.y) + v.z;
  bool ok22   = ok21 < 5 * edm4eic::unit::mm;
  bool bad21  = ok21 < cfg.maxVertexX;               // warn
  dd4hep::Position bad22(opaque(v.x), 0, 0);         // warn
  bool bad23 = opaque(v.x * mom.x) < cfg.maxVertexX; // warn

  // --- covariances ---
  const auto cov = cl.getPositionError();
  double ok24    = square(toDD * cfg.errorScale) * std::max(cov.xx, cov.yy);
  bool ok25      = ok24 < square(cfg.maxVertexX);
  bool bad24     = cov.xx < 5 * edm4eic::unit::mm; // warn
  bool bad25     = ok24 < cfg.maxVertexX;          // warn

  // --- sinks ---
  dd4hep::Position bad12(v.x, v.y, v.z); // warn
  dd4hep::Position ok11(v.x / edm4eic::unit::mm * dd4hep::mm, v.y / edm4eic::unit::mm * dd4hep::mm,
                        v.z / edm4eic::unit::mm * dd4hep::mm);
  edm4eic::MutableCluster out;
  out.setEnergy(ok11.x() * edm4eic::unit::mm / dd4hep::mm); // warn
  out.setTime(hit.getPathLength());                         // warn
  out.setEnergy(pmag);
  out.setTime(hit.getTime() + 1 * edm4eic::unit::ns);

  return bad1 + bad8 + bad16 + ok20 + bad22.x() + ok1 + ok2 + ok3 + x + tof + speed +
         (bad2 || bad3 || bad4 || bad5 || bad6 || bad7 || bad9 || bad10 || bad11 || bad13 ||
          bad14 || bad15 || bad17 || bad18 || bad19 || bad20 || bad21 || bad23 || bad24 || bad25 ||
          ok16 || ok17 || ok18 || ok19 || ok22 || ok25 || ok13 || ok15 || ok4 || ok5 || ok6 ||
          ok7 || ok8 || ok9 || ok10);
}
