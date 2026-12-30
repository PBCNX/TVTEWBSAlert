// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV (AribCaption.java), Copyright (c) 2026 jpdcs, MIT License. See NOTICE.
// Came through TVTCaptionDTVph (CaptionDecoder), Copyright (c) 2026 PBCNX, GPL-2.0-or-later. See NOTICE.
// Latin special-character table from TVCaptionMod2 by xtne6f; see NOTICE.
#include "CaptionDecoder.h"

#include <algorithm>

namespace tvtc {
namespace {

constexpr std::uint32_t kMaxLanguage = 8;
constexpr std::uint16_t kReplacement = 0xFFFD;

std::uint16_t CrcStep(std::uint16_t crc, std::uint8_t value) {
    crc ^= static_cast<std::uint16_t>(value) << 8;
    for (int bit = 0; bit < 8; ++bit) {
        crc = (crc & 0x8000) != 0 ? static_cast<std::uint16_t>((crc << 1) ^ 0x1021) : static_cast<std::uint16_t>(crc << 1);
    }
    return crc;
}

bool IsLatinLanguage(const std::string& code) {
    return code == "eng" || code == "tgl" || code == "fil" || code == "por" || code == "spa";
}

bool HasUtf8ControlLead(const std::uint8_t* data, std::size_t size) {
    const std::size_t limit = std::min<std::size_t>(size, 9);
    for (std::size_t i = 0; i + 1 < limit; ++i) {
        if (data[i] == 0xC2 && data[i + 1] >= 0x80 && data[i + 1] <= 0x9F) return true;
    }
    return false;
}

bool LooksLikeUtf8Latin(const std::uint8_t* data, std::size_t size) {
    for (std::size_t i = 0; i + 1 < size; ++i) {
        if (data[i] >= 0xC2 && data[i] <= 0xDF && data[i + 1] >= 0x80 && data[i + 1] <= 0xBF) return true;
    }
    return false;
}

bool InRange(std::uint32_t value, std::uint32_t first, std::uint32_t last) {
    return value >= first && value <= last;
}

bool IsInPhSet(std::uint32_t value) {
    if (value == 0x20 || InRange(value, 0x21, 0x7E)) return true;
    switch (value) {
    case 0x00A2: case 0x00A3: case 0x00A4: case 0x00A5: case 0x00A7:
    case 0x00A9: case 0x00AB: case 0x00AE: case 0x00B0: case 0x00B1:
    case 0x00B5: case 0x00B6: case 0x00B7: case 0x00BB: case 0x00BC:
    case 0x00BD: case 0x00BE: case 0x00D1: case 0x00D7: case 0x00F1:
    case 0x00F7: case 0x2018: case 0x2019: case 0x201C: case 0x201D:
    case 0x203C: case 0x2047: case 0x2048: case 0x2049: case 0x2103:
    case 0x2109: case 0x2116: case 0x2121: case 0x2122: case 0x25B2:
    case 0x25B3: case 0x25BC: case 0x25BD: case 0x260E: case 0x260F:
    case 0x2639: case 0x263A: case 0x263B:
        return true;
    default:
        break;
    }
    if (InRange(value, 0x20A0, 0x20BA) || InRange(value, 0x2150, 0x215E) ||
        InRange(value, 0x2160, 0x216B) || InRange(value, 0x2170, 0x217B) ||
        InRange(value, 0x2190, 0x2199) || InRange(value, 0x21D0, 0x21D9) ||
        InRange(value, 0x2600, 0x2606) || InRange(value, 0x2610, 0x2614) ||
        InRange(value, 0x261C, 0x261F) || InRange(value, 0x2660, 0x2667) ||
        InRange(value, 0x2669, 0x266F) || InRange(value, 0x26C4, 0x26C8)) {
        return true;
    }
    return false;
}

void AppendCodePoint(std::wstring& out, std::uint32_t cp) {
    if (cp <= 0xFFFF) {
        out.push_back(static_cast<wchar_t>(cp));
    } else if (cp <= 0x10FFFF) {
        cp -= 0x10000;
        out.push_back(static_cast<wchar_t>(0xD800 + (cp >> 10)));
        out.push_back(static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)));
    }
}

