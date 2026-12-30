// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
#include "EwbsIdentity.h"

namespace tvtc {

bool IsJapanNetworkId(std::uint16_t networkId) {
    return networkId == 0x0004 || networkId == 0x0006 || networkId == 0x0007 ||
        networkId == 0x000A || networkId == 0x000B || networkId == 0x000C ||
        (networkId >= 0x7880 && networkId <= 0x7FE8);
}

bool IsJapanStreamIdentity(std::uint16_t networkId, bool transportStreamIdKnown, std::uint16_t transportStreamId) {
    switch (networkId) {
    case 0x0004:
    case 0x0006:
    case 0x0007:
    case 0x000A:
    case 0x000B:
    case 0x000C:
        return !transportStreamIdKnown || transportStreamId >= 0x4000;
    default:
        return networkId >= 0x7880 && networkId <= 0x7FE8;
    }
}

bool NameSuggestsJapan(const std::wstring& name) {
    for (wchar_t c : name) {
        if ((c >= 0x3040 && c <= 0x30FF) || (c >= 0x4E00 && c <= 0x9FFF) ||
            (c >= 0xFF01 && c <= 0xFF60) || (c >= 0xFF66 && c <= 0xFF9F)) {
            return true;
        }
    }
    return false;
}

bool AutomaticShowsWarning(bool streamKnown, bool streamJapan, bool regionKnown, bool regionJapan) {
    if (streamKnown) return !streamJapan;
    if (regionKnown) return !regionJapan;
    return true;
}

bool IsNewSourceIdentity(bool previousValid, const SourceIdentity& previous, const SourceIdentity& current) {
    if (!previousValid) return true;
    if (previous.serviceId != current.serviceId || previous.pmtPid != current.pmtPid || previous.pcrPid != current.pcrPid) {
        return true;
    }
    const auto known = [](std::uint16_t id) { return id != 0 && id != 0xFFFF; };
    if (known(previous.networkId) && known(current.networkId) && previous.networkId != current.networkId) return true;
    if (known(previous.transportStreamId) && known(current.transportStreamId) &&
        previous.transportStreamId != current.transportStreamId) return true;
    return false;
}

}
