// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV-MOD (EwbsBandView.java, EwbsBandData.java), Copyright (c) 2026 jpdcs and PBCNX, MIT License. See NOTICE.
// Adapted in part from TVTCaptionDTVph (CaptionOverlay), Copyright (c) 2026 PBCNX, GPL-2.0-or-later. See NOTICE.
#include "EwbsOverlay.h"
#include "EwbsZOrder.h"

#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <memory>

namespace tvtc {
namespace {

constexpr wchar_t kWindowClass[] = L"TVTEWBSAlertOverlay";
constexpr BYTE kBackgroundOpacity = 217;  // 85% of 255, both header and body.

struct StyledChar {
    wchar_t ch;
    int fg;
    int bg;
    float width;
};

using StyledLine = std::vector<StyledChar>;

bool SameRun(const EwbsRun& a, const EwbsRun& b) {
    return a.fg == b.fg && a.bg == b.bg && a.text == b.text;
}

bool HasCjk(const BandView& view) {
    for (const EwbsRun& run : view.runs) {
        for (wchar_t ch : run.text) {
            if (ch >= 0x2E80 && ch <= 0x9FFF) return true;
        }
    }
    return false;
}

std::wstring CompactRuns(const BandView& view) {
    std::wstring compact;
    bool pendingSpace = false;
    for (wchar_t ch : JoinRuns(view.runs)) {
        if (std::iswspace(ch)) {
            pendingSpace = !compact.empty();
        } else {
            if (pendingSpace) compact.push_back(L' ');
            pendingSpace = false;
            compact.push_back(ch);
        }
    }
    return compact;
}

struct CaptionSearch {
    DWORD processId = 0;
    HWND found = nullptr;
};

BOOL CALLBACK CaptionSearchProc(HWND hwnd, LPARAM lParam) {
    auto* search = reinterpret_cast<CaptionSearch*>(lParam);
    wchar_t className[80] = {};
    if (GetClassNameW(hwnd, className, static_cast<int>(std::size(className))) == 0 ||
        std::wcscmp(className, L"TVTCaptionDTVphOverlay") != 0 || !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    DWORD processId = 0;
    GetWindowThreadProcessId(hwnd, &processId);
    if (processId == search->processId) {
        search->found = hwnd;
        return FALSE;
    }
    return TRUE;
}

HWND FindVisibleCaptionOverlay() {
    CaptionSearch search;
    search.processId = GetCurrentProcessId();
    EnumWindows(CaptionSearchProc, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

}

bool BandOverlay::SameView(const BandView& a, const BandView& b) {
    if (a.title != b.title || a.codes != b.codes || a.runs.size() != b.runs.size() || a.quietStrip != b.quietStrip) return false;
    for (std::size_t i = 0; i < a.runs.size(); ++i) {
        if (!SameRun(a.runs[i], b.runs[i])) return false;
    }
    return true;
}

BandOverlay::Metrics BandOverlay::ComputeMetrics(bool hasCodes, bool quietStrip) const {
    Metrics m;
    if (!hasVideo_) return m;
    const float vw = static_cast<float>(videoRect_.right - videoRect_.left);
    const float vh = static_cast<float>(videoRect_.bottom - videoRect_.top);
    if (vw <= 0.0f || vh <= 0.0f) return m;
    m.width = std::round(vw * 0.90f);
    if (quietStrip) {
        m.height = 1.0f;  // UpdateWindowBounds replaces this with the measured strip height.
        return m;
    }
    m.headerHeight = std::clamp(std::round(vh * 0.065f), 28.0f, 84.0f);
    m.titleFont = std::max(10.0f, m.headerHeight * 0.52f);
    m.iconSize = m.headerHeight * 0.62f;
    m.padX = std::clamp(m.headerHeight * 0.30f, 10.0f, 32.0f);
    m.bodyFont = std::clamp(vh * 0.042f, 14.0f, 50.0f);
    m.lineHeight = std::round(m.bodyFont * 1.50f);
    m.bodyTopPad = std::clamp(m.bodyFont * 0.35f, 4.0f, 18.0f);
    m.bodyBottomPad = std::clamp(m.bodyFont * 0.22f, 3.0f, 12.0f);
    m.statementRows = 3;
    const float statementHeight = m.bodyTopPad + m.statementRows * m.lineHeight + m.bodyBottomPad;
    m.codesFont = std::clamp(std::round(vh * 0.020f), 10.0f, 22.0f);
    m.codesHeight = hasCodes ? std::round(m.codesFont * 1.45f + std::clamp(m.headerHeight * 0.14f, 5.0f, 14.0f)) : 0.0f;
    m.height = std::round(m.headerHeight + statementHeight + m.codesHeight);
    const float maxHeight = std::floor(vh * 0.40f);
    if (m.height > maxHeight && m.height > 0.0f) {
        const float factor = maxHeight / m.height;
        m.headerHeight *= factor;
        m.titleFont *= factor;
        m.iconSize *= factor;
        m.padX = std::max(6.0f, m.padX * factor);
        m.bodyFont *= factor;
        m.lineHeight *= factor;
        m.bodyTopPad *= factor;
        m.bodyBottomPad *= factor;
        m.codesFont *= factor;
        m.codesHeight *= factor;
        m.height = maxHeight;
    }
    return m;
}

bool BandOverlay::Initialize(HINSTANCE instance, HWND owner) {
    instance_ = instance;
    owner_ = owner;
    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance_;
    windowClass.lpszClassName = kWindowClass;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                            kWindowClass, L"", WS_POPUP, 0, 0, 1, 1, owner_, nullptr, instance_, this);
    if (hwnd_ == nullptr) return false;
    if (!SetPropW(hwnd_, kWarningStateProperty, reinterpret_cast<HANDLE>(static_cast<INT_PTR>(warningState_)))) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
        return false;
    }
    return true;
}

bool BandOverlay::SetOwner(HWND owner) {
    if (owner_ == owner && hwnd_ != nullptr) return true;
    HWND replacement = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW,
                                       kWindowClass, L"", WS_POPUP, 0, 0, 1, 1, owner, nullptr, instance_, this);
    if (replacement == nullptr) return false;
    if (!SetPropW(replacement, kWarningStateProperty, reinterpret_cast<HANDLE>(static_cast<INT_PTR>(warningState_)))) {
        DestroyWindow(replacement);
        return false;
    }
    const HWND old = hwnd_;
    hwnd_ = replacement;
    owner_ = owner;
    dirty_ = true;
    if (old != nullptr) DestroyWindow(old);
    UpdateWindowBounds();
    return true;
}

void BandOverlay::Shutdown() {
    if (hwnd_ != nullptr) {
        RemovePropW(hwnd_, kWarningStateProperty);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (instance_ != nullptr) UnregisterClassW(kWindowClass, instance_);
    instance_ = nullptr;
}

void BandOverlay::SetWarningState(int state) {
    warningState_ = state;
    if (hwnd_ != nullptr) {
        SetPropW(hwnd_, kWarningStateProperty, reinterpret_cast<HANDLE>(static_cast<INT_PTR>(warningState_)));
    }
}

LRESULT CALLBACK BandOverlay::WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    BandOverlay* overlay = reinterpret_cast<BandOverlay*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        overlay = static_cast<BandOverlay*>(create->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(overlay));
    }
    if (message == WM_TIMER && wParam == 1 && overlay != nullptr && overlay->tickCallback_ != nullptr) {
        overlay->tickCallback_(overlay->tickContext_);
        return 0;
    }
    if (message == WM_NCHITTEST) return HTTRANSPARENT;
    if (message == WM_ERASEBKGND) return 1;
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

void BandOverlay::SetTickCallback(void (*callback)(void*), void* context) {
    tickCallback_ = callback;
    tickContext_ = context;
}

void BandOverlay::SetView(const BandView& view) {
    if (SameView(view_, view)) return;
    view_ = view;
    dirty_ = true;
    UpdateWindowBounds();
}

void BandOverlay::SetVisible(bool visible) {
    if (visible_ != visible) {
        visible_ = visible;
        dirty_ = true;
    }
}

void BandOverlay::SetVideoRect(const RECT& videoScreenRect) {
    if (hasVideo_ && videoRect_.left == videoScreenRect.left && videoRect_.top == videoScreenRect.top &&
        videoRect_.right == videoScreenRect.right && videoRect_.bottom == videoScreenRect.bottom) {
        return;
    }
    videoRect_ = videoScreenRect;
    hasVideo_ = true;
    dirty_ = true;
    UpdateWindowBounds();
}

void BandOverlay::ClearVideoRect() {
    hasVideo_ = false;
    dirty_ = true;
}

void BandOverlay::SetPulseTime(std::uint64_t milliseconds, bool animationsEnabled) {
    const bool animationsChanged = animationsEnabled_ != animationsEnabled;
    animationsEnabled_ = animationsEnabled;
    float alpha = 1.0f;
    if (animationsEnabled) {
        const double phase = static_cast<double>(milliseconds % 333ULL) / 333.0;
        const double triangle = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * phase);
        alpha = static_cast<float>(0.25 + 0.75 * triangle);
    }
    if (pulseTime_ == ~0ULL || std::fabs(alpha - pulseAlpha_) > 0.004f || animationsChanged) {
        pulseTime_ = milliseconds;
        pulseAlpha_ = alpha;
        if (visible_) dirty_ = true;
    }
}

