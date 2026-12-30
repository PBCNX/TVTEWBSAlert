// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#pragma once

#include <cstdint>
#include <string>

namespace tvtc::AreaNames {

std::wstring NormalizeCountryCode(const std::wstring& code);
const wchar_t* PhName(std::uint16_t code);
std::wstring Raw(std::uint16_t code);
std::wstring DisplayName(std::uint16_t code, const std::wstring& countryCode,
                         bool streamJapan, bool regionJapan, bool regionKnown);

}
