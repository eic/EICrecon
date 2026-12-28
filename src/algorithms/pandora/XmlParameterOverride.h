// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <string>
#include <vector>

namespace eicrecon {

/// Change parameter values in Pandora XML settings.
///
/// @param xmlContent The original XML settings.
/// @param overrides  Changes, as "Section/Parameter=value". The section is an algorithm type,
///                   or the name of a plugin. A change applies to all algorithms of this type,
///                   including daughter algorithms.
/// @return The XML settings with all changes applied.
/// @throws std::runtime_error if the XML or a change cannot be parsed, or if the parameter is not
///         present. Pandora ignores unknown parameters, so they would otherwise go unnoticed.
std::string applyXmlParameterOverrides(const std::string& xmlContent,
                                       const std::vector<std::string>& overrides);

} // namespace eicrecon
