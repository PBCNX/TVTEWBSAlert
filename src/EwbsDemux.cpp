// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from TVTCaptionDTVph (TsDemux), Copyright (c) 2026 PBCNX, GPL-2.0-or-later. See NOTICE.
#include "EwbsDemux.h"

#include <algorithm>
#include <cwctype>

namespace tvtc {
namespace {

template <typename OnSection>
void FeedSection(SectionAssembler& a, const std::uint8_t* payload, std::size_t size,
                 bool start, OnSection&& onSection) {
    if (start) {
        if (size == 0) return;
        const std::size_t pointer = payload[0];
        if (1 + pointer > size) {
            a.Reset();
            return;
        }
        a.Reset();
        a.collecting = true;
        payload += 1 + pointer;
        size -= 1 + pointer;
    } else if (!a.collecting) {
        return;
    }
    for (std::size_t i = 0; i < size; ++i) {
        a.data.push_back(payload[i]);
        if (a.data.size() == 3) {
            a.expected = 3 + (((static_cast<std::size_t>(a.data[1]) & 0x0F) << 8) | a.data[2]);
            if (a.expected > 4096 || a.expected < 4) {
                a.Reset();
                return;
            }
        }
        if (a.expected != 0 && a.data.size() >= a.expected) {
            onSection(a.data.data(), a.expected);
            a.Reset();
            return;
        }
    }
}

std::uint16_t Be16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

bool TableCrcOk(const std::uint8_t* data, std::size_t size) {
    std::uint32_t crc = 0xFFFFFFFF;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= static_cast<std::uint32_t>(data[i]) << 24;
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x80000000) != 0 ? (crc << 1) ^ 0x04C11DB7 : crc << 1;
        }
    }
    return crc == 0;
}

void ParseEmergencyDescriptors(const std::uint8_t* data, std::size_t size, EmergencyDescriptor& result) {
    std::size_t p = 0;
    while (p + 2 <= size) {
        const std::uint8_t tag = data[p];
        const std::size_t length = data[p + 1];
        const std::size_t end = p + 2 + length;
        if (end > size) return;
        if (tag == 0xFC) {
            result.present = true;
            std::size_t q = p + 2;
            while (q + 4 <= end) {
                const bool start = (data[q + 2] & 0x80) != 0;
                const std::size_t areaLength = data[q + 3];
                q += 4;
                if (q + areaLength > end) break;
                for (std::size_t a = 0; a + 2 <= areaLength; a += 2) {
                    if (start) {
                        const std::uint16_t area = static_cast<std::uint16_t>(Be16(data + q + a) >> 4);
                        if (std::find(result.areas.begin(), result.areas.end(), area) == result.areas.end()) {
                            result.areas.push_back(area);
                        }
                    }
                }
                if (start) result.active = true;
                q += areaLength;
            }
        }
        p = end;
    }
}

}

bool ParsePmtSection(const std::uint8_t* section, std::size_t size, PmtUpdate& result) {
    if (section == nullptr || size < 16 || section[0] != 0x02 || (section[1] & 0x80) == 0) return false;
    const std::size_t declared = 3 + (((static_cast<std::size_t>(section[1]) & 0x0F) << 8) | section[2]);
    if (declared != size || size > 4096 || !TableCrcOk(section, size)) return false;
    const std::size_t end = size - 4;
    const std::size_t programInfoLength = ((static_cast<std::size_t>(section[10]) & 0x0F) << 8) | section[11];
    if (12 + programInfoLength > end) return false;

    PmtUpdate parsed;
    parsed.pcrPid = static_cast<std::uint16_t>(((section[8] & 0x1F) << 8) | section[9]);
    parsed.programNumber = Be16(section + 3);
    ParseEmergencyDescriptors(section + 12, programInfoLength, parsed.emergency);

    std::size_t p = 12 + programInfoLength;
    while (p + 5 <= end) {
        const std::uint8_t streamType = section[p];
        const std::uint16_t pid = static_cast<std::uint16_t>(((section[p + 1] & 0x1F) << 8) | section[p + 2]);
        const std::size_t infoLength = ((static_cast<std::size_t>(section[p + 3]) & 0x0F) << 8) | section[p + 4];
        const std::size_t esStart = p + 5;
        const std::size_t esEnd = esStart + infoLength;
        if (esEnd > end) return false;
        bool captionById = false;
        std::size_t d = esStart;
        while (d + 2 <= esEnd) {
            const std::uint8_t tag = section[d];
            const std::size_t length = section[d + 1];
            const std::size_t valueStart = d + 2;
            if (valueStart + length > esEnd) return false;
            if (tag == 0xFD && length >= 2 && section[valueStart] == 0x00 && section[valueStart + 1] == 0x08) {
                const int timing = length >= 3 ? (section[valueStart + 2] & 0x03) : -1;
                if (timing == 1) captionById = true;
            }
            d = valueStart + length;
        }
        if (streamType == 0x06 && !captionById && pid != 0x1FFF &&
            std::find(parsed.candidatePids.begin(), parsed.candidatePids.end(), pid) == parsed.candidatePids.end()) {
            parsed.candidatePids.push_back(pid);
        }
        p = esEnd;
    }
    result = std::move(parsed);
    return true;
}