std::wstring DecodeUtf8(const std::uint8_t* data, std::size_t size) {
    std::wstring out;
    std::size_t i = 0;
    while (i < size) {
        const std::uint8_t first = data[i];
        if (first < 0x80) {
            AppendCodePoint(out, first);
            ++i;
            continue;
        }
        int extra = 0;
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
            AppendCodePoint(out, kReplacement);
            ++i;
            continue;
        }
        if (i + extra >= size) {
            AppendCodePoint(out, kReplacement);
            break;
        }
        bool valid = true;
        for (int n = 1; n <= extra; ++n) {
            const std::uint8_t next = data[i + n];
            if ((next & 0xC0) != 0x80) {
                valid = false;
                break;
            }
            cp = (cp << 6) | (next & 0x3F);
        }
        if (!valid || cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            AppendCodePoint(out, kReplacement);
            ++i;
            continue;
        }
        AppendCodePoint(out, cp);
        i += static_cast<std::size_t>(extra) + 1;
    }
    return out;
}

void AppendNewLine(std::wstring& out) {
    if (!out.empty() && out.back() != L'\n') out.push_back(L'\n');
}

void SkipUtf8Controls(const std::wstring& input, std::wstring& out, DecodeSignals& signals) {
    std::size_t i = 0;
    while (i < input.size()) {
        const wchar_t ch = input[i++];
        if (ch == L'\n') {
            AppendNewLine(out);
        } else if (ch == 0x9B) {
            while (i < input.size()) {
                const wchar_t finalByte = input[i++];
                if (finalByte >= 0x40 && finalByte <= 0x7E) break;
            }
        } else if (ch == kReplacement) {
            out.push_back(ch);
            signals.unmapped = true;
        } else if (ch < 0x20 || (ch >= 0x7F && ch <= 0x9F)) {
            continue;
        } else {
            out.push_back(ch);
            if (!IsInPhSet(ch)) signals.outsidePhSet = true;
        }
    }
}

int C1ParameterEnd(int c, const std::uint8_t* data, std::size_t size, std::size_t p) {
    switch (c) {
    case 0x8B:
    case 0x91:
    case 0x92:
    case 0x93:
    case 0x94:
    case 0x97:
    case 0x98:
        return static_cast<int>(std::min(p + 1, size));
    case 0x90:
        if (p < size) ++p;
        if (p < size && data[p] == 0x20) ++p;
        return static_cast<int>(p);
    case 0x9B:
        while (p < size) {
            const std::uint8_t value = data[p++];
            if (value >= 0x40 && value <= 0x7E) break;
        }
        return static_cast<int>(p);
    case 0x9D: {
        const std::size_t start = p;
        while (p < size) {
            const std::uint8_t value = data[p];
            if (value == ';' || (value >= '0' && value <= '9')) {
                ++p;
            } else {
                break;
            }
        }
        if (p < size && data[p] == 0x20) ++p;
        if (p == start && p < size) ++p;
        return static_cast<int>(p);
    }
    case 0x95:
        while (p + 1 < size && !(data[p] == 0x95 && data[p + 1] == 0x4F)) ++p;
        if (p + 1 < size) p += 2;
        return static_cast<int>(p);
    default:
        return static_cast<int>(p);
    }
}

std::uint16_t LatinExtension(std::uint8_t code) {
    const int index = (code & 0x7F) - 0x21;
    if (index < 0 || index >= 94) return 0;
    static constexpr std::uint16_t special[31] = {
        0x00A1, 0x00A2, 0x00A3, 0x20AC, 0x00A5, 0x0160, 0x00A7, 0x0161,
        0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00FF, 0x00AE, 0x00AF, 0x00B0,
        0x00B1, 0x00B2, 0x00B3, 0x017D, 0x03BC, 0x00B6, 0x00B7, 0x017E,
        0x00B9, 0x00BA, 0x00BB, 0x0152, 0x0153, 0x0178, 0x00BF,
    };
    if (index < 31) return special[index];
    return static_cast<std::uint16_t>(0x00A1 + index);
}

