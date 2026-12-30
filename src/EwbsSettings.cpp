// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#define NOMINMAX
#include <windows.h>

#include "EwbsSettings.h"

namespace tvtc {

constexpr wchar_t kSection[] = L"Settings";

void EwbsSettings::Clamp() {
    if (warning != WarningMode::Automatic && warning != WarningMode::Always && warning != WarningMode::Off) {
        warning = WarningMode::Automatic;
    }
    if (otherAreas != OtherAreaMode::ShowNothing && otherAreas != OtherAreaMode::QuietStrip &&
        otherAreas != OtherAreaMode::FullBand) {
        otherAreas = OtherAreaMode::QuietStrip;
    }
}

WarningMode WarningModeFromInt(int value) {
    if (value == 1) return WarningMode::Always;
    if (value == 2) return WarningMode::Off;
    return WarningMode::Automatic;
}

int WarningModeToInt(WarningMode mode) {
    return static_cast<int>(mode);
}

OtherAreaMode OtherAreaModeFromInt(int value) {
    if (value == 0) return OtherAreaMode::ShowNothing;
    if (value == 2) return OtherAreaMode::FullBand;
    return OtherAreaMode::QuietStrip;
}

int OtherAreaModeToInt(OtherAreaMode mode) {
    return static_cast<int>(mode);
}

bool ShouldStartWatching(bool hostEnabled, WarningMode mode) {
    return hostEnabled && mode != WarningMode::Off;
}

bool LoadEwbsSettings(const std::wstring& iniPath, EwbsSettings& settings) {
    if (iniPath.empty()) return false;
    EwbsSettings loaded;
    loaded.warning = WarningModeFromInt(static_cast<int>(GetPrivateProfileIntW(kSection, L"Warning", 0, iniPath.c_str())));
    loaded.otherAreas = OtherAreaModeFromInt(static_cast<int>(GetPrivateProfileIntW(kSection, L"OtherAreas", 1, iniPath.c_str())));
    loaded.sound = GetPrivateProfileIntW(kSection, L"Sound", 1, iniPath.c_str()) != 0;
    loaded.Clamp();
    settings = loaded;
    return true;
}

bool SaveEwbsSettings(const std::wstring& iniPath, const EwbsSettings& settings) {
    if (iniPath.empty()) return false;
    EwbsSettings saved = settings;
    saved.Clamp();
    const bool warning = WritePrivateProfileStringW(kSection, L"Warning",
        std::to_wstring(WarningModeToInt(saved.warning)).c_str(), iniPath.c_str()) != FALSE;
    const bool other = WritePrivateProfileStringW(kSection, L"OtherAreas",
        std::to_wstring(OtherAreaModeToInt(saved.otherAreas)).c_str(), iniPath.c_str()) != FALSE;
    const bool sound = WritePrivateProfileStringW(kSection, L"Sound", saved.sound ? L"1" : L"0", iniPath.c_str()) != FALSE;
    return warning && other && sound;
}

}
