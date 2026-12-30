// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#include "EwbsTextLayout.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <gdiplus.h>

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <memory>

namespace tvtc {
namespace {

struct MeasureSurface {
    Gdiplus::Bitmap bitmap{1, 1, PixelFormat32bppPARGB};
    Gdiplus::Graphics graphics{&bitmap};
    Gdiplus::StringFormat format{Gdiplus::StringFormat::GenericTypographic()};

    MeasureSurface() {
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        format.SetFormatFlags(static_cast<INT>(Gdiplus::StringFormatFlagsNoWrap |
                                               Gdiplus::StringFormatFlagsMeasureTrailingSpaces));
    }

    float width(const std::wstring& text, const Gdiplus::Font& font) {
        if (text.empty()) return 0.0f;
        Gdiplus::RectF bounds;
        graphics.MeasureString(text.c_str(), static_cast<INT>(text.size()), &font, Gdiplus::PointF(0.0f, 0.0f), &format, &bounds);
        return bounds.Width;
    }
};

std::wstring Ellipsized(std::wstring line, MeasureSurface& surface, const Gdiplus::Font& font, float maxWidth) {
    while (!line.empty() && std::iswspace(line.back())) line.pop_back();
    const std::wstring dots = L"\u2026";
    while (!line.empty() && surface.width(line + dots, font) > maxWidth) line.pop_back();
    return line + dots;
}

std::vector<std::wstring> WrapWords(const std::wstring& words, MeasureSurface& surface, const Gdiplus::Font& font,
                                    float maxWidth) {
    std::vector<std::wstring> tokens;
    std::size_t start = 0;
    while (start < words.size()) {
        while (start < words.size() && words[start] == L' ') ++start;
        if (start >= words.size()) break;
        std::size_t end = words.find(L' ', start);
        if (end == std::wstring::npos) end = words.size();
        tokens.push_back(words.substr(start, end - start));
        start = end;
    }

    std::vector<std::wstring> lines;
    std::wstring current;
    auto finish = [&] {
        if (!current.empty()) {
            lines.push_back(current);
            current.clear();
        }
    };
    for (const std::wstring& token : tokens) {
        const std::wstring candidate = current.empty() ? token : current + L" " + token;
        if (surface.width(candidate, font) <= maxWidth) {
            current = candidate;
            continue;
        }
        finish();
        if (surface.width(token, font) <= maxWidth) {
            current = token;
            continue;
        }
        std::wstring part;
        for (wchar_t ch : token) {
            const std::wstring trial = part + ch;
            if (!part.empty() && surface.width(trial, font) > maxWidth) {
                lines.push_back(part);
                part.assign(1, ch);
            } else {
                part = trial;
            }
        }
        current = part;
    }
    finish();
    return lines;
}

float MeasureFullBandTextSize(int videoWidth, int videoHeight, float& textWidth) {
    const float vw = static_cast<float>(videoWidth);
    const float vh = static_cast<float>(videoHeight);
    const float width = std::round(vw * 0.90f);
    float headerHeight = std::clamp(std::round(vh * 0.065f), 28.0f, 84.0f);
    float padX = std::clamp(headerHeight * 0.30f, 10.0f, 32.0f);
    float bodyFont = std::clamp(vh * 0.042f, 14.0f, 50.0f);
    float lineHeight = std::round(bodyFont * 1.50f);
    float bodyTopPad = std::clamp(bodyFont * 0.35f, 4.0f, 18.0f);
    float bodyBottomPad = std::clamp(bodyFont * 0.22f, 3.0f, 12.0f);
    const float codesFont = std::clamp(std::round(vh * 0.020f), 10.0f, 22.0f);
    const float codesHeight = std::round(codesFont * 1.45f + std::clamp(headerHeight * 0.14f, 5.0f, 14.0f));
    float height = std::round(headerHeight + bodyTopPad + 3.0f * lineHeight + bodyBottomPad + codesHeight);
    const float maxHeight = std::floor(vh * 0.40f);
    if (height > maxHeight && height > 0.0f) {
        const float factor = maxHeight / height;
        headerHeight *= factor;
        padX = std::max(6.0f, padX * factor);
        bodyFont *= factor;
        lineHeight *= factor;
        bodyTopPad *= factor;
        bodyBottomPad *= factor;
        height = maxHeight;
    }
    (void)headerHeight;
    (void)lineHeight;
    (void)bodyTopPad;
    (void)bodyBottomPad;
    textWidth = std::max(1.0f, width - padX * 2.0f);
    return bodyFont;
}

}

QuietStripLayout BuildQuietStripLayout(const std::wstring& title, const std::wstring& compactWords,
                                       int bandWidth, int videoHeight, const wchar_t* familyName) {
    QuietStripLayout out;
    if (bandWidth <= 0) return out;
    const float baseFont = std::round(std::clamp(static_cast<float>(videoHeight) * 0.030f, 14.0f, 32.0f));
    const float minFont = std::max(10.0f, std::round(baseFont * 0.72f));
    const float padX = std::clamp(std::round(static_cast<float>(videoHeight) * 0.020f), 10.0f, 22.0f);
    const float maxWidth = std::max(1.0f, static_cast<float>(bandWidth) - padX * 2.0f);
    Gdiplus::FontFamily family(familyName);
    MeasureSurface surface;
    auto naturalLineHeight = [&](const Gdiplus::Font& font) {
        // Font::GetHeight gives the line cell; one more pixel leaves room for antialiased
        // descender ink that reaches just below the cell (measured on Segoe UI at 21 px).
        return std::ceil(std::max(1.0f, font.GetHeight(&surface.graphics))) + 1.0f;
    };

    const std::wstring combined = compactWords.empty() ? title : title + L"  -  " + compactWords;
    Gdiplus::Font base(&family, baseFont, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    out.fontPixels = baseFont;
    out.padX = padX;
    out.padY = std::max(4.0f, std::round(baseFont * 0.22f));
    out.lineHeight = naturalLineHeight(base);
    if (surface.width(combined, base) <= maxWidth) {
        out.lines.push_back(combined);
        out.height = std::ceil(out.padY * 2.0f + out.lineHeight);
        return out;
    }

    bool accepted = false;
    for (float size = baseFont; size >= minFont - 0.01f; size -= 1.0f) {
        Gdiplus::Font font(&family, size, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        std::vector<std::wstring> words = compactWords.empty() ? std::vector<std::wstring>{}
                                                               : WrapWords(compactWords, surface, font, maxWidth);
        const bool titleFits = surface.width(title, font) <= maxWidth;
        const bool last = size - 1.0f < minFont - 0.01f;
        if ((titleFits && words.size() <= 3) || last) {
            out.fontPixels = size;
            out.lines.push_back(titleFits ? title : Ellipsized(title, surface, font, maxWidth));
            if (!titleFits) out.truncated = true;
            if (words.size() > 3) {
                words.resize(3);
                words.back() = Ellipsized(words.back(), surface, font, maxWidth);
                out.truncated = true;
            }
            for (std::wstring& line : words) out.lines.push_back(std::move(line));
            accepted = true;
            break;
        }
    }
    if (!accepted) out.lines.push_back(title);
    out.padY = std::max(4.0f, std::round(out.fontPixels * 0.22f));
    Gdiplus::Font selectedFont(&family, out.fontPixels, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    out.lineHeight = naturalLineHeight(selectedFont);
    out.height = std::ceil(out.padY * 2.0f + out.lineHeight * static_cast<float>(out.lines.size()));
    return out;
}

FullBandTextFit MeasureFullBandText(const std::vector<EwbsRun>& runs, int videoWidth, int videoHeight,
                                    const wchar_t* familyName) {
    FullBandTextFit out;
    if (videoWidth <= 0 || videoHeight <= 0) return out;
    float textWidth = 1.0f;
    out.bodyFont = MeasureFullBandTextSize(videoWidth, videoHeight, textWidth);
    out.textWidth = textWidth;
    Gdiplus::FontFamily family(familyName);
    Gdiplus::Font font(&family, out.bodyFont, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    MeasureSurface surface;
    auto charWidth = [&](wchar_t ch) { return surface.width(std::wstring(1, ch), font); };
    struct Glyph {
        wchar_t ch;
        float width;
    };
    std::vector<std::vector<Glyph>> lines(1);
    bool truncated = false;
    float currentWidth = 0.0f;
    for (const EwbsRun& run : runs) {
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
            const wchar_t ch = source == L'\t' ? L' ' : source;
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
            lines.back().push_back({ch, cw});
            currentWidth += cw;
        }
        if (truncated) break;
    }
    out.lines = static_cast<int>(lines.size());
    out.truncated = truncated;
    return out;
}

}
