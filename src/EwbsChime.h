// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV-MOD (EwbsChime.java), Copyright (c) 2026 jpdcs and PBCNX, MIT License. See NOTICE.
#pragma once

#include <cstdint>
#include <vector>

namespace tvtc {

constexpr std::uint32_t kChimeRate = 44100;
constexpr double kChimeAmplitude = 0.28;

struct ChimeWave {
    std::vector<std::int16_t> stereo;
    std::uint32_t sampleRate = kChimeRate;
    std::uint16_t channels = 2;
    std::uint16_t bitsPerSample = 16;
};

ChimeWave BuildChime(double amplitude = kChimeAmplitude);
std::vector<std::uint8_t> BuildPcmWav(const ChimeWave& wave);

class ChimePlayer {
public:
    ChimePlayer();
    ~ChimePlayer();
    ChimePlayer(const ChimePlayer&) = delete;
    ChimePlayer& operator=(const ChimePlayer&) = delete;

    bool Play(double amplitude = kChimeAmplitude);
    void Stop();
    bool IsPlaying() const;

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

}
