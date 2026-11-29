// SPDX-License-Identifier: Apache-2.0
// Copyright (C) 2014-2024 Key4hep-Project
// Adapted from:
// - https://github.com/key4hep/k4FWCore/blob/cc6a28a245592a5b54667925a4b2e3809e6eba54/k4FWCore/components/UniqueIDGenSvc.h
// - https://github.com/key4hep/k4FWCore/blob/cc6a28a245592a5b54667925a4b2e3809e6eba54/k4FWCore/components/UniqueIDGenSvc.cpp
// Local modifications:
// Copyright (C) 2025 Wouter Deconinck
// - portable hash that reproduces libstdc++ std::hash on all standard libraries (2026)

#pragma once

#include <edm4hep/EventHeaderCollection.h>
#include <edm4hep/EDM4hepVersion.h>
#include <algorithms/logger.h>
#include <algorithms/service.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>

namespace algorithms {

namespace detail {

  /// Portable reimplementation of libstdc++'s std::_Hash_bytes for 64-bit size_t
  /// (libsupc++/hash_bytes.cc), which backs std::hash<std::string_view> and
  /// std::hash<std::bitset<N>> in libstdc++.
  ///
  /// The standard does not specify std::hash, and libc++ hashes std::bitset by
  /// XOR-ing its 64-bit words. With the bit layout used by UniqueIDGenSvc this puts
  /// the event number only in the upper 32 bits of the ID. On macOS, where
  /// uint_fast32_t is 32 bits wide, std::default_random_engine(id) discards those
  /// bits, and every event in a run gets the same random sequence.
  ///
  /// Using this function on all platforms keeps the IDs identical to those
  /// previously obtained with libstdc++ (Linux), and mixes all input bits into the
  /// lower 32 bits of the ID.
  constexpr std::uint64_t hash_bytes(const unsigned char* buf, std::size_t len,
                                     std::uint64_t seed = 0xc70f6907UL) {
    constexpr std::uint64_t mul = (std::uint64_t{0xc6a4a793UL} << 32) + std::uint64_t{0x5bd1e995UL};
    constexpr auto shift_mix    = [](std::uint64_t v) { return v ^ (v >> 47); };
    // little-endian load of n <= 8 bytes, independent of host byte order
    constexpr auto load_bytes = [](const unsigned char* p, std::size_t n) {
      std::uint64_t result = 0;
      for (std::size_t i = n; i-- > 0;) {
        result = (result << 8) | p[i];
      }
      return result;
    };

    const std::size_t len_aligned = len & ~std::size_t{0x7};
    std::uint64_t hash            = seed ^ (len * mul);
    for (std::size_t i = 0; i < len_aligned; i += 8) {
      hash ^= shift_mix(load_bytes(buf + i, 8) * mul) * mul;
      hash *= mul;
    }
    if ((len & 0x7) != 0) {
      hash ^= load_bytes(buf + len_aligned, len & 0x7);
      hash *= mul;
    }
    hash = shift_mix(hash) * mul;
    return shift_mix(hash);
  }

  inline std::uint64_t hash_string(std::string_view str) {
    return hash_bytes(reinterpret_cast<const unsigned char*>(str.data()), str.size());
  }

} // namespace detail

class UniqueIDGenSvc : public LoggedService<UniqueIDGenSvc> {
public:
  using event_num_t = decltype(std::declval<edm4hep::EventHeader>().getEventNumber());
  using run_num_t   = decltype(std::declval<edm4hep::EventHeader>().getRunNumber());

  using seed_t = uint64_t;

private:
  static constexpr size_t event_num_digits = std::numeric_limits<event_num_t>::digits;
  static constexpr size_t run_num_digits   = std::numeric_limits<run_num_t>::digits;
  static constexpr size_t seed_digits      = std::numeric_limits<seed_t>::digits;
  static constexpr size_t name_digits      = std::numeric_limits<size_t>::digits;

  static_assert(name_digits == 64 && seed_digits == 64, "64-bit size_t required");
  static_assert(event_num_digits <= 64 && run_num_digits <= 64);

public:
  virtual void init() {}

  // calculate a unique id from name and the event header
  size_t getUniqueID(const edm4hep::EventHeader& evt_header, const std::string_view& name) const {
    return getUniqueID(evt_header.getEventNumber(), evt_header.getRunNumber(), name);
  }
  // calculate a unique id from name and the first element of collection
  size_t getUniqueID(const edm4hep::EventHeaderCollection& evt_headers,
                     const std::string_view& name) const {
    return getUniqueID(evt_headers.at(0), name);
  }
  // calculate a unique id from name and the event and run numbers
  size_t getUniqueID(const event_num_t evt_num, const run_num_t run_num,
                     const std::string_view& name) const {
    // Pack name hash, run number, event number and seed into a little-endian bit
    // string, with the same layout as a libstdc++ std::bitset of the combined width.
    constexpr std::size_t combined_digits =
        seed_digits + event_num_digits + run_num_digits + name_digits;
    std::array<unsigned char, (combined_digits + 7) / 8> combined_bytes{};
    std::size_t bit = 0;
    auto pack       = [&combined_bytes, &bit](std::uint64_t value, std::size_t digits) {
      for (std::size_t i = 0; i < digits; ++i, ++bit) {
        if (((value >> i) & 1U) != 0U) {
          combined_bytes[bit / 8] |= static_cast<unsigned char>(1U << (bit % 8));
        }
      }
    };
    pack(detail::hash_string(name), name_digits);
    pack(run_num, run_num_digits);
    pack(evt_num, event_num_digits);
    pack(m_seed.value(), seed_digits);

    auto hash =
        static_cast<size_t>(detail::hash_bytes(combined_bytes.data(), combined_bytes.size()));

    if (m_checkDuplicates) {
      auto [it, inserted] = [=, this, &name]() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_uniqueIDs.insert({hash, {evt_num, run_num, std::string{name}}});
      }();
      if (!inserted) {
        const auto& [id_evt, id_run, id_name] = it->second;
        // TODO log to error
        throw std::runtime_error(std::format(
            "Duplicate ID for event number, run number and algorithm name: {}, {}, \"{}\". "
            "ID already assigned to: {}, {}, \"{}\"",
            evt_num, run_num, name, id_evt, id_run, id_name));
      }
    }

    return hash;
  };

protected:
  ALGORITHMS_DEFINE_LOGGED_SERVICE(UniqueIDGenSvc)

private:
  Property<size_t> m_seed{this, "seed", 1, "Random seed for the internal random engine"};
  Property<bool> m_checkDuplicates{
      this, "checkDuplicates", false,
      "Caches obtained ID and throws an exception if a duplicate would be returned"};

  mutable std::unordered_map<size_t, std::tuple<event_num_t, run_num_t, std::string>, std::identity>
      m_uniqueIDs;
  mutable std::mutex m_mutex;
};

} // namespace algorithms
