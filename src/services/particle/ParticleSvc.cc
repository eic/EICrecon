// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024 - 2026 Wouter Deconinck

#include "ParticleSvc.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <ranges>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "ParticleTable.h"

namespace algorithms {

namespace {

  // The table stores masses in MeV; ParticleData::mass is in GeV (as edm4eic::unit::GeV = 1)
  constexpr double kMeV = 1e-3;
  // The table stores the charge in units of e/3, with 50 for "unknown"
  constexpr int kChargeUnitsPerE = 3;
  // Antiparticle is distinguished by a bar (rather than by its charge alone, or not at all)
  constexpr int kAntiBarred = 1;

  std::vector<std::string> split(const std::string& line) {
    std::vector<std::string> fields;
    std::string field;
    std::istringstream stream(line);
    while (std::getline(stream, field, ',')) {
      fields.push_back(field);
    }
    return fields;
  }

  // The whole field has to be a number: no prefix match as with std::stoi and std::stod
  template <typename T> T parseNumber(const std::string& field) {
    T value{};
    const auto* first    = std::to_address(field.cbegin());
    const auto* last     = std::to_address(field.cend());
    const auto [end, ec] = std::from_chars(first, last, value);
    if (ec != std::errc{} || end != last) {
      throw std::invalid_argument("not a number: " + field);
    }
    return value;
  }

  std::string chargeSuffix(int charge) {
    // not a braced initializer list, which would select the std::initializer_list<char> constructor
    std::string suffix(static_cast<std::size_t>(std::abs(charge)), charge > 0 ? '+' : '-');
    return suffix;
  }

} // namespace

ParticleSvc::ParticleMap ParticleSvc::readTable(std::istream& in, std::string* source) {
  struct Row {
    int pdg;
    int charge;
    double mass;
    std::string name;
    bool barred;
  };
  std::vector<Row> rows;
  std::set<std::string> charged_names;

  std::size_t col_id     = 0;
  std::size_t col_mass   = 0;
  std::size_t col_anti   = 0;
  std::size_t col_charge = 0;
  std::size_t col_name   = 0;
  std::size_t n_cols     = 0;
  std::string line;
  std::size_t line_number = 0;
  while (std::getline(in, line)) {
    ++line_number;
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.empty()) {
      continue;
    }
    if (line.front() == '#') {
      const auto text = line.find_first_not_of("# ");
      if (source != nullptr && source->empty() && text != std::string::npos) {
        *source = line.substr(text);
      }
      continue;
    }
    const auto fields = split(line);
    if (n_cols == 0) {
      // column header
      auto column = [&fields](std::string_view name) {
        auto it = std::ranges::find(fields, name);
        if (it == fields.end()) {
          throw std::runtime_error("ParticleSvc: particle table has no column " +
                                   std::string(name));
        }
        return static_cast<std::size_t>(std::distance(fields.begin(), it));
      };
      col_id     = column("ID");
      col_mass   = column("Mass");
      col_anti   = column("Anti");
      col_charge = column("Charge");
      col_name   = column("Name");
      n_cols     = std::max({col_id, col_mass, col_anti, col_charge, col_name}) + 1;
      continue;
    }
    if (fields.size() < n_cols) {
      throw std::runtime_error("ParticleSvc: too few fields on line " +
                               std::to_string(line_number) + " of particle table");
    }
    try {
      const int pdg      = parseNumber<int>(fields[col_id]);
      const int charge_3 = parseNumber<int>(fields[col_charge]);
      if (charge_3 % kChargeUnitsPerE != 0 || std::abs(charge_3) > 4 * kChargeUnitsPerE) {
        continue; // quarks and diquarks, or unknown charge
      }
      const int charge = charge_3 / kChargeUnitsPerE;
      // a negative mass means that it is not known (neutrinos)
      const auto mass_MeV = parseNumber<double>(fields[col_mass]);
      if (!std::isfinite(mass_MeV)) {
        throw std::invalid_argument("mass is not finite");
      }
      const double mass = std::max(0.0, mass_MeV) * kMeV;
      const bool barred = pdg < 0 && parseNumber<int>(fields[col_anti]) == kAntiBarred;
      if (charge != 0) {
        charged_names.insert(fields[col_name]);
      }
      rows.push_back({pdg, charge, mass, fields[col_name], barred});
    } catch (const std::logic_error&) {
      throw std::runtime_error("ParticleSvc: cannot parse line " + std::to_string(line_number) +
                               " of particle table");
    }
  }
  if (n_cols == 0) {
    throw std::runtime_error("ParticleSvc: particle table has no column header");
  }

  ParticleMap map;
  for (const auto& row : rows) {
    // The table has one name per multiplet: tell its members apart by charge,
    // marking a neutral member only when the name is shared with charged ones.
    std::string name = row.name + (row.barred ? "~" : "");
    if (row.charge != 0) {
      name += chargeSuffix(row.charge);
    } else if (charged_names.contains(row.name)) {
      name += "0";
    }
    map.insert_or_assign(row.pdg, Particle{.pdgCode = row.pdg,
                                           .charge  = row.charge,
                                           .mass    = row.mass,
                                           .name    = std::move(name)});
  }
  return map;
}

void ParticleSvc::init(std::shared_ptr<ParticleMap> map) {
  if (map != nullptr) {
    m_particleMap = map;
    m_source      = "user-provided map";
    return;
  }

  m_source.clear();
  ParticleMap table;
  if (m_table.value().empty()) {
    std::istringstream in{std::string(detail::kParticleTable)};
    table = readTable(in, &m_source);
  } else {
    std::ifstream in(m_table.value());
    if (!in) {
      throw std::runtime_error("ParticleSvc: cannot open particle table " + m_table.value());
    }
    table = readTable(in, &m_source);
    if (m_source.empty()) {
      m_source = m_table.value();
    }
  }
  // entries of the table take precedence over the supplementary ones
  table.insert(getSupplementaryParticleMap().begin(), getSupplementaryParticleMap().end());
  m_particleMap = std::make_shared<ParticleMap>(std::move(table));
}

ParticleSvc::Particle& ParticleSvc::particle(int pdg) const {
  auto it = m_particleMap->find(pdg);
  if (it == m_particleMap->end()) {
    return m_particleMap->at(0);
  }
  return it->second;
}

const ParticleSvc::ParticleMap& ParticleSvc::getSupplementaryParticleMap() {
  // Nuclear (not atomic) masses of the light nuclei, from CODATA 2018
  // NOLINTBEGIN(modernize-use-designated-initializers)
  static const ParticleMap kParticleMap{
      // clang-format off
    {           0, {           0,   0,   0.0           , "unknown" }},
    {  1000010020, {  1000010020,   1,   1.87561294257 , "Deuterium" }},
    {  1000010030, {  1000010030,   1,   2.80892113298 , "Tritium" }},
    {  1000020030, {  1000020030,   2,   2.80839160743 , "He-3" }},
    {  1000020040, {  1000020040,   2,   3.7273794066  , "Alpha" }},
      // clang-format on
  };
  // NOLINTEND(modernize-use-designated-initializers)
  return kParticleMap;
}

} // namespace algorithms
