// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV-MOD (EwbsBandView.java, EwbsBandData.java), Copyright (c) 2026 jpdcs and PBCNX, MIT License. See NOTICE.
// Adapted in part from TVTCaptionDTVph (CaptionOverlay), Copyright (c) 2026 PBCNX, GPL-2.0-or-later. See NOTICE.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "EwbsDecoder.h"
#include "EwbsTextLayout.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Gdiplus {
class Graphics;
}

namespace tvtc {

inline constexpr wchar_t kWarningStateProperty[] = L"TVTEWBSAlert.State";

struct BandView {
    std::wstring title;
    std::wstring codes;
    std::vector<EwbsRun> runs;
    bool quietStrip = false;
};

void DrawQuietStrip(Gdiplus::Graphics& graphics, const BandView& view, const QuietStripLayout& layout,
                    int width, int height);
std::uint32_t EwbsTextColorArgb(int fg, int bg);

class BandOverlay {
public:
    bool Initialize(HINSTANCE instance, HWND owner);
    void Shutdown();
    HWND Window() const { return hwnd_; }
    HWND Owner() const { return owner_; }
    bool SetOwner(HWND owner);
    void SetTickCallback(void (*callback)(void*), void* context);
    void SetView(const BandView& view);
    void SetVisible(bool visible);
    void SetWarningState(int state);
    int WarningState() const { return warningState_; }
    void SetVideoRect(const RECT& videoScreenRect);
    void ClearVideoRect();
    void SetPulseTime(std::uint64_t milliseconds, bool animationsEnabled);
    void Flush();
    bool LastUpdateSucceeded() const { return lastUpdateSucceeded_; }
    DWORD LastUpdateError() const { return lastUpdateError_; }

private:
    struct Metrics {
        float width = 0.0f;
        float height = 0.0f;
        float headerHeight = 0.0f;
        float titleFont = 0.0f;
        float iconSize = 0.0f;
        float padX = 0.0f;
        float bodyFont = 0.0f;
        float lineHeight = 0.0f;
        float bodyTopPad = 0.0f;
        float bodyBottomPad = 0.0f;
        float codesFont = 0.0f;
        float codesHeight = 0.0f;
        int statementRows = 1;
    };

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
    Metrics ComputeMetrics(bool hasCodes, bool quietStrip) const;
    void UpdateWindowBounds();
    void Render();
    static bool SameView(const BandView& a, const BandView& b);

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    BandView view_;
    RECT videoRect_ = {};
    RECT bandRect_ = {};
    bool hasVideo_ = false;
    bool visible_ = false;
    bool dirty_ = true;
    int warningState_ = 1;
    bool lastUpdateSucceeded_ = false;
    DWORD lastUpdateError_ = 0;
    float pulseAlpha_ = 1.0f;
    std::uint64_t pulseTime_ = ~0ULL;
    bool animationsEnabled_ = true;
    Metrics metrics_;
    QuietStripLayout quietLayout_;
    void (*tickCallback_)(void*) = nullptr;
    void* tickContext_ = nullptr;
};

}
