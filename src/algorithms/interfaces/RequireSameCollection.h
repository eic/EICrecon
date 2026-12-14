// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon Authors

#pragma once

#include <fmt/format.h>
#include <podio/ObjectID.h>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>

namespace eicrecon {

/*! Returns true if `object` is an element of `collection`.
 *
 *  - Collections registered with a Frame (the normal case in EICrecon) have a
 *    unique collection ID. For those, the check is O(1): compare the
 *    collection ID stored in the object's ObjectID and bounds-check its index.
 *  - Subset collections keep the ObjectIDs of the original collection, and
 *    collections that were never registered (e.g. in unit tests) all share
 *    the `untracked` ID. For those, fall back to an O(N) identity comparison
 *    against the elements of `collection`.
 *
 *  Unset relations (`!object.isAvailable()`) are not elements of any
 *  collection.
 */
template <typename Object, typename Collection>
bool isElementOf(const Object& object, const Collection& collection) {
  if (!object.isAvailable()) {
    return false;
  }
  constexpr auto untracked = static_cast<std::uint32_t>(podio::ObjectID::untracked);
  if (collection.getID() != untracked && !collection.isSubsetCollection()) {
    const auto id = object.getObjectID();
    return id.collectionID == collection.getID() && id.index >= 0 &&
           static_cast<std::size_t>(id.index) < collection.size();
  }
  for (const auto& element : collection) {
    if (element == object) {
      return true;
    }
  }
  return false;
}

/*! Throws std::runtime_error unless every object reached through `getRelated`
 *  from `relations` is an element of `targets`.
 *
 *  Intended for algorithms that take a relation collection together with the
 *  collection the relations are supposed to point into (e.g. track-cluster
 *  matches plus the matched clusters). A wiring mistake in a plugin (matches
 *  from one calorimeter, clusters from another) otherwise silently produces
 *  wrong output. Call once per event, before any early return:
 *
 *  \code
 *  requireSameCollection(*in_matches, [](const auto& m) { return m.getCluster(); },
 *                        *in_clusters, "TrackClusterMatch::cluster");
 *  \endcode
 *
 *  Unset relations are skipped; this only checks relations that are set.
 */
template <typename Relations, typename Getter, typename Targets>
void requireSameCollection(const Relations& relations, Getter&& getRelated, const Targets& targets,
                           std::string_view description) {
  for (const auto& relation : relations) {
    const auto related = getRelated(relation);
    if (!related.isAvailable()) {
      continue;
    }
    if (!isElementOf(related, targets)) {
      const auto id = related.getObjectID();
      throw std::runtime_error(fmt::format(
          "{}: related object (collectionID {:#010x}, index {}) is not an element of the "
          "supplied target collection (collectionID {:#010x}, size {}). Check the input "
          "collection pairing in the plugin.",
          description, id.collectionID, id.index, targets.getID(), targets.size()));
    }
  }
}

} // namespace eicrecon