std::uint16_t LatinSpecial(std::uint8_t code) {
    const int index = (code & 0x7F) - 0x21;
    switch (index) {
    case 0: return 0x266A;
    case 15: return 0x00A4;
    case 16: return 0x00A6;
    case 17: return 0x00A8;
    case 18: return 0x00B4;
    case 19: return 0x00B8;
    case 20: return 0x00BC;
    case 21: return 0x00BD;
    case 22: return 0x00BE;
    case 31: return 0x2026;
    case 32: return 0x2588;
    case 33: return 0x2018;
    case 34: return 0x2019;
    case 35: return 0x201C;
    case 36: return 0x201D;
    case 37: return 0x2022;
    case 38: return 0x2122;
    case 39: return 0x215B;
    case 40: return 0x215C;
    case 41: return 0x215D;
    case 42: return 0x215E;
    default: return 0;
    }
}

enum class GraphicSet {
    Ascii,
    LatinExtension,
    LatinSpecial,
    Unsupported,
};

struct GraphicState {
    GraphicSet sets[4] = {GraphicSet::Ascii, GraphicSet::Ascii, GraphicSet::LatinExtension, GraphicSet::LatinSpecial};
    int gl = 0;
    int gr = 2;
    int singleShift = -1;
};

GraphicSet DesignatedSet(std::uint8_t finalByte) {
    switch (finalByte) {
    case 'J': return GraphicSet::Ascii;
    case 'K': return GraphicSet::LatinExtension;
    case 'L': return GraphicSet::LatinSpecial;
    default: return GraphicSet::Unsupported;
    }
}

bool AppendGraphic(std::wstring& out, GraphicSet set, std::uint8_t code, DecodeSignals& signals) {
    auto unmapped = [&]() {
        out.push_back(static_cast<wchar_t>(kReplacement));
        signals.unmapped = true;
        return true;
    };
    const int index = (code & 0x7F) - 0x21;
    if (index < 0 || index >= 94) return unmapped();
    std::uint16_t ch = 0;
    switch (set) {
    case GraphicSet::Ascii:
        ch = static_cast<std::uint16_t>(index + 0x21);
        break;
    case GraphicSet::LatinExtension:
        ch = LatinExtension(code);
        break;
    case GraphicSet::LatinSpecial:
        ch = LatinSpecial(code);
        break;
    case GraphicSet::Unsupported:
        return unmapped();
    }
    if (ch == 0) return unmapped();
    out.push_back(static_cast<wchar_t>(ch));
    if (!IsInPhSet(ch)) signals.outsidePhSet = true;
    return true;
}

