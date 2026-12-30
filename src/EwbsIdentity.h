// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#pragma once

#include <cstdint>
#include <string>

namespace tvtc {

struct SourceIdentity {
    std::uint16_t serviceId = 0;
    std::uint16_t networkId = 0;
    std::uint16_t transportStreamId = 0;
    std::uint16_t pmtPid = 0x1FFF;
    std::uint16_t pcrPid = 0x1FFF;
};

bool IsJapanNetworkId(std::uint16_t networkId);
bool IsJapanStreamIdentity(std::uint16_t networkId, bool transportStreamIdKnown, std::uint16_t transportStreamId);
bool NameSuggestsJapan(const std::wstring& name);
bool AutomaticShowsWarning(bool streamKnown, bool streamJapan, bool regionKnown, bool regionJapan);
bool IsNewSourceIdentity(bool previousValid, const SourceIdentity& previous, const SourceIdentity& current);

}
