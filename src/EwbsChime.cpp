// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from OpenDTV-MOD (EwbsChime.java), Copyright (c) 2026 jpdcs and PBCNX, MIT License. See NOTICE.
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include "EwbsChime.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>

namespace tvtc {
namespace {

constexpr int kToneHz[] = {1000, 0, 800, 0, 1000};
constexpr int kToneMs[] = {300, 80, 300, 80, 500};
constexpr int kGapMs = 1000;
constexpr int kFadeSamples = kChimeRate / 200;

void AppendTone(std::vector<std::int16_t>& mono, int hz, int ms, double amplitude) {
    const int count = kChimeRate * ms / 1000;
    const double peak = std::clamp(amplitude, 0.0, 1.0) * 32767.0;
    for (int j = 0; j < count; ++j) {
        double value = 0.0;
        if (hz != 0) {
            const double phase = 2.0 * 3.14159265358979323846 * hz * j / kChimeRate;
            value = std::sin(phase) >= 0.0 ? 1.0 : -1.0;
            if (j < kFadeSamples) value *= static_cast<double>(j) / kFadeSamples;
            else if (j > count - kFadeSamples) value *= static_cast<double>(count - j) / kFadeSamples;
        }
        mono.push_back(static_cast<std::int16_t>(std::lround(value * peak)));
    }
}

std::vector<std::int16_t> BuildMono(double amplitude) {
    std::vector<std::int16_t> one;
    for (int i = 0; i < 5; ++i) AppendTone(one, kToneHz[i], kToneMs[i], amplitude);
    std::vector<std::int16_t> twice = one;
    twice.resize(twice.size() + static_cast<std::size_t>(kChimeRate) * kGapMs / 1000, 0);
    twice.insert(twice.end(), one.begin(), one.end());
    return twice;
}

}

ChimeWave BuildChime(double amplitude) {
    ChimeWave wave;
    const std::vector<std::int16_t> mono = BuildMono(amplitude);
    wave.stereo.resize(mono.size() * 2);
    for (std::size_t i = 0; i < mono.size(); ++i) {
        wave.stereo[i * 2] = mono[i];
        wave.stereo[i * 2 + 1] = mono[i];
    }
    return wave;
}

std::vector<std::uint8_t> BuildPcmWav(const ChimeWave& wave) {
    const std::uint32_t dataBytes = static_cast<std::uint32_t>(wave.stereo.size() * sizeof(std::int16_t));
    const std::uint16_t blockAlign = wave.channels * wave.bitsPerSample / 8;
    const std::uint32_t byteRate = wave.sampleRate * blockAlign;
    std::vector<std::uint8_t> wav(44 + dataBytes);
    std::memcpy(wav.data(), "RIFF", 4);
    const std::uint32_t riff = 36 + dataBytes;
    std::memcpy(wav.data() + 4, &riff, 4);
    std::memcpy(wav.data() + 8, "WAVEfmt ", 8);
    const std::uint32_t fmt = 16;
    std::memcpy(wav.data() + 16, &fmt, 4);
    const std::uint16_t pcm = 1;
    std::memcpy(wav.data() + 20, &pcm, 2);
    std::memcpy(wav.data() + 22, &wave.channels, 2);
    std::memcpy(wav.data() + 24, &wave.sampleRate, 4);
    std::memcpy(wav.data() + 28, &byteRate, 4);
    std::memcpy(wav.data() + 32, &blockAlign, 2);
    std::memcpy(wav.data() + 34, &wave.bitsPerSample, 2);
    std::memcpy(wav.data() + 36, "data", 4);
    std::memcpy(wav.data() + 40, &dataBytes, 4);
    if (!wave.stereo.empty()) std::memcpy(wav.data() + 44, wave.stereo.data(), dataBytes);
    return wav;
}

struct ChimePlayer::Impl {
    std::mutex mutex;
    HWAVEOUT device = nullptr;
    WAVEHDR header = {};
    std::vector<std::uint8_t> wav;
    std::size_t wavPosition = 0;
    bool playing = false;

    void Close() {
        if (device != nullptr) {
            waveOutReset(device);
            if ((header.dwFlags & WHDR_PREPARED) != 0) waveOutUnprepareHeader(device, &header, sizeof(header));
            waveOutClose(device);
            device = nullptr;
        }
        header = {};
        wav.clear();
        playing = false;
    }
};

ChimePlayer::ChimePlayer() : impl_(new Impl) {
}

ChimePlayer::~ChimePlayer() {
    Stop();
    delete impl_;
}

bool ChimePlayer::Play(double amplitude) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->Close();
    impl_->wav = BuildPcmWav(BuildChime(amplitude));
    WAVEFORMATEX format = {};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = 2;
    format.nSamplesPerSec = kChimeRate;
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(format.nChannels * format.wBitsPerSample / 8);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (waveOutOpen(&impl_->device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        impl_->device = nullptr;
        impl_->wav.clear();
        return false;
    }
    impl_->header.lpData = reinterpret_cast<LPSTR>(impl_->wav.data());
    impl_->header.dwBufferLength = static_cast<DWORD>(impl_->wav.size());
    if (waveOutPrepareHeader(impl_->device, &impl_->header, sizeof(impl_->header)) != MMSYSERR_NOERROR) {
        impl_->Close();
        return false;
    }
    impl_->playing = waveOutWrite(impl_->device, &impl_->header, sizeof(impl_->header)) == MMSYSERR_NOERROR;
    if (!impl_->playing) impl_->Close();
    return impl_->playing;
}

void ChimePlayer::Stop() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->Close();
}

bool ChimePlayer::IsPlaying() const {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->device != nullptr && (impl_->header.dwFlags & WHDR_DONE) == 0;
}

}
