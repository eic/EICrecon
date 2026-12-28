// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 Wouter Deconinck

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <services/particle/ParticleSvc.h>
#include <initializer_list>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

using algorithms::ParticleSvc;
using Catch::Matchers::WithinRel;

TEST_CASE("the default particle table is populated", "[ParticleSvc]") {
  const auto& svc = ParticleSvc::instance();

  CHECK(svc.particleMap()->size() > 400);
  CHECK(svc.source().find("particle") != std::string::npos);

  SECTION("masses in GeV and charges in units of e") {
    CHECK_THAT(svc.particle(11).mass, WithinRel(0.00051099895, 1e-6));
    CHECK_THAT(svc.particle(211).mass, WithinRel(0.13957039, 1e-6));
    CHECK_THAT(svc.particle(321).mass, WithinRel(0.493677, 1e-4));
    CHECK_THAT(svc.particle(2212).mass, WithinRel(0.93827208816, 1e-8));
    CHECK_THAT(svc.particle(3122).mass, WithinRel(1.115683, 1e-5));
    CHECK(svc.particle(22).mass == 0.0);
    CHECK(svc.particle(11).charge == -1);
    CHECK(svc.particle(-11).charge == 1);
    CHECK(svc.particle(2212).charge == 1);
    CHECK(svc.particle(2112).charge == 0);
    CHECK(svc.particle(2224).charge == 2);
  }

  SECTION("every entry is stored under its own PDG code") {
    for (const auto& [pdg, particle] : *svc.particleMap()) {
      CHECK(particle.pdgCode == pdg);
    }
  }

  SECTION("antiparticles have the same mass and the opposite charge") {
    for (int pdg : {11, 13, 211, 321, 2212, 2112, 3122, 3112}) {
      CHECK(svc.particle(-pdg).pdgCode == -pdg);
      CHECK(svc.particle(-pdg).mass == svc.particle(pdg).mass);
      CHECK(svc.particle(-pdg).charge == -svc.particle(pdg).charge);
    }
  }

  SECTION("names tell the members of a multiplet apart") {
    CHECK(svc.particle(211).name == "pi+");
    CHECK(svc.particle(-211).name == "pi-");
    CHECK(svc.particle(111).name == "pi0");
    CHECK(svc.particle(2112).name == "n");
    CHECK(svc.particle(-2112).name == "n~");
  }

  SECTION("particles without a PDG listing") {
    CHECK(svc.particle(0).name == "unknown");
    CHECK_THAT(svc.particle(1000010020).mass, WithinRel(1.875613, 1e-6));
    CHECK(svc.particle(1000020040).charge == 2);
    // quarks have a fractional charge and are not in the table
    CHECK(svc.particle(1).pdgCode == 0);
    CHECK(svc.particle(987654321).pdgCode == 0);
  }
}

TEST_CASE("a particle table can be read from a stream", "[ParticleSvc]") {
  const std::string header =
      "ID,Mass,MassUpper,MassLower,Width,WidthUpper,WidthLower,I,G,P,C,Anti,Charge,Rank,Status,"
      "Name,Quarks,Latex\n";

  SECTION("well-formed table") {
    std::istringstream in("# test table - version 1\n" + header +
                          "1,4.7,0.07,0.07,-1,-1,-1,1/2,5,1,5,1,-1,0,0,d,d,d\n"
                          "12,-1,-1,-1,0,0,0,,5,5,5,1,0,0,1,nu(e),,\\nu_{e}\n"
                          "211,139.57039,0.00018,0.00018,2.5284e-14,5e-18,5e-18,1,-1,-1,5,2,3,0,0,"
                          "pi,uD,\\pi^{+}\n"
                          "-2212,938.27208816,2.9e-07,2.9e-07,0,0,0,1/2,5,-1,5,1,-3,4,0,p,UUD,"
                          "\\overline{p}\n");
    std::string source;
    const auto map = ParticleSvc::readTable(in, &source);
    CHECK(source == "test table - version 1");
    REQUIRE(map.size() == 3);
    CHECK_FALSE(map.contains(1));
    CHECK(map.at(12).mass == 0.0);
    CHECK_THAT(map.at(211).mass, WithinRel(0.13957039, 1e-12));
    CHECK(map.at(211).charge == 1);
    CHECK(map.at(-2212).charge == -1);
    CHECK(map.at(-2212).name == "p~-");
  }

  SECTION("comment lines without text are skipped") {
    std::istringstream in("#\n#   \n# test table\n" + header +
                          "22,0,0,0,0,0,0,,5,-1,-1,0,0,0,0,gamma,,\\gamma\n");
    std::string source;
    const auto map = ParticleSvc::readTable(in, &source);
    CHECK(source == "test table");
    CHECK(map.size() == 1);
  }

  SECTION("fields that are not entirely a finite number are rejected") {
    const std::string tail = ",0,0,0,0,0,1,-1,-1,5,2,3,0,0,pi,uD,\\pi^{+}\n";
    for (const std::string mass : {"139.57039oops", "inf", "nan", "", " 139.57039"}) {
      std::istringstream in(header + "211," + mass + tail);
      CHECK_THROWS_AS(ParticleSvc::readTable(in), std::runtime_error);
    }
    std::istringstream bad_id(header + "211x,139.57039" + tail);
    CHECK_THROWS_AS(ParticleSvc::readTable(bad_id), std::runtime_error);
    std::istringstream bad_charge(header +
                                  "211,139.57039,0,0,0,0,0,1,-1,-1,5,2,3.0,0,0,pi,uD,\\pi^{+}\n");
    CHECK_THROWS_AS(ParticleSvc::readTable(bad_charge), std::runtime_error);
  }

  SECTION("malformed tables are rejected") {
    std::istringstream no_header("211,139.57039\n");
    CHECK_THROWS_AS(ParticleSvc::readTable(no_header), std::runtime_error);
    std::istringstream short_row(header + "211,139.57039\n");
    CHECK_THROWS_AS(ParticleSvc::readTable(short_row), std::runtime_error);
    std::istringstream not_a_number(header +
                                    "211,heavy,0,0,0,0,0,1,-1,-1,5,2,3,0,0,pi,uD,\\pi^{+}\n");
    CHECK_THROWS_AS(ParticleSvc::readTable(not_a_number), std::runtime_error);
  }
}