std::wstring DecodeLatin(const std::uint8_t* data, std::size_t size, DecodeSignals& signals) {
    std::wstring current;
    std::wstring previous;
    GraphicState state;
    std::size_t p = 0;
    while (p < size) {
        const std::uint8_t value = data[p++];
        if (value == 0x1B) {
            if (p >= size) break;
            const std::uint8_t first = data[p];
            if (first == 0x6E) {
                state.gl = 2;
                ++p;
                continue;
            }
            if (first == 0x6F) {
                state.gl = 3;
                ++p;
                continue;
            }
            if (first == 0x7E) {
                state.gr = 1;
                ++p;
                continue;
            }
            if (first == 0x7D) {
                state.gr = 2;
                ++p;
                continue;
            }
            if (first == 0x7C) {
                state.gr = 3;
                ++p;
                continue;
            }
            if (first >= 0x28 && first <= 0x2B && p + 1 < size) {
                const int target = first - 0x28;
                const std::uint8_t next = data[p + 1];
                if (next == 0x20) {
                    p = std::min(p + 3, size);
                    continue;
                }
                state.sets[target] = DesignatedSet(next);
                p += 2;
                continue;
            }
            if (first == 0x24) {
                if (p + 1 < size && data[p + 1] != 0x20) state.sets[0] = GraphicSet::Unsupported;
                p = std::min(p + 2, size);
                continue;
            }
            ++p;
            continue;
        }
        if (value <= 0x20) {
            switch (value) {
            case 0x0A:
            case 0x0D:
                AppendNewLine(current);
                break;
            case 0x0C:
                if (!current.empty()) previous = current;
                current.clear();
                break;
            case 0x0E:
                state.gl = 1;
                break;
            case 0x0F:
                state.gl = 0;
                break;
            case 0x16:
                if (p < size) ++p;
                break;
            case 0x1C:
                p = std::min(p + 2, size);
                break;
            case 0x19:
                state.singleShift = 2;
                break;
            case 0x1D:
                state.singleShift = 3;
                break;
            case 0x20:
                current.push_back(L' ');
                break;
            default:
                break;
            }
            continue;
        }
        if (value < 0x7F) {
            const int selected = state.singleShift >= 0 ? state.singleShift : state.gl;
            state.singleShift = -1;
            AppendGraphic(current, state.sets[selected], value, signals);
            continue;
        }
        if (value <= 0xA0) {
            if (value == 0xA0) {
                current.push_back(static_cast<wchar_t>(kReplacement));
                signals.unmapped = true;
            } else {
                p = static_cast<std::size_t>(C1ParameterEnd(value, data, size, p));
            }
            continue;
        }
        const int selected = state.singleShift >= 0 ? state.singleShift : state.gr;
        state.singleShift = -1;
        AppendGraphic(current, state.sets[selected], value, signals);
    }
    return current.empty() ? previous : current;
}

std::wstring Tidy(const std::wstring& value) {
    std::wstring out;
    std::size_t start = 0;
    while (start <= value.size()) {
        const std::size_t end = value.find(L'\n', start);
        const std::size_t stop = end == std::wstring::npos ? value.size() : end;
        std::wstring line;
        bool previousSpace = false;
        for (std::size_t i = start; i < stop; ++i) {
            const wchar_t ch = value[i];
            if (ch < 0x20 || ch == 0x7F || ch == 0x25A1) continue;
            if (ch == L' ') {
                if (previousSpace) continue;
                previousSpace = true;
            } else {
                previousSpace = false;
            }
            line.push_back(ch);
        }
        std::size_t first = 0;
        while (first < line.size() && (line[first] == L' ' || line[first] == 0x3000)) ++first;
        std::size_t last = line.size();
        while (last > first && (line[last - 1] == L' ' || line[last - 1] == 0x3000)) --last;
        if (last > first) {
            if (!out.empty()) out.push_back(L'\n');
            out.append(line, first, last - first);
        }
        if (end == std::wstring::npos) break;
        start = end + 1;
    }
    return out;
}

}

CaptionDecoder::CaptionDecoder() {
    Reset();
}

void CaptionDecoder::Reset() {
    languages_.fill(Language{});
}

bool CaptionDecoder::VerifyCrc16(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr || size < 2) return false;
    std::uint16_t crc = 0;
    for (std::size_t i = 0; i < size; ++i) crc = CrcStep(crc, data[i]);
    return crc == 0;
}

DecodedStatement CaptionDecoder::DecodePes(const std::uint8_t* data, std::size_t size, int languageTag) {
    if (data == nullptr || size < 6 || data[0] != 0 || data[1] != 0 || data[2] != 1) return {};
    std::size_t p = 0;
    if (data[3] == 0xBF) {
        p = 6;
    } else {
        if (size < 9) return {};
        p = 9 + data[8];
    }
    if (p + 3 > size) return {};
    if (data[p] != 0x80) return {};
    if (data[p + 1] != 0xFF) return {};
    p += 3 + (data[p + 2] & 0x0F);
    if (p + 7 > size) return {};
    const int groupId = (data[p] >> 2) & 0x1F;
    const std::size_t groupSize = (static_cast<std::size_t>(data[p + 3]) << 8) | data[p + 4];
    if (p + 5 + groupSize + 2 > size) return {};
    if (!VerifyCrc16(data + p, 5 + groupSize + 2)) return {};
    const std::uint8_t* body = data + p + 5;
    if (groupId == 0) {
        ReadManagement(body, groupSize);
        return {};
    }
    if (languageTag < 1 || languageTag > 8 || groupId != languageTag) return {};
    return DecodeStatement(const_cast<std::uint8_t*>(body), groupSize, languages_[static_cast<std::size_t>(languageTag)]);
}

