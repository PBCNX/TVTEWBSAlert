// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV (AribCaption.java), Copyright (c) 2026 jpdcs, MIT License. See NOTICE.
// Came through TVTCaptionDTVph (CaptionDecoder), Copyright (c) 2026 PBCNX, GPL-2.0-or-later. See NOTICE.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace tvtc {

struct DecodeSignals {
    bool outsidePhSet = false;
    bool unmapped = false;
    bool looksLikeUtf8 = false;
};

struct DecodedStatement {
    bool statement = false;
    bool supported = false;
    std::wstring text;
    std::string language;
    DecodeSignals signals;
};

class CaptionDecoder {
public:
    CaptionDecoder();

    void Reset();
    DecodedStatement DecodePes(const std::uint8_t* data, std::size_t size, int languageTag = 1);

    static bool VerifyCrc16(const std::uint8_t* data, std::size_t size);

private:
    enum class Coding {
        Latin,
        Utf8,
        Unsupported,
    };

    struct Language {
        Coding coding = Coding::Latin;
        bool announced = false;
        std::string code;
    };

    bool ReadManagement(const std::uint8_t* data, std::size_t size);
    DecodedStatement DecodeStatement(std::uint8_t* data, std::size_t size, const Language& language);

    std::array<Language, 9> languages_;
};

std::wstring DecodeUtf8Statement(const std::uint8_t* data, std::size_t size, DecodeSignals& signals);
std::wstring DecodeLatinStatement(const std::uint8_t* data, std::size_t size, DecodeSignals& signals);

}
