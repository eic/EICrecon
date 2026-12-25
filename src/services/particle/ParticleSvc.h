// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024 - 2026 Wouter Deconinck

#pragma once

#include <algorithms/service.h>
#include <iosfwd>
#include <map>
#include <memory>
#include <string>

namespace algorithms {

/// Particle properties by PDG code.
///
/// The default table is not maintained here: it is the particle table of the
/// Scikit-HEP `particle` package (itself derived from the PDG `mass_width`
/// file), embedded into the library at build time. A different table in the
/// same CSV format can be read at run time through the `table` property.
/// Entries without a PDG listing (light nuclei, the "unknown" particle) come
/// from a short supplementary table.
class ParticleSvc : public Service<ParticleSvc> {
public:
  struct ParticleData {
    int pdgCode;
    int charge;  ///< in units of the elementary charge
    double mass; ///< in GeV
    std::string name;
  };
  using Particle    = ParticleData;
  using ParticleMap = std::map<int, Particle>;

public:
  virtual void init(std::shared_ptr<ParticleMap> map = nullptr);

  virtual std::shared_ptr<ParticleMap> particleMap() const { return m_particleMap; };

  /// Properties of the particle with this PDG code, or of the "unknown"
  /// particle (code 0, zero mass and charge) when it is not in the table.
  virtual Particle& particle(int pdg) const;

  /// Where the particle table was read from: the header line of the table.
  const std::string& source() const { return m_source; }

  /// Read a table in the CSV format of the Scikit-HEP `particle` package
  /// (`particleYYYY.csv`). Rows with a fractional or unknown charge (quarks,
  /// diquarks) are skipped. If @p source is given, it receives the header
  /// comment line of the table.
  static ParticleMap readTable(std::istream& in, std::string* source = nullptr);

protected:
  std::shared_ptr<ParticleMap> m_particleMap{nullptr};
  std::string m_source;

  ALGORITHMS_DEFINE_SERVICE(ParticleSvc)

private:
  Property<std::string> m_table{this, "table", "",
                                "Particle table file in Scikit-HEP particle CSV format (empty: "
                                "table embedded at build time)"};

  /// Particles that are not in the PDG-derived table
  static const ParticleMap& getSupplementaryParticleMap();
};

} // namespace algorithms
