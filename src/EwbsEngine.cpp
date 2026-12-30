// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#include "EwbsEngine.h"

#include <algorithm>

namespace tvtc {

namespace {

std::vector<std::uint16_t> UniqueAreas(const std::vector<std::uint16_t>& areas) {
    std::vector<std::uint16_t> out;
    for (std::uint16_t code : areas) {
        const std::uint16_t masked = code & 0x0FFF;
        if (std::find(out.begin(), out.end(), masked) == out.end()) out.push_back(masked);
    }
    return out;
}

}

void ChimeGate::OnTransportReset(bool newSource) {
    if (newSource) {
        acknowledged_ = false;
        suppress_ = false;
        return;
    }
    if (acknowledged_) suppress_ = true;
    acknowledged_ = false;
}

bool ChimeGate::Observe(bool presenting, bool pictureOn) {
    if (!presenting) {
        acknowledged_ = false;
        return false;
    }
    if (suppress_) {
        acknowledged_ = true;
        return false;
    }
    if (pictureOn && !acknowledged_) {
        acknowledged_ = true;
        return true;
    }
    return false;
}

void EwbsEngine::Reset() {
    descriptorActive_ = false;
    descriptorAreas_.clear();
    textActive_ = false;
    textAreas_.clear();
    awaitingArea_ = false;
    areaGraceExpired_ = false;
    textStartedMs_ = 0;
    runs_.clear();
    text_.clear();
    managementSeen_ = false;
    lastManagementMs_ = 0;
}

void EwbsEngine::OnDescriptor(bool active, const std::vector<std::uint16_t>& areas) {
    descriptorActive_ = active;
    descriptorAreas_ = active ? UniqueAreas(areas) : std::vector<std::uint16_t>{};
    if (active && textActive_) {
        // Current descriptor areas govern the words while they are present (including additions).
        textAreas_ = descriptorAreas_;
        awaitingArea_ = false;
    }
}

void EwbsEngine::OnMessage(const EwbsMessage& message, std::uint64_t nowMs) {
    if (message.kind == EwbsMessageKind::Invalid) return;
    if (message.kind == EwbsMessageKind::Management) {
        managementSeen_ = true;
        lastManagementMs_ = nowMs;
        return;
    }
    if (message.kind == EwbsMessageKind::Clear) {
        textActive_ = false;
        textAreas_.clear();
        awaitingArea_ = false;
        areaGraceExpired_ = false;
        runs_.clear();
        text_.clear();
        return;
    }
    if (message.kind == EwbsMessageKind::Text) {
        if (!textActive_) {
            if (descriptorActive_) {
                textAreas_ = descriptorAreas_;
                awaitingArea_ = false;
                areaGraceExpired_ = false;
            } else {
                textAreas_.clear();
                awaitingArea_ = true;
                areaGraceExpired_ = false;
                textStartedMs_ = nowMs;
            }
        } else if (descriptorActive_) {
            textAreas_ = descriptorAreas_;
            awaitingArea_ = false;
        }
        if (!textActive_ && (!managementSeen_ || nowMs > lastManagementMs_ + kTextSilenceTimeoutMs)) {
            managementSeen_ = true;
            lastManagementMs_ = nowMs;
        }
        textActive_ = true;
        runs_ = message.runs;
        text_ = message.text;
    }
}

void EwbsEngine::Tick(std::uint64_t nowMs) {
    if (!textActive_) return;
    if (awaitingArea_ && nowMs >= textStartedMs_ + kDescriptorGraceMs) {
        awaitingArea_ = false;
        areaGraceExpired_ = true;
    }
    if (managementSeen_ && nowMs > lastManagementMs_ && nowMs - lastManagementMs_ > kTextSilenceTimeoutMs) {
        textActive_ = false;
        textAreas_.clear();
        awaitingArea_ = false;
        areaGraceExpired_ = false;
        runs_.clear();
        text_.clear();
    }
}

AlertView EwbsEngine::View() const {
    AlertView view;
    view.descriptorActive = descriptorActive_;
    view.textActive = textActive_;
    view.awaitingArea = textActive_ && awaitingArea_;
    view.areaGraceExpired = textActive_ && areaGraceExpired_;
    view.visible = descriptorActive_ || textActive_;
    if (descriptorActive_) view.areas = descriptorAreas_;
    else if (textActive_) view.areas = textAreas_;
    if (textActive_) {
        view.runs = runs_;
        view.text = text_;
    }
    return view;
}

}