void EwbsDemux::Reset(std::uint16_t pmtPid, std::uint16_t pcrPid) {
    pmtPid_ = pmtPid;
    pcrPid_ = pcrPid;
    ++epoch_;
    networkId_ = 0;
    transportStreamId_ = 0;
    countryCode_.clear();
    candidatePids_.clear();
    candidates_.clear();
    pmt_.Reset();
    pat_.Reset();
    nit_.Reset();
    sdt_.Reset();
    tot_.Reset();
    pmtCc_ = -1;
}

void EwbsDemux::HandlePat(const std::uint8_t* section, std::size_t size) {
    if (size < 12 || section[0] != 0x00 || !TableCrcOk(section, size)) return;
    transportStreamId_ = Be16(section + 3);
}

void EwbsDemux::HandleNit(const std::uint8_t* section, std::size_t size) {
    if (size < 12 || section[0] != 0x40 || !TableCrcOk(section, size)) return;
    networkId_ = Be16(section + 3);
}

void EwbsDemux::HandleSdt(const std::uint8_t* section, std::size_t size) {
    if (size < 12 || section[0] != 0x42 || !TableCrcOk(section, size)) return;
    if (transportStreamId_ == 0) transportStreamId_ = Be16(section + 3);
    if (networkId_ == 0) networkId_ = Be16(section + 8);
}

void EwbsDemux::HandleTot(const std::uint8_t* section, std::size_t size) {
    if (size < 12 || section[0] != 0x73) return;
    const std::size_t declared = 3 + (((static_cast<std::size_t>(section[1]) & 0x0F) << 8) | section[2]);
    if (declared > size || declared < 12) return;
    if (!TableCrcOk(section, declared)) return;
    std::size_t p = 8;
    const std::size_t end = declared - 4;
    while (p + 2 <= end) {
        const std::uint8_t tag = section[p];
        const std::size_t length = section[p + 1];
        if (p + 2 + length > end) return;
        if (tag == 0x58 && length >= 3) {
            std::wstring code;
            for (int i = 0; i < 3; ++i) {
                const std::uint8_t c = section[p + 2 + i];
                if (c < 0x20 || c > 0x7E) return;
                code.push_back(static_cast<wchar_t>(std::towupper(c)));
            }
            if (!countryCode_.empty() && countryCode_ != code) return;
            countryCode_ = code;
            return;
        }
        p += 2 + length;
    }
}

void EwbsDemux::ApplyPmt(const std::uint8_t* section, std::size_t size, std::vector<PmtUpdate>& updates) {
    PmtUpdate info;
    if (!ParsePmtSection(section, size, info)) return;
    if (info.pcrPid != 0x1FFF) pcrPid_ = info.pcrPid;
    if (info.candidatePids != candidatePids_) {
        candidatePids_ = info.candidatePids;
        candidates_.clear();
        for (std::uint16_t pid : candidatePids_) {
            Candidate candidate;
            candidate.pid = pid;
            candidates_.push_back(std::move(candidate));
        }
        ++epoch_;
    }
    updates.push_back(std::move(info));
}

void EwbsDemux::Emit(Candidate& candidate, std::vector<RawEwbsPes>& pesOut) {
    if (candidate.expected != 0 && candidate.pes.size() > candidate.expected) candidate.pes.resize(candidate.expected);
    if (candidate.pes.size() >= 7 && candidate.pes[0] == 0 && candidate.pes[1] == 0 && candidate.pes[2] == 1 &&
        candidate.pes[3] == 0xBF && candidate.pes[6] == 0x81) {
        pesOut.push_back(RawEwbsPes{std::move(candidate.pes)});
    }
    candidate.pes.clear();
    candidate.expected = 0;
    candidate.collecting = false;
}

