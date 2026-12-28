// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 EICrecon authors

#include "XmlParameterOverride.h"

#include <Xml/tinyxml.h>
#include <stdexcept>

namespace eicrecon {

namespace {

  /// Set a parameter in all algorithms or plugins with the given section name below @p parent.
  /// @return The number of values which were set.
  unsigned int setParameter(pandora::TiXmlElement& parent, const std::string& section,
                            const std::string& parameter, const std::string& value) {
    unsigned int count = 0;
    for (auto* child = parent.FirstChildElement(); child != nullptr;
         child       = child->NextSiblingElement()) {
      // An algorithm has a type, the section of a plugin only has a name
      const char* type = child->Attribute("type");
      if (section == (type != nullptr ? type : child->Value())) {
        for (auto* element = child->FirstChildElement(parameter); element != nullptr;
             element       = element->NextSiblingElement(parameter)) {
          element->Clear();
          element->InsertEndChild(pandora::TiXmlText(value));
          ++count;
        }
      }
      count += setParameter(*child, section, parameter, value);
    }
    return count;
  }

} // namespace

std::string applyXmlParameterOverrides(const std::string& xmlContent,
                                       const std::vector<std::string>& overrides) {
  pandora::TiXmlDocument document;
  document.Parse(xmlContent.c_str());
  if (document.Error() || document.RootElement() == nullptr) {
    throw std::runtime_error(std::string("Pandora settings are not valid XML: ") +
                             document.ErrorDesc());
  }

  for (const auto& entry : overrides) {
    const auto slash  = entry.find('/');
    const auto equals = entry.find('=');
    if (slash == 0 || equals == std::string::npos || slash >= equals || equals - slash == 1) {
      throw std::runtime_error("Pandora settings override '" + entry +
                               "' is not of the form Section/Parameter=value");
    }
    if (setParameter(*document.RootElement(), entry.substr(0, slash),
                     entry.substr(slash + 1, equals - slash - 1), entry.substr(equals + 1)) == 0) {
      throw std::runtime_error("Pandora settings override '" + entry +
                               "' does not match any parameter in the settings file");
    }
  }

  pandora::TiXmlPrinter printer;
  document.Accept(&printer);
  return printer.Str();
}

} // namespace eicrecon
