// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <cctype>
#include <map>
#include <optional>
#include <string>

namespace ocudu {

/// \brief Parses a list of comma separated \c key=value pairs, as used by the radio arguments.
///
/// \return The parsed pairs, or \c nullopt if the text has an invalid format. An empty text is valid.
inline std::optional<std::map<std::string, std::string>> soapy_parse_args(const std::string& text)
{
  std::map<std::string, std::string> out;
  size_t                             pos = 0;
  while (pos < text.size()) {
    size_t end = text.find(',', pos);
    if (end == std::string::npos) {
      end = text.size();
    }
    const std::string item = text.substr(pos, end - pos);
    pos                    = end + 1;
    if (item.empty()) {
      continue;
    }
    const size_t eq = item.find('=');
    if (eq == std::string::npos || eq == 0 || eq + 1 == item.size()) {
      return std::nullopt;
    }
    const std::string key   = item.substr(0, eq);
    const std::string value = item.substr(eq + 1);
    for (char c : key) {
      if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_') {
        return std::nullopt;
      }
    }
    out[key] = value;
  }
  return out;
}

} // namespace ocudu
