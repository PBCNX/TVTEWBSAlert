// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#pragma once

#include "EwbsDecoder.h"

#include <string>
#include <vector>

namespace tvtc {

struct QuietStripLayout {
    std::vector<std::wstring> lines;
    float fontPixels = 0.0f;
    float padX = 0.0f;
    float padY = 0.0f;
    float lineHeight = 0.0f;
    float height = 0.0f;
    bool truncated = false;
};

struct FullBandTextFit {
    int lines = 0;
    bool truncated = false;
    float bodyFont = 0.0f;
    float textWidth = 0.0f;
};

// words must already be compacted to single spaces between words.
QuietStripLayout BuildQuietStripLayout(const std::wstring& title, const std::wstring& compactWords,
                                       int bandWidth, int videoHeight, const wchar_t* familyName);
// Mirrors the full-band character wrapper for fitting tests at a given video size.
FullBandTextFit MeasureFullBandText(const std::vector<EwbsRun>& runs, int videoWidth, int videoHeight,
                                    const wchar_t* familyName);

}
