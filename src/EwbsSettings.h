// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#pragma once

#include <string>

namespace tvtc {

enum class WarningMode {
    Automatic = 0,
    Always = 1,
    Off = 2,
};

enum class OtherAreaMode {
    ShowNothing = 0,
    QuietStrip = 1,
    FullBand = 2,
};

struct EwbsSettings {
    WarningMode warning = WarningMode::Automatic;
    OtherAreaMode otherAreas = OtherAreaMode::QuietStrip;
    bool sound = true;
    void Clamp();
};

WarningMode WarningModeFromInt(int value);
int WarningModeToInt(WarningMode mode);
OtherAreaMode OtherAreaModeFromInt(int value);
int OtherAreaModeToInt(OtherAreaMode mode);
bool ShouldStartWatching(bool hostEnabled, WarningMode mode);
bool LoadEwbsSettings(const std::wstring& iniPath, EwbsSettings& settings);
bool SaveEwbsSettings(const std::wstring& iniPath, const EwbsSettings& settings);

}