bool CaptionDecoder::ReadManagement(const std::uint8_t* data, std::size_t size) {
    if (data == nullptr || size < 2) return false;
    std::size_t p = 1 + ((data[0] >> 6) == 2 ? 5 : 0);
    if (p >= size) return false;
    const int count = data[p++];
    for (int i = 0; i < count && p + 1 <= size; ++i) {
        const std::uint8_t header = data[p];
        const int dmf = header & 0x0F;
        if (dmf >= 0x0C && dmf <= 0x0E) {
            ++p;
        }
        if (p + 5 > size) break;
        const int tag = ((header >> 5) & 0x07) + 1;
        std::string code;
        for (int n = 1; n <= 3; ++n) code.push_back(static_cast<char>(data[p + n] & 0x7F));
        const int tcs = (data[p + 4] & 0x0C) >> 2;
        if (tag >= 1 && tag <= 8) {
            Language& language = languages_[static_cast<std::size_t>(tag)];
            language.announced = true;
            language.code = code;
            language.coding = tcs == 1 ? Coding::Utf8 : (tcs == 0 && IsLatinLanguage(code) ? Coding::Latin : Coding::Unsupported);
        }
        p += 5;
    }
    return true;
}

DecodedStatement CaptionDecoder::DecodeStatement(std::uint8_t* data, std::size_t size, const Language& language) {
    if (data == nullptr || size < 4) return {};
    std::size_t p = 1 + (((data[0] >> 6) == 1 || (data[0] >> 6) == 2) ? 5 : 0);
    if (p + 3 > size) return {};
    const std::size_t loop = (static_cast<std::size_t>(data[p]) << 16) | (static_cast<std::size_t>(data[p + 1]) << 8) | data[p + 2];
    p += 3;
    const std::size_t end = std::min(size, p + loop);
    std::wstring current;
    DecodeSignals signals;
    while (p + 5 <= end && data[p] == 0x1F) {
        const std::uint8_t parameter = data[p + 1];
        const std::size_t length = (static_cast<std::size_t>(data[p + 2]) << 16) | (static_cast<std::size_t>(data[p + 3]) << 8) | data[p + 4];
        p += 5;
        const std::size_t limit = std::min(end, p + length);
        if (parameter == 0x20) {
            std::wstring piece;
            if (language.coding == Coding::Utf8 || (!language.announced && HasUtf8ControlLead(data + p, limit - p))) {
                piece = DecodeUtf8Statement(data + p, limit - p, signals);
            } else if (language.coding == Coding::Latin || !language.announced) {
                if (language.announced && language.coding == Coding::Latin && LooksLikeUtf8Latin(data + p, limit - p)) {
                    signals.looksLikeUtf8 = true;
                }
                piece = DecodeLatinStatement(data + p, limit - p, signals);
            }
            if (!piece.empty()) {
                if (!current.empty() && current.back() != L'\n') current.push_back(L'\n');
                current += piece;
            }
        }
        p = limit;
    }
    DecodedStatement result;
    result.statement = true;
    result.supported = language.coding != Coding::Unsupported || !language.announced;
    result.language = language.code;
    result.signals = signals;
    if (!result.supported) return result;
    result.text = Tidy(current);
    return result;
}

std::wstring DecodeUtf8Statement(const std::uint8_t* data, std::size_t size, DecodeSignals& signals) {
    if (data == nullptr || size == 0) return {};
    std::wstring out;
    SkipUtf8Controls(DecodeUtf8(data, size), out, signals);
    return out;
}

std::wstring DecodeLatinStatement(const std::uint8_t* data, std::size_t size, DecodeSignals& signals) {
    if (data == nullptr || size == 0) return {};
    return DecodeLatin(data, size, signals);
}

}
