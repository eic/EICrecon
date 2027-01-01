// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#pragma once

#include <string>
#include <vector>

namespace eicrecon {

struct PandoraPFAConfig;

/// The values for the Pandora settings in the configuration, as "Section/Parameter=value".
std::vector<std::string> pandoraSettingsValues(const PandoraPFAConfig& cfg);

/// Change parameter values in Pandora XML settings.
///
/// A section is an algorithm type, or the name of a plugin. A change applies to all sections of
/// this name, including daughter algorithms.
///
/// @param xmlContent The original XML settings.
/// @param overrides  Changes, as "Section/Parameter=value", to parameters which are present.
/// @param values     Values, as "Section/Parameter=value", which are applied before the overrides.
///                   A parameter which is not present in a section is added to it, and nothing
///                   happens if there is no such section.
/// @param changed    If not null: receives "Section/Parameter: old -> new" for each value which
///                   is different from the original one.
/// @return The XML settings with all changes applied.
/// @throws std::runtime_error if the XML or a change cannot be parsed, or if the parameter of an
///         override is not present. Pandora ignores unknown parameters, so they would otherwise
///         go unnoticed.
std::string applyXmlParameterOverrides(const std::string& xmlContent,
                                       const std::vector<std::string>& overrides,
                                       const std::vector<std::string>& values = {},
                                       std::vector<std::string>* changed      = nullptr);

} // namespace eicrecon