void EwbsDemux::FeedCandidate(Candidate& candidate, const std::uint8_t* payload, std::size_t size,
                              bool start, int cc, std::vector<RawEwbsPes>& pesOut) {
    if (candidate.lastCc == cc) return;
    if (candidate.lastCc >= 0 && cc != ((candidate.lastCc + 1) & 0x0F)) {
        candidate.pes.clear();
        candidate.expected = 0;
        candidate.collecting = false;
    }
    candidate.lastCc = cc;
    if (start) {
        if (candidate.collecting && candidate.expected == 0) Emit(candidate, pesOut);
        candidate.pes.clear();
        candidate.expected = 0;
        candidate.collecting = true;
    } else if (!candidate.collecting) {
        return;
    }
    const std::size_t room = candidate.expected == 0 ? size : std::min(size, candidate.expected - candidate.pes.size());
    candidate.pes.insert(candidate.pes.end(), payload, payload + room);
    if (candidate.pes.size() >= 6) {
        if (!(candidate.pes[0] == 0 && candidate.pes[1] == 0 && candidate.pes[2] == 1 && candidate.pes[3] == 0xBF)) {
            candidate.pes.clear();
            candidate.expected = 0;
            candidate.collecting = false;
            return;
        }
        if (candidate.expected == 0) {
            const std::size_t packetLength = (static_cast<std::size_t>(candidate.pes[4]) << 8) | candidate.pes[5];
            if (packetLength != 0) candidate.expected = 6 + packetLength;
        }
    }
    if (candidate.expected != 0 && candidate.pes.size() >= candidate.expected) Emit(candidate, pesOut);
}

void EwbsDemux::Feed(const std::uint8_t* packet, std::size_t size,
                     std::vector<PmtUpdate>& pmtUpdates, std::vector<RawEwbsPes>& pesOut) {
    if (packet == nullptr || size != 188 || packet[0] != 0x47 || (packet[1] & 0x80) != 0) return;
    if ((packet[3] & 0xC0) != 0) return;
    const std::uint16_t pid = static_cast<std::uint16_t>(((packet[1] & 0x1F) << 8) | packet[2]);
    const bool start = (packet[1] & 0x40) != 0;
    const int afc = (packet[3] >> 4) & 0x03;
    if (afc == 0) return;
    std::size_t p = 4;
    if (afc & 0x02) {
        if (p >= size) return;
        const std::size_t adaptationLength = packet[p];
        if (p + 1 + adaptationLength > size) return;
        p += 1 + adaptationLength;
    }
    if ((afc & 0x01) == 0 || p >= size) return;
    const std::uint8_t* payload = packet + p;
    const std::size_t payloadSize = size - p;
    const int cc = packet[3] & 0x0F;

    if (pid == 0x0000) {
        FeedSection(pat_, payload, payloadSize, start, [this](const std::uint8_t* s, std::size_t n) { HandlePat(s, n); });
    } else if (pid == 0x0010) {
        FeedSection(nit_, payload, payloadSize, start, [this](const std::uint8_t* s, std::size_t n) { HandleNit(s, n); });
    } else if (pid == 0x0011) {
        FeedSection(sdt_, payload, payloadSize, start, [this](const std::uint8_t* s, std::size_t n) { HandleSdt(s, n); });
    } else if (pid == 0x0014) {
        FeedSection(tot_, payload, payloadSize, start, [this](const std::uint8_t* s, std::size_t n) { HandleTot(s, n); });
    } else if (pid == pmtPid_) {
        if (start) {
            if (pmtCc_ == cc) return;
            pmtCc_ = cc;
        }
        FeedSection(pmt_, payload, payloadSize, start,
            [this, &pmtUpdates](const std::uint8_t* s, std::size_t n) { ApplyPmt(s, n, pmtUpdates); });
    }
    for (Candidate& candidate : candidates_) {
        if (candidate.pid == pid) {
            FeedCandidate(candidate, payload, payloadSize, start, cc, pesOut);
            break;
        }
    }
}

}
