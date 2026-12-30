// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#pragma once

#include "EwbsEngine.h"
#include "EwbsSettings.h"

#include <cstdint>

namespace tvtc {

enum class AlertPresentation {
    None,
    QuietStrip,
    FullBand,
};

struct PresentationDecision {
    AlertPresentation presentation = AlertPresentation::None;
    bool chimeEligible = false;
};

// Values exposed as the TVTEWBSAlert.State window property for the data page.
enum class WarningState : int {
    StandsAside = 1,
    ShowsWords = 2,
    HidesWords = 3,
    OnDutyWaiting = 4,
};

bool IsPhilippineAreaCode(std::uint16_t code);
bool DoesEwbsAreaCover(std::uint16_t alertArea, std::uint16_t location);
PresentationDecision DecidePresentation(const AlertView& alert, WarningMode mode, bool automaticAllows,
                                        bool phHost, std::uint16_t location, OtherAreaMode otherAreas);
WarningState DecideWarningState(const AlertView& alert, bool modeAllowsWarning, AlertPresentation presentation,
                                bool pictureOn);

}
