// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026, Simon Gardner

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <type_traits>
#include <utility>
#include <vector>

#include "algorithms/meta/SubDivideFunctors.h"

using eicrecon::Chain;
using eicrecon::ChainInvoker;
using eicrecon::RangeSplit;
using eicrecon::ValueSplit;

struct Dummy {
  int value;
  float fvalue;
  double dvalue;
  int getValue() const { return value; }
  float getFValue() const { return fvalue; }
  double getDValue() const { return dvalue; }
  const double& getDValueRef() const { return dvalue; }
};

struct Wrapper {
  int value;
  Dummy dummy;
  int getValue() const { return value; }
  const Dummy& getDummy() const { return dummy; }
  Dummy getDummyCopy() const { return dummy; }
};

TEST_CASE("RangeSplit works with double values", "[SubDivideFunctors]") {
  RangeSplit<Chain<&Dummy::getDValue>> split({{0.0, 4.5}, {5.0, 10.0}});
  const Dummy d1{.value = 0, .fvalue = 0.0F, .dvalue = 3.5};
  const Dummy d2{.value = 0, .fvalue = 0.0F, .dvalue = 7.0};
  REQUIRE(split(d1) == std::vector<std::size_t>{0});
  REQUIRE(split(d2) == std::vector<std::size_t>{1});
}

TEST_CASE("RangeSplit excludes boundaries", "[SubDivideFunctors]") {
  RangeSplit<Chain<&Dummy::getDValue>> split({{0.0, 4.0}, {5.0, 10.0}});
  const Dummy d1{.value = 0, .fvalue = 0.0F, .dvalue = 0.0};
  const Dummy d2{.value = 0, .fvalue = 0.0F, .dvalue = 4.0};
  const Dummy d3{.value = 0, .fvalue = 0.0F, .dvalue = 5.0};
  const Dummy d4{.value = 0, .fvalue = 0.0F, .dvalue = 10.0};
  REQUIRE(split(d1).empty());
  REQUIRE(split(d2).empty());
  REQUIRE(split(d3).empty());
  REQUIRE(split(d4).empty());
}

TEST_CASE("RangeSplit works with chained accessors", "[SubDivideFunctors]") {
  RangeSplit<Chain<&Wrapper::getDummy, &Dummy::getDValue>> split({{0.0, 5.0}, {5.0, 10.0}});
  const Wrapper w1{.value = 0, .dummy = Dummy{.value = 0, .fvalue = 0.0F, .dvalue = 3.5}};
  const Wrapper w2{.value = 0, .dummy = Dummy{.value = 0, .fvalue = 0.0F, .dvalue = 7.0}};
  REQUIRE(split(w1) == std::vector<std::size_t>{0});
  REQUIRE(split(w2) == std::vector<std::size_t>{1});
}

// Regression: an accessor returning by value followed by one returning a reference
// to a member of that temporary must not yield a dangling reference.
TEST_CASE("RangeSplit works with by-value then by-reference chained accessors",
          "[SubDivideFunctors]") {
  static_assert(!std::is_reference_v<
                    decltype(ChainInvoker<&Wrapper::getDummyCopy, &Dummy::getDValueRef>::invoke(
                        std::declval<const Wrapper&>()))>,
                "ChainInvoker must not return a reference into a destroyed temporary");
  RangeSplit<Chain<&Wrapper::getDummyCopy, &Dummy::getDValueRef>> split({{0.0, 5.0}, {5.0, 10.0}});
  const Wrapper w1{.value = 0, .dummy = Dummy{.value = 0, .fvalue = 0.0F, .dvalue = 3.5}};
  const Wrapper w2{.value = 0, .dummy = Dummy{.value = 0, .fvalue = 0.0F, .dvalue = 7.0}};
  REQUIRE(split(w1) == std::vector<std::size_t>{0});
  REQUIRE(split(w2) == std::vector<std::size_t>{1});
}

TEST_CASE("ValueSplit with single member function", "[SubDivideFunctors]") {
  ValueSplit<&Wrapper::getValue> split({{1}, {2}});
  const Wrapper o1{.value = 1, .dummy = Dummy{.value = 4, .fvalue = 0.0F, .dvalue = 0.0}};
  const Wrapper o2{.value = 2, .dummy = Dummy{.value = -3, .fvalue = 0.0F, .dvalue = 0.0}};
  REQUIRE(split(o1) == std::vector<std::size_t>{0});
  REQUIRE(split(o2) == std::vector<std::size_t>{1});
}

TEST_CASE("Edge cases: empty ranges and values not matching", "[SubDivideFunctors]") {
  RangeSplit<Chain<&Dummy::getDValue>> split({});
  const Dummy d{.value = 0, .fvalue = 0.0F, .dvalue = 42.0};
  REQUIRE(split(d).empty());

  ValueSplit<&Wrapper::getValue> splitV({{1}, {2}});
  const Wrapper w{.value = 42, .dummy = Dummy{.value = 0, .fvalue = 0.0F, .dvalue = 0.0}};
  REQUIRE(splitV(w).empty());
}