void BandOverlay::UpdateWindowBounds() {
    if (!hasVideo_ || hwnd_ == nullptr) return;
    metrics_ = ComputeMetrics(!view_.codes.empty(), view_.quietStrip);
    if (metrics_.width <= 0.0f) return;
    const int vw = videoRect_.right - videoRect_.left;
    const int vh = videoRect_.bottom - videoRect_.top;
    if (view_.quietStrip) {
        const wchar_t* family = HasCjk(view_) ? L"Yu Gothic UI" : L"Segoe UI";
        quietLayout_ = BuildQuietStripLayout(view_.title, CompactRuns(view_), static_cast<int>(metrics_.width), vh, family);
        metrics_.height = quietLayout_.height;
    }
    if (metrics_.height <= 0.0f) return;
    const int width = static_cast<int>(metrics_.width);
    const int height = static_cast<int>(metrics_.height);
    const int left = videoRect_.left + (vw - width) / 2;
    const int bandBottom = videoRect_.top + static_cast<int>(std::lround(vh * 491.0f / 540.0f));
    const int top = bandBottom - height;
    const RECT next = {left, top, left + width, top + height};
    if (EqualRect(&next, &bandRect_)) return;
    bandRect_ = next;
    SetWindowPos(hwnd_, nullptr, bandRect_.left, bandRect_.top, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
    dirty_ = true;
}

void BandOverlay::Flush() {
    if (hwnd_ == nullptr) return;
    if (!visible_ || !hasVideo_ || view_.title.empty() || bandRect_.right <= bandRect_.left || bandRect_.bottom <= bandRect_.top) {
        if (IsWindowVisible(hwnd_)) ShowWindow(hwnd_, SW_HIDE);
        return;
    }
    if (dirty_) Render();
    if (!IsWindowVisible(hwnd_)) ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    const HWND caption = FindVisibleCaptionOverlay();
    if (caption != nullptr && caption != hwnd_) PlaceWindowDirectlyAbove(hwnd_, caption);
}

std::uint32_t EwbsTextColorArgb(int fg, int bg) {
    const std::uint32_t fgArgb = EwbsClutArgb(fg);
    if ((fgArgb >> 24) == 0) return 0xFFFFFFFFu;
    if ((EwbsClutArgb(bg) >> 24) == 0 && (fgArgb & 0x00FFFFFFu) == 0) return 0xFFFFFFFFu;
    return fgArgb;
}

void BandOverlay::Render() {
    if (hwnd_ == nullptr) return;
    const int width = bandRect_.right - bandRect_.left;
    const int height = bandRect_.bottom - bandRect_.top;
    if (width <= 0 || height <= 0) return;

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    const HBITMAP bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    if (bitmap == nullptr || pixels == nullptr) {
        lastUpdateSucceeded_ = false;
        lastUpdateError_ = GetLastError();
        return;
    }
    const HDC memory = CreateCompatibleDC(nullptr);
    if (memory == nullptr) {
        lastUpdateSucceeded_ = false;
        lastUpdateError_ = GetLastError();
        DeleteObject(bitmap);
        return;
    }
    const HGDIOBJ oldBitmap = SelectObject(memory, bitmap);
    std::memset(pixels, 0, static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);

    {
        Gdiplus::Bitmap surface(width, height, width * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels));
        Gdiplus::Graphics graphics(&surface);
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);

        const Metrics& m = metrics_;
        if (view_.quietStrip) {
            DrawQuietStrip(graphics, view_, quietLayout_, width, height);
        } else {
        Gdiplus::SolidBrush body(Gdiplus::Color(kBackgroundOpacity, 0, 0, 0));
        graphics.FillRectangle(&body, Gdiplus::RectF(0.0f, m.headerHeight, static_cast<float>(width),
                                                     static_cast<float>(height) - m.headerHeight));
        Gdiplus::SolidBrush header(Gdiplus::Color(kBackgroundOpacity, 0x8B, 0, 0));
        graphics.FillRectangle(&header, Gdiplus::RectF(0.0f, 0.0f, static_cast<float>(width), m.headerHeight));

        const Gdiplus::FontFamily uiFamily(L"Segoe UI");
        Gdiplus::StringFormat centered;
        centered.SetAlignment(Gdiplus::StringAlignmentCenter);
        centered.SetLineAlignment(Gdiplus::StringAlignmentCenter);
        centered.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        Gdiplus::StringFormat left;

        auto drawIcon = [&](float centerX) {
            const float centerY = m.headerHeight * 0.5f;
            const float icon = m.iconSize;
            Gdiplus::PointF triangle[3] = {
                Gdiplus::PointF(centerX, centerY - icon * 0.43f),
                Gdiplus::PointF(centerX - icon * 0.46f, centerY + icon * 0.37f),
                Gdiplus::PointF(centerX + icon * 0.46f, centerY + icon * 0.37f),
            };
            Gdiplus::Pen outline(Gdiplus::Color(255, 255, 255, 255), std::max(1.5f, icon * 0.065f));
            outline.SetLineJoin(Gdiplus::LineJoinRound);
            graphics.DrawPolygon(&outline, triangle, 3);
            Gdiplus::Font mark(&uiFamily, icon * 0.55f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush markBrush(Gdiplus::Color(static_cast<BYTE>(std::lround(255.0f * pulseAlpha_)), 255, 255, 255));
            const Gdiplus::RectF markRect(centerX - icon * 0.25f, centerY - icon * 0.22f, icon * 0.5f, icon * 0.68f);
            const std::wstring markText = L"!";
            graphics.DrawString(markText.c_str(), static_cast<INT>(markText.size()), &mark, markRect, &centered, &markBrush);
        };
        drawIcon(m.padX + m.iconSize * 0.5f);
        drawIcon(static_cast<float>(width) - m.padX - m.iconSize * 0.5f);

        const float titleLeft = m.padX * 2.0f + m.iconSize;
        const float titleWidth = std::max(1.0f, width - titleLeft * 2.0f);
        const Gdiplus::RectF titleRect(titleLeft, 0.0f, titleWidth, m.headerHeight);
        Gdiplus::SolidBrush titleBrush(Gdiplus::Color(255, 255, 255, 255));
        float titleSize = m.titleFont;
        for (; titleSize >= 8.0f; titleSize -= 1.0f) {
            Gdiplus::Font title(&uiFamily, titleSize, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::RectF measured;
            graphics.MeasureString(view_.title.c_str(), static_cast<INT>(view_.title.size()), &title, titleRect, &centered, &measured);
            if (measured.Width <= titleWidth || titleSize <= 8.0f) {
                graphics.DrawString(view_.title.c_str(), static_cast<INT>(view_.title.size()), &title, titleRect, &centered, &titleBrush);
                break;
            }
        }

        const wchar_t* bodyFamilyName = HasCjk(view_) ? L"Yu Gothic UI" : L"Segoe UI";
        Gdiplus::FontFamily bodyFamily(bodyFamilyName);
        Gdiplus::Font bodyFont(&bodyFamily, m.bodyFont, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::StringFormat measureFormat(Gdiplus::StringFormat::GenericTypographic());
        measureFormat.SetFormatFlags(static_cast<INT>(Gdiplus::StringFormatFlagsNoWrap | Gdiplus::StringFormatFlagsMeasureTrailingSpaces));
        const float textLeft = m.padX;
        const float textWidth = std::max(1.0f, width - m.padX * 2.0f);
        const float textTop = m.headerHeight + m.bodyTopPad;

        const std::wstring joined = JoinRuns(view_.runs);
        bool hasText = false;
        for (wchar_t ch : joined) {
            if (!std::iswspace(ch)) {
                hasText = true;
                break;
            }
        }
        if (!hasText) {
            Gdiplus::Font normal(&bodyFamily, m.bodyFont, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush textBrush(Gdiplus::Color(255, 255, 255, 255));
            const std::wstring placeholderText = L"Emergency warning in effect";
            const Gdiplus::RectF placeholder(textLeft, textTop, textWidth, m.statementRows * m.lineHeight);
            left.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            left.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            graphics.DrawString(placeholderText.c_str(), static_cast<INT>(placeholderText.size()), &normal, placeholder, &left, &textBrush);
        } else {
            std::vector<StyledLine> lines(1);
            bool truncated = false;
            float currentWidth = 0.0f;
            auto charWidth = [&](wchar_t ch) {
                const std::wstring glyph(1, ch);
                Gdiplus::RectF bounds;
                graphics.MeasureString(glyph.c_str(), static_cast<INT>(glyph.size()), &bodyFont, Gdiplus::PointF(0.0f, 0.0f), &measureFormat, &bounds);
                return bounds.Width;
            };
            for (const EwbsRun& run : view_.runs) {
                for (wchar_t source : run.text) {
                    if (source == L'\r') continue;
                    if (source == L'\n') {
                        if (lines.size() >= 3) {
                            truncated = true;
                            break;
                        }
                        lines.emplace_back();
                        currentWidth = 0.0f;
                        continue;
                    }
                    wchar_t ch = source == L'\t' ? L' ' : source;
                    const float cw = charWidth(ch);
                    if (currentWidth + cw > textWidth && !lines.back().empty()) {
                        if (lines.size() >= 3) {
                            truncated = true;
                            break;
                        }
                        lines.emplace_back();
                        currentWidth = 0.0f;
                        if (ch == L' ') continue;
                    }
                    lines.back().push_back({ch, run.fg, run.bg, cw});
                    currentWidth += cw;
                }
                if (truncated) break;
            }
            if (truncated && !lines.empty()) {
                if (!lines.back().empty()) lines.back().pop_back();
                lines.back().push_back({L'\u2026', -1, -1, charWidth(L'\u2026')});
            }

            for (std::size_t lineIndex = 0; lineIndex < lines.size() && lineIndex < 3; ++lineIndex) {
                const StyledLine& line = lines[lineIndex];
                const float y = textTop + static_cast<float>(lineIndex) * m.lineHeight;
                float x = textLeft;
                std::size_t i = 0;
                while (i < line.size()) {
                    const int fg = line[i].fg;
                    const int bg = line[i].bg;
                    std::wstring segment;
                    float segmentWidth = 0.0f;
                    while (i < line.size() && line[i].fg == fg && line[i].bg == bg) {
                        segment.push_back(line[i].ch);
                        segmentWidth += line[i].width;
                        ++i;
                    }
                    const std::uint32_t bgArgb = EwbsClutArgb(bg);
                    if ((bgArgb >> 24) != 0) {
                        Gdiplus::SolidBrush bgBrush{Gdiplus::Color(bgArgb)};
                        graphics.FillRectangle(&bgBrush, Gdiplus::RectF(x, y, segmentWidth, m.lineHeight));
                    }
                    const std::uint32_t fgArgb = EwbsTextColorArgb(fg, bg);
                    const Gdiplus::Color fgColor(fgArgb);
                    Gdiplus::SolidBrush fgBrush(fgColor);
                    graphics.DrawString(segment.c_str(), static_cast<INT>(segment.size()), &bodyFont,
                        Gdiplus::PointF(x, y), &measureFormat, &fgBrush);
                    x += segmentWidth;
                }
            }
        }

        if (!view_.codes.empty() && m.codesHeight > 0.0f) {
            Gdiplus::Font codesFont(&uiFamily, m.codesFont, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush codesBrush(Gdiplus::Color(255, 230, 230, 230));
            Gdiplus::StringFormat codesFormat(Gdiplus::StringFormat::GenericTypographic());
            codesFormat.SetFormatFlags(static_cast<INT>(Gdiplus::StringFormatFlagsNoWrap));
            codesFormat.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
            const float codesTop = static_cast<float>(height) - m.codesHeight + std::max(1.0f, m.codesFont * 0.12f);
            const Gdiplus::RectF codesRect(m.padX, codesTop, textWidth, m.codesHeight);
            graphics.DrawString(view_.codes.c_str(), static_cast<INT>(view_.codes.size()), &codesFont, codesRect, &codesFormat, &codesBrush);
        }
        }
    }

    POINT destination = {bandRect_.left, bandRect_.top};
    SIZE size = {width, height};
    POINT source = {0, 0};
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    const BOOL updated = UpdateLayeredWindow(hwnd_, nullptr, &destination, &size, memory, &source, 0, &blend, ULW_ALPHA);
    lastUpdateSucceeded_ = updated != FALSE;
    lastUpdateError_ = updated ? 0 : GetLastError();
    SelectObject(memory, oldBitmap);
    DeleteDC(memory);
    DeleteObject(bitmap);
    dirty_ = false;
}

void DrawQuietStrip(Gdiplus::Graphics& graphics, const BandView& view, const QuietStripLayout& layout,
                    int width, int height) {
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    Gdiplus::SolidBrush strip(Gdiplus::Color(kBackgroundOpacity, 0x8B, 0, 0));
    graphics.FillRectangle(&strip, Gdiplus::RectF(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)));
    const wchar_t* familyName = HasCjk(view) ? L"Yu Gothic UI" : L"Segoe UI";
    Gdiplus::FontFamily family(familyName);
    Gdiplus::Font font(&family, layout.fontPixels, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    // Same typographic metrics as BuildQuietStripLayout: no side margins, no automatic trimming.
    Gdiplus::StringFormat format(Gdiplus::StringFormat::GenericTypographic());
    format.SetAlignment(Gdiplus::StringAlignmentNear);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    format.SetFormatFlags(static_cast<INT>(Gdiplus::StringFormatFlagsNoWrap |
                                           Gdiplus::StringFormatFlagsMeasureTrailingSpaces));
    format.SetTrimming(Gdiplus::StringTrimmingNone);
    Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
    const float lineWidth = std::max(1.0f, static_cast<float>(width) - layout.padX * 2.0f);
    for (std::size_t i = 0; i < layout.lines.size(); ++i) {
        const std::wstring& line = layout.lines[i];
        const float y = layout.padY + static_cast<float>(i) * layout.lineHeight;
        const Gdiplus::RectF lineRect(layout.padX, y, lineWidth, layout.lineHeight);
        graphics.DrawString(line.c_str(), static_cast<INT>(line.size()), &font, lineRect, &format, &white);
    }
}

}
