// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV-MOD (EwbsRuns.java, EwbsClut.java), Copyright (c) 2026 jpdcs and PBCNX, MIT License. See NOTICE.
#define NOMINMAX
#include <windows.h>

#include "EwbsDecoder.h"

#include <algorithm>
#include <array>
#include <cwctype>

namespace tvtc {
namespace {

constexpr int kCol = 0x90;
constexpr int kCsi = 0x9B;
constexpr wchar_t kReplacement = 0xFFFD;

bool IsLatinLanguage(const std::string& language) {
    return language == "eng" || language == "tgl" || language == "fil" || language == "spa" || language == "por";
}

std::wstring Trim(const std::wstring& value) {
    std::size_t first = 0;
    while (first < value.size() && std::iswspace(value[first])) ++first;
    std::size_t last = value.size();
    while (last > first && std::iswspace(value[last - 1])) --last;
    return value.substr(first, last - first);
}

bool IsStrictUtf8(const std::uint8_t* data, std::size_t size) {
    if (size == 0) return true;
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        reinterpret_cast<LPCCH>(data), static_cast<int>(size), nullptr, 0);
    return count > 0;
}

std::size_t Utf8SignLength(const std::uint8_t* data, std::size_t size) {
    if (size == 0) return 0;
    const std::uint8_t first = data[0];
    std::size_t extra = 0;
    std::uint32_t cp = 0;
    std::uint32_t minimum = 0;
    if (first >= 0xC2 && first <= 0xDF) {
        extra = 1;
        cp = first & 0x1F;
        minimum = 0x80;
    } else if (first >= 0xE0 && first <= 0xEF) {
        extra = 2;
        cp = first & 0x0F;
        minimum = 0x800;
    } else if (first >= 0xF0 && first <= 0xF4) {
        extra = 3;
        cp = first & 0x07;
        minimum = 0x10000;
    } else {
        return 0;
    }
    if (size < extra + 1) return 0;
    for (std::size_t n = 1; n <= extra; ++n) {
        const std::uint8_t next = data[n];
        if ((next & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (next & 0x3F);
    }
    if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return extra + 1;
}

bool IsJisPairs(const std::uint8_t* data, std::size_t size) {
    if (size < 2 || size % 2 != 0) return false;
    for (std::size_t i = 0; i < size; ++i) {
        if (data[i] < 0x21 || data[i] > 0x7E) return false;
    }
    return true;
}

std::wstring DecodeJisPairs(const std::uint8_t* data, std::size_t size) {
    if (!IsJisPairs(data, size)) return {};
    std::vector<std::uint8_t> euc(size);
    for (std::size_t i = 0; i < size; ++i) euc[i] = static_cast<std::uint8_t>(data[i] + 0x80);
    const int count = MultiByteToWideChar(51932, MB_ERR_INVALID_CHARS,
        reinterpret_cast<LPCCH>(euc.data()), static_cast<int>(euc.size()), nullptr, 0);
    if (count <= 0) return {};
    std::wstring out(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(51932, MB_ERR_INVALID_CHARS,
        reinterpret_cast<LPCCH>(euc.data()), static_cast<int>(euc.size()), out.data(), count);
    return out;
}

std::wstring DecodeArb(const std::uint8_t* data, std::size_t size) {
    const std::wstring jis = DecodeJisPairs(data, size);
    if (!jis.empty()) return jis;
    if (IsStrictUtf8(data, size)) {
        DecodeSignals signals;
        return DecodeUtf8Statement(data, size, signals);
    }
    return std::wstring(1, kReplacement);
}

bool HasLetter(const std::wstring& text) {
    for (wchar_t ch : text) {
        if (std::iswalpha(ch) || std::iswdigit(ch)) return true;
    }
    return false;
}

}

std::wstring JoinRuns(const std::vector<EwbsRun>& runs) {
    std::wstring out;
    for (const EwbsRun& run : runs) out += run.text;
    return out;
}

std::uint32_t EwbsClutArgb(int index) {
    static constexpr std::uint32_t kBase[64] = {
        0xFF000000, 0xFFFF0000, 0xFF00FF00, 0xFFFFFF00, 0xFF0000FF, 0xFFFF00FF, 0xFF00FFFF, 0xFFFFFFFF,
        0x00000000, 0xFFAA0000, 0xFF00AA00, 0xFFAAAA00, 0xFF0000AA, 0xFFAA00AA, 0xFF00AAAA, 0xFFAAAAAA,
        0xFF000055, 0xFF005500, 0xFF005555, 0xFF0055AA, 0xFF0055FF, 0xFF00AA55, 0xFF00AAFF, 0xFF00FF55,
        0xFF00FFAA, 0xFF550000, 0xFF550055, 0xFF5500AA, 0xFF5500FF, 0xFF555500, 0xFF555555, 0xFF5555AA,
        0xFF5555FF, 0xFF55AA00, 0xFF55AA55, 0xFF55AAAA, 0xFF55AAFF, 0xFF55FF00, 0xFF55FF55, 0xFF55FFAA,
        0xFF55FFFF, 0xFFAA0055, 0xFFAA00FF, 0xFFAA5500, 0xFFAA5555, 0xFFAA55AA, 0xFFAA55FF, 0xFFAAAA55,
        0xFFAAAAFF, 0xFFAAFF00, 0xFFAAFF55, 0xFFAAFFAA, 0xFFAAFFFF, 0xFFFF0055, 0xFFFF00AA, 0xFFFF5500,
        0xFFFF5555, 0xFFFF55AA, 0xFFFF55FF, 0xFFFFAA00, 0xFFFFAA55, 0xFFFFAAAA, 0xFFFFAAFF, 0xFFFFFF55,
    };
    if (index < 0 || index >= 128) return 0;
    if (index < 64) return kBase[index];
    const std::uint32_t base = kBase[index - 64];
    if ((base >> 24) == 0) return 0;
    return 0x80000000U | (base & 0x00FFFFFFU);
}

EwbsDecoder::EwbsDecoder() {
    Reset();
}

void EwbsDecoder::Reset() {
    for (Language& language : languages_) language = {};
}

void EwbsDecoder::ReadManagement(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr || size < 2) return;
    std::size_t p = 1 + ((data[0] >> 6) == 2 ? 5 : 0);
    if (p >= size) return;
    const int count = data[p++];
    for (int i = 0; i < count && p + 1 <= size; ++i) {
        const std::uint8_t header = data[p];
        const int dmf = header & 0x0F;
        if (dmf >= 0x0C && dmf <= 0x0E) ++p;
        if (p + 5 > size) break;
        const int tag = ((header >> 5) & 0x07) + 1;
        std::string iso;
        for (int n = 1; n <= 3; ++n) iso.push_back(static_cast<char>(data[p + n] & 0x7F));
        const int tcs = (data[p + 4] & 0x0C) >> 2;
        if (tag >= 1 && tag <= 8) {
            languages_[static_cast<std::size_t>(tag)].announced = true;
            languages_[static_cast<std::size_t>(tag)].tcs = tcs;
            languages_[static_cast<std::size_t>(tag)].iso = iso;
        }
        p += 5;
    }
}

std::wstring EwbsDecoder::DecodeRun(const std::uint8_t* data, std::size_t size, int tag, DecodeSignals& signals) {
    if (data == nullptr || size == 0) return {};
    const Language& language = languages_[static_cast<std::size_t>(std::clamp(tag, 0, 8))];
    if (language.announced) {
        if (language.tcs == 1) return DecodeUtf8Statement(data, size, signals);
        if (IsLatinLanguage(language.iso)) return DecodeLatinStatement(data, size, signals);
        return DecodeArb(data, size);
    }
    // No management declaration for this tag. A UTF-8 body is accepted only
    // when its bytes are strictly valid; otherwise try JIS pairs, then Latin.
    if (IsStrictUtf8(data, size)) return DecodeUtf8Statement(data, size, signals);
    if (IsJisPairs(data, size)) {
        const std::wstring jis = DecodeJisPairs(data, size);
        if (!jis.empty()) return jis;
    }
    return DecodeLatinStatement(data, size, signals);
}

EwbsMessage EwbsDecoder::DecodeStatementBody(const std::uint8_t* body, std::size_t size, int tag) {
    EwbsMessage message;
    if (body == nullptr || size < 4) return message;
    std::size_t p = 1 + (((body[0] >> 6) == 1 || (body[0] >> 6) == 2) ? 5 : 0);
    if (p + 3 > size) return message;
    const std::size_t loop = (static_cast<std::size_t>(body[p]) << 16) |
        (static_cast<std::size_t>(body[p + 1]) << 8) | body[p + 2];
    p += 3;
    const std::size_t loopEnd = std::min(size, p + loop);
    bool bodySeen = false;
    bool drawing = false;
    int fg = -1;
    int bg = -1;
    int palette = 0;
    std::vector<std::uint8_t> run;
    bool runHasBytes = false;

    auto flush = [&]() {
        if (run.empty()) return;
        EwbsRun out;
        out.fg = fg;
        out.bg = bg;
        out.text = DecodeRun(run.data(), run.size(), tag, message.signals);
        run.clear();
        runHasBytes = false;
        if (!out.text.empty()) message.runs.push_back(std::move(out));
    };

    while (p + 5 <= loopEnd && body[p] == 0x1F) {
        const std::uint8_t parameter = body[p + 1];
        const std::size_t length = (static_cast<std::size_t>(body[p + 2]) << 16) |
            (static_cast<std::size_t>(body[p + 3]) << 8) | body[p + 4];
        p += 5;
        const std::size_t limit = std::min(loopEnd, p + length);
        if (parameter == 0x20) {
            bodySeen = true;
            const std::size_t end = limit;
            const Language& language = languages_[static_cast<std::size_t>(std::clamp(tag, 0, 8))];
            const bool utf8Text = language.announced ? language.tcs == 1 : IsStrictUtf8(body + p, end - p);
            std::size_t i = p;
            while (i < end) {
                int code = -1;
                const int c = body[i];
                if (c == 0xC2 && i + 1 < end && body[i + 1] >= 0x80 && body[i + 1] <= 0x9F) {
                    code = body[i + 1];
                    i += 2;
                }
                if (code < 0 && utf8Text) {
                    const std::size_t sign = Utf8SignLength(body + i, end - i);
                    if (sign != 0) {
                        run.insert(run.end(), body + i, body + i + sign);
                        runHasBytes = true;
                        i += sign;
                        continue;
                    }
                }
                if (code < 0 && c >= 0x80 && c <= 0x9F) {
                    code = c;
                    ++i;
                }
                // C1 0x80..0x87 choose black/red/.../white foreground from the current palette.
                if (code >= 0x80 && code <= 0x87) {
                    fg = (palette << 4) | (code & 0x0F);
                    continue;
                }
                if (code == kCsi) {
                    while (i < end) {
                        const int last = body[i++];
                        if (last >= 0x40 && last <= 0x7E) break;
                    }
                    continue;
                }
                if (code == kCol) {
                    if (i < end) {
                        const int param = body[i++] & 0xFF;
                        if (param == 0x20) {
                            // Two-byte palette control: COL SP 0x4P selects palette P (ARIB STD-B24).
                            if (i < end) {
                                const int next = body[i++] & 0xFF;
                                if ((next & 0xF0) == 0x40) palette = next & 0x0F;
                            }
                        } else {
                            // One-byte COL: 0x4X foreground, 0x5X background in the current palette.
                            // 0x6X/0x7X are the half-colour roles; the band draws the main fg/bg only.
                            const int index = (palette << 4) | (param & 0x0F);
                            if ((param & 0x70) == 0x40) fg = index;
                            else if ((param & 0x70) == 0x50) bg = index;
                        }
                    }
                    continue;
                }
                if (code >= 0) continue;
                if (c == 0x1B) {
                    if (i + 1 < end) {
                        const int first = body[i + 1];
                        const std::size_t count = (first == 0x24 || (first >= 0x28 && first <= 0x2B)) ? 3 : 2;
                        i += std::min(count, end - i);
                    } else {
                        ++i;
                    }
                    continue;
                }
                if (c == 0x1D) {
                    drawing = true;
                    ++i;
                    continue;
                }
                if (c == 0x1C) {
                    run.clear();
                    runHasBytes = false;
                    i += std::min<std::size_t>(3, end - i);
                    continue;
                }
                if (c == 0x0D || c == 0x0A) {
                    flush();
                    ++i;
                    continue;
                }
                if (c < 0x20) {
                    ++i;
                    continue;
                }
                run.push_back(static_cast<std::uint8_t>(c));
                runHasBytes = true;
                ++i;
            }
            flush();
        }
        p = limit;
    }
    (void)drawing;
    message.kind = bodySeen ? EwbsMessageKind::Text : EwbsMessageKind::Management;
    message.text = Trim(JoinRuns(message.runs));
    if (bodySeen && message.text.empty()) {
        if (runHasBytes || !message.runs.empty()) {
            message.unreadable = true;
            message.kind = EwbsMessageKind::Text;
        } else {
            message.runs.clear();
            message.kind = EwbsMessageKind::Clear;
        }
    }
    return message;
}

EwbsMessage EwbsDecoder::DecodePes(const std::uint8_t* data, std::size_t size) {
    EwbsMessage result;
    if (data == nullptr || size < 10 || data[0] != 0 || data[1] != 0 || data[2] != 1 || data[3] != 0xBF) return result;
    std::size_t p = 6;
    if (data[p] != 0x81 || data[p + 1] != 0xFF) return result;
    p += 3 + (data[p + 2] & 0x0F);
    if (p + 5 > size) return result;
    const int groupId = data[p] >> 2;
    // STD-B24 data_group: group id, two link bytes, then a two-byte length.
    const std::size_t groupSize = (static_cast<std::size_t>(data[p + 3]) << 8) | data[p + 4];
    const std::size_t groupEnd = p + 5 + groupSize;
    if (groupSize == 0 || groupEnd + 2 > size) return result;
    const std::uint8_t* body = data + p + 5;
    const int shortGroup = groupId & 0x1F;
    if (shortGroup == 0) {
        ReadManagement(body, groupSize);
        result.kind = EwbsMessageKind::Management;
        return result;
    }
    if (shortGroup < 1 || shortGroup > 8) return result;
    return DecodeStatementBody(body, groupSize, shortGroup);
}

}
