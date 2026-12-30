// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV-MOD (EwbsRuns.java, EwbsClut.java), Copyright (c) 2026 jpdcs and PBCNX, MIT License. See NOTICE.
#pragma once

#include "CaptionDecoder.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tvtc {

struct EwbsRun {
    std::wstring text;
    int fg = -1;
    int bg = -1;
};

enum class EwbsMessageKind {
    Invalid,
    Management,
    Clear,
    Text,
};

struct EwbsMessage {
    EwbsMessageKind kind = EwbsMessageKind::Invalid;
    std::vector<EwbsRun> runs;
    std::wstring text;
    bool unreadable = false;
    DecodeSignals signals;
};

std::wstring JoinRuns(const std::vector<EwbsRun>& runs);
std::uint32_t EwbsClutArgb(int index);

class EwbsDecoder {
public:
    EwbsDecoder();
    void Reset();
    EwbsMessage DecodePes(const std::uint8_t* data, std::size_t size);

private:
    struct Language {
        bool announced = false;
        int tcs = 0;
        std::string iso;
    };
    void ReadManagement(const std::uint8_t* data, std::size_t size);
    EwbsMessage DecodeStatementBody(const std::uint8_t* body, std::size_t size, int tag);
    std::wstring DecodeRun(const std::uint8_t* data, std::size_t size, int tag, DecodeSignals& signals);

    Language languages_[9];
};

}
