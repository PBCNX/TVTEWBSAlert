// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#pragma once

#include "EwbsDecoder.h"

#include <cstdint>
#include <vector>

namespace tvtc {

constexpr std::uint64_t kTextSilenceTimeoutMs = 3ULL * 60ULL * 1000ULL;
constexpr std::uint64_t kDescriptorGraceMs = 1000ULL;

struct AlertView {
    bool visible = false;
    bool descriptorActive = false;
    bool textActive = false;
    bool awaitingArea = false;
    bool areaGraceExpired = false;
    std::vector<std::uint16_t> areas;
    std::vector<EwbsRun> runs;
    std::wstring text;
};

class ChimeGate {
public:
    void Reset() { acknowledged_ = false; suppress_ = false; }
    void OnTransportReset(bool newSource);
    void AlertGone() { acknowledged_ = false; suppress_ = false; }
    bool Observe(bool presenting, bool pictureOn);

private:
    bool acknowledged_ = false;
    bool suppress_ = false;
};

class EwbsEngine {
public:
    void Reset();
    void OnDescriptor(bool active, const std::vector<std::uint16_t>& areas);
    void OnMessage(const EwbsMessage& message, std::uint64_t nowMs);
    void Tick(std::uint64_t nowMs);
    AlertView View() const;

private:
    bool descriptorActive_ = false;
    std::vector<std::uint16_t> descriptorAreas_;
    bool textActive_ = false;
    std::vector<std::uint16_t> textAreas_;
    bool awaitingArea_ = false;
    bool areaGraceExpired_ = false;
    std::uint64_t textStartedMs_ = 0;
    std::vector<EwbsRun> runs_;
    std::wstring text_;
    bool managementSeen_ = false;
    std::uint64_t lastManagementMs_ = 0;
};

}
