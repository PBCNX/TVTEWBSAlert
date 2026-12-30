// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV-MOD (EwbsTitles.java), Copyright (c) 2026 jpdcs and PBCNX, MIT License. See NOTICE.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace tvtc {

struct BandText {
    std::wstring title;
    std::wstring codes;
};

std::vector<std::uint16_t> DistinctAreas(const std::vector<std::uint16_t>& areas);
BandText BuildBandText(const std::vector<std::uint16_t>& areas, const std::wstring& countryCode,
                       bool streamJapan, bool regionJapan, bool regionKnown, std::uint16_t viewerLocation = 0);

}
