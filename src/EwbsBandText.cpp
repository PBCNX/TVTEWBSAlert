// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV-MOD (EwbsTitles.java), Copyright (c) 2026 jpdcs and PBCNX, MIT License. See NOTICE.
#include "EwbsBandText.h"

#include "EwbsAreaPolicy.h"
#include "EwbsAreaNames.h"

#include <algorithm>
#include <cwctype>
#include <cwchar>

namespace tvtc {
namespace {

bool IsPhZone(std::uint16_t code) {
    return code != 0x200 && (code & 0x01FF) == 0 && AreaNames::PhName(code) != nullptr;
}

bool IsPhRegion(std::uint16_t code) {
    return (code & 0x001F) == 0 && (code & 0x01FF) != 0 && AreaNames::PhName(code) != nullptr;
}

bool IsPhEntry(std::uint16_t code) {
    return code != 0x200 && !IsPhZone(code) && !IsPhRegion(code) && AreaNames::PhName(code) != nullptr;
}

bool IsPhUnit(std::uint16_t code) {
    return AreaNames::PhName(code) != nullptr;
}

bool Absorbs(std::uint16_t parent, std::uint16_t child) {
    if (parent == child || !IsPhUnit(parent) || !IsPhUnit(child)) return false;
    if (parent == 0x200) return true;
    if (IsPhZone(parent)) return (child & 0x0E00) == (parent & 0x0E00);
    if (IsPhRegion(parent)) return IsPhEntry(child) && (child & 0x0FE0) == (parent & 0x0FE0);
    return false;
}

std::vector<std::uint16_t> GroupPhAreas(const std::vector<std::uint16_t>& codes) {
    std::vector<std::uint16_t> units;
    for (std::size_t i = 0; i < codes.size(); ++i) {
        bool nested = false;
        for (std::size_t j = 0; j < codes.size(); ++j) {
            if (i != j && Absorbs(codes[j], codes[i])) {
                nested = true;
                break;
            }
        }
        if (!nested) units.push_back(codes[i]);
    }
    // Every place of a region becomes the region's name.
    for (std::uint16_t region = 0; region < 0x1000; ++region) {
        if (!IsPhRegion(region)) continue;
        std::vector<std::uint16_t> children;
        for (std::uint16_t code = 0; code < 0x1000; ++code) {
            if (IsPhEntry(code) && (code & 0x0FE0) == region) children.push_back(code);
        }
        if (children.empty()) continue;
        bool complete = true;
        for (std::uint16_t child : children) {
            if (std::find(units.begin(), units.end(), child) == units.end()) {
                complete = false;
                break;
            }
        }
        if (!complete) continue;
        std::vector<std::uint16_t> next;
        bool placed = false;
        for (std::uint16_t unit : units) {
            if (std::find(children.begin(), children.end(), unit) != children.end()) {
                if (!placed) next.push_back(region);
                placed = true;
            } else {
                next.push_back(unit);
            }
        }
        units = std::move(next);
    }
    // Every region of a zone becomes the zone's name.
    for (std::uint16_t zone : {std::uint16_t{0x400}, std::uint16_t{0x600}, std::uint16_t{0x800}}) {
        std::vector<std::uint16_t> regions;
        for (std::uint16_t code = 0; code < 0x1000; ++code) {
            if (IsPhRegion(code) && (code & 0x0E00) == zone) regions.push_back(code);
        }
        if (regions.empty()) continue;
        bool complete = true;
        for (std::uint16_t region : regions) {
            if (std::find(units.begin(), units.end(), region) == units.end()) {
                complete = false;
                break;
            }
        }
        if (!complete) continue;
        std::vector<std::uint16_t> next;
        bool placed = false;
        for (std::uint16_t unit : units) {
            if (std::find(regions.begin(), regions.end(), unit) != regions.end()) {
                if (!placed) next.push_back(zone);
                placed = true;
            } else {
                next.push_back(unit);
            }
        }
        units = std::move(next);
    }
    return units;
}

std::size_t RegionPlaceCount(std::uint16_t region) {
    std::size_t count = 0;
    for (std::uint16_t code = 0; code < 0x1000; ++code) {
        if (IsPhEntry(code) && (code & 0x0FE0) == region) ++count;
    }
    return count;
}

void Upper(std::wstring& value) {
    for (wchar_t& ch : value) ch = static_cast<wchar_t>(std::towupper(ch));
}

}

std::vector<std::uint16_t> DistinctAreas(const std::vector<std::uint16_t>& areas) {
    std::vector<std::uint16_t> out;
    for (std::uint16_t code : areas) {
        const std::uint16_t masked = code & 0x0FFF;
        if (std::find(out.begin(), out.end(), masked) == out.end()) out.push_back(masked);
    }
    return out;
}

BandText BuildBandText(const std::vector<std::uint16_t>& areas, const std::wstring& countryCode,
                       bool streamJapan, bool regionJapan, bool regionKnown, std::uint16_t viewerLocation) {
    BandText result;
    result.title = L"EMERGENCY ALERT";
    const std::vector<std::uint16_t> codes = DistinctAreas(areas);
    if (codes.empty()) return result;
    const bool namesArePh = IsPhUnit(codes.front()) &&
        AreaNames::DisplayName(codes.front(), countryCode, streamJapan, regionJapan, regionKnown) ==
            std::wstring(AreaNames::PhName(codes.front()));
    const std::vector<std::uint16_t> units = namesArePh ? GroupPhAreas(codes) : codes;
    const std::uint16_t viewer = static_cast<std::uint16_t>(viewerLocation & 0x0FFF);
    std::size_t first = 0;
    if (namesArePh && viewer != 0) {
        for (std::size_t i = 0; i < units.size(); ++i) {
            if (DoesEwbsAreaCover(units[i], viewer)) {
                first = i;
                break;
            }
        }
    }
    const std::uint16_t focus = units[first];
    std::wstring name = AreaNames::DisplayName(focus, countryCode, streamJapan, regionJapan, regionKnown);
    Upper(name);
    const std::wstring viewerName = namesArePh && viewer != 0 && AreaNames::PhName(viewer) != nullptr
        ? std::wstring(AreaNames::PhName(viewer)) : std::wstring();
    const bool groupedArea = IsPhRegion(focus) || IsPhZone(focus);
    if (units.size() == 1 && IsPhRegion(focus) && viewer == 0) {
        name += L" (" + std::to_wstring(RegionPlaceCount(focus)) + L" AREAS)";
    } else if (namesArePh && groupedArea && focus != 0x200 && viewer != 0 && focus != viewer && !viewerName.empty() &&
               DoesEwbsAreaCover(focus, viewer)) {
        std::wstring including = viewerName;
        Upper(including);
        name += L", INCLUDING " + including;
    }
    result.title += L" - " + name;
    if (units.size() > 1) {
        const std::size_t others = units.size() - 1;
        result.title += L" + " + std::to_wstring(others) + (others == 1 ? L" AREA" : L" AREAS");
    }
    result.codes = L"Area Code: ";
    const std::size_t shown = (std::min)(codes.size(), static_cast<std::size_t>(5));
    for (std::size_t i = 0; i < shown; ++i) {
        if (i > 0) result.codes += L", ";
        wchar_t code[16] = {};
        swprintf_s(code, L"0x%03X", static_cast<unsigned int>(codes[i]));
        result.codes += code;
    }
    if (codes.size() > shown) {
        result.codes += L" \u2026 +" + std::to_wstring(codes.size() - shown);
    }
    return result;
}

}
