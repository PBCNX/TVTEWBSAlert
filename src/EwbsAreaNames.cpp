// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#include "EwbsAreaNames.h"

#include <algorithm>
#include <cwctype>
#include <utility>

namespace tvtc::AreaNames {
namespace {

struct PhEntry {
    std::uint16_t code;
    const wchar_t* name;
};

constexpr PhEntry kPhNames[] = {
#include "EwbsAreaNames.inc"
};

}
std::wstring NormalizeCountryCode(const std::wstring& code) {
    std::wstring out;
    for (wchar_t ch : code) {
        if (ch == L'\0') break;
        if (ch == L' ' || ch == L'\t') continue;
        out.push_back(static_cast<wchar_t>(std::towupper(ch)));
    }
    return out;
}

const wchar_t* PhName(std::uint16_t code) {
    const std::uint16_t masked = code & 0x0FFF;
    for (const PhEntry& entry : kPhNames) {
        if (entry.code == masked) return entry.name;
    }
    return nullptr;
}

std::wstring Raw(std::uint16_t code) {
    wchar_t text[16] = {};
    swprintf_s(text, L"0x%03X", static_cast<unsigned int>(code & 0x0FFF));
    return text;
}

std::wstring DisplayName(std::uint16_t code, const std::wstring& countryCode,
                         bool streamJapan, bool regionJapan, bool regionKnown) {
    const std::uint16_t masked = code & 0x0FFF;
    const std::wstring country = NormalizeCountryCode(countryCode);
    if (country == L"PHL") {
        if (const wchar_t* name = PhName(masked)) return name;
        return Raw(masked);
    }
    if (!country.empty()) return Raw(masked);  // No other country's approved name table is bundled in v1.
    if (streamJapan) return Raw(masked);
    if (regionKnown && !regionJapan) {
        if (const wchar_t* name = PhName(masked)) return name;
    }
    return Raw(masked);
}

}
