// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ePIC Collaboration

#include <algorithms/interfaces/UniqueIDGenSvc.h>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <set>
#include <string_view>
#include <type_traits>
#include <version>

using algorithms::UniqueIDGenSvc;

TEST_CASE("UniqueIDGenSvc: string hash matches libstdc++ std::hash", "[UniqueIDGenSvc]") {
  // Reference values from libstdc++ std::hash<std::string_view> (64-bit)
  struct Case {
    std::string_view str;
    std::uint64_t hash;
  };
  constexpr Case cases[] = {
      {.str = "", .hash = 0x553e93901e462a6eULL},
      {.str = "a", .hash = 0x454ddee488c1ed6bULL},
      {.str = "abcdefgh", .hash = 0x783db3e38db898bbULL},
      {.str = "SiliconTrackerDigi", .hash = 0x1fac395f9b56b709ULL},
  };
  for (const auto& [str, hash] : cases) {
    CHECK(algorithms::detail::hash_string(str) == hash);
#if defined(__GLIBCXX__)
    CHECK(std::hash<std::string_view>{}(str) == hash);
#endif
  }
}

TEST_CASE("UniqueIDGenSvc: IDs are identical on all platforms", "[UniqueIDGenSvc]") {
  using event_num_t = UniqueIDGenSvc::event_num_t;
  using run_num_t   = UniqueIDGenSvc::run_num_t;
  if constexpr (std::is_same_v<event_num_t, std::uint64_t> &&
                std::is_same_v<run_num_t, std::uint32_t>) {
    const auto& svc = UniqueIDGenSvc::instance();
    // Reference values from the libstdc++ std::hash<std::bitset> implementation, seed 1
    struct Case {
      event_num_t evt;
      run_num_t run;
      std::string_view name;
      std::uint64_t id;
    };
    constexpr Case cases[] = {
        {.evt = 0ULL, .run = 0U, .name = "test", .id = 0x4245a9a76782e9bdULL},
        {.evt = 1ULL, .run = 0U, .name = "test", .id = 0xe9de2577f2c7d5e2ULL},
        {.evt = 42ULL, .run = 7U, .name = "SiliconTrackerDigi", .id = 0xaea710c2a77830eeULL},
        {.evt  = 123456789ULL,
         .run  = 4321U,
         .name = "EcalBarrelScFiRawHits",
         .id   = 0xc8bd9884b8142f74ULL},
    };
    for (const auto& [evt, run, name, id] : cases) {
      CHECK(svc.getUniqueID(evt, run, name) == id);
    }
  }
}

TEST_CASE("UniqueIDGenSvc: lower 32 bits depend on the event number", "[UniqueIDGenSvc]") {
  // std::default_random_engine takes a 32-bit seed where uint_fast32_t is 32 bits (macOS)
  const auto& svc = UniqueIDGenSvc::instance();
  std::set<std::uint32_t> low_bits;
  constexpr std::size_t numEvents = 1000;
  for (std::size_t ievent = 0; ievent < numEvents; ++ievent) {
    low_bits.insert(static_cast<std::uint32_t>(svc.getUniqueID(ievent, 0, "test_low_bits")));
  }
  CHECK(low_bits.size() == numEvents);
}
