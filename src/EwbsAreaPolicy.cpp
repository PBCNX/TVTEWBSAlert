// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#include "EwbsAreaPolicy.h"

#include "EwbsAreaNames.h"

#include <cwctype>

namespace tvtc {

bool IsPhilippineAreaCode(std::uint16_t code) {
    return AreaNames::PhName(static_cast<std::uint16_t>(code & 0x0FFF)) != nullptr;
}

bool DoesEwbsAreaCover(std::uint16_t alertArea, std::uint16_t location) {
    alertArea &= 0x0FFF;
    location &= 0x0FFF;
    // PH pack hierarchy: zone bits 11-9, region bits 8-5, entry bits 4-0.
    // Rule written here from the allocation: either code covers itself, a zone
    // covers its regions/cities, a region covers its cities; different zones
    // or different cities of one region do not cover each other.
    if (alertArea == location || alertArea == 0x200 || location == 0x200) return true;
    if ((alertArea & 0xE00) != (location & 0xE00)) return false;
    if ((alertArea & 0x1FF) == 0 || (location & 0x1FF) == 0) return true;
    if ((alertArea & 0xFE0) != (location & 0xFE0)) return false;
    if ((alertArea & 0x01F) == 0 || (location & 0x01F) == 0) return true;
    return false;
}

PresentationDecision DecidePresentation(const AlertView& alert, WarningMode mode, bool automaticAllows,
                                        bool phHost, std::uint16_t location, OtherAreaMode otherAreas) {
    PresentationDecision decision;
    if (!alert.visible || mode == WarningMode::Off) return decision;
    if (mode == WarningMode::Always) return {AlertPresentation::FullBand, true};
    if (!automaticAllows) return decision;
    if (alert.awaitingArea) return decision;
    if (!phHost || alert.areaGraceExpired || alert.areas.empty()) {
        return {AlertPresentation::FullBand, true};
    }

    const std::uint16_t viewer = static_cast<std::uint16_t>(location & 0x0FFF);
    bool anyPhilippine = false;
    bool covers = false;
    for (const std::uint16_t area : alert.areas) {
        if (!IsPhilippineAreaCode(area)) continue;
        anyPhilippine = true;
        if (DoesEwbsAreaCover(area, viewer)) {
            covers = true;
            break;
        }
    }
    // No PH code, no area list (including a descriptor-free alert after its grace wait),
    // or Show All Alerts (0) cannot be checked and is never filtered.
    if (!anyPhilippine || viewer == 0 || covers) return {AlertPresentation::FullBand, true};

    switch (otherAreas) {
    case OtherAreaMode::QuietStrip:
        return {AlertPresentation::QuietStrip, false};
    case OtherAreaMode::FullBand:
        return {AlertPresentation::FullBand, false};
    case OtherAreaMode::ShowNothing:
    default:
        return {AlertPresentation::None, false};
    }
}

WarningState DecideWarningState(const AlertView& alert, bool modeAllowsWarning, AlertPresentation presentation,
                                bool pictureOn) {
    if (!modeAllowsWarning) return WarningState::StandsAside;
    if (!alert.textActive || alert.awaitingArea) return WarningState::OnDutyWaiting;
    if (presentation == AlertPresentation::None) return WarningState::HidesWords;
    bool words = false;
    for (wchar_t ch : alert.text) {
        if (!std::iswspace(ch)) {
            words = true;
            break;
        }
    }
    if (!words || !pictureOn) return WarningState::OnDutyWaiting;
    return WarningState::ShowsWords;
}

}
