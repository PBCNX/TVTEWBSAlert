// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from TVTCaptionDTVph (TsDemux), Copyright (c) 2026 PBCNX, GPL-2.0-or-later. See NOTICE.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace tvtc {

struct EmergencyDescriptor {
    bool present = false;
    bool active = false;
    std::vector<std::uint16_t> areas;
};

struct PmtUpdate {
    std::uint16_t pcrPid = 0x1FFF;
    std::uint16_t programNumber = 0;
    EmergencyDescriptor emergency;
    std::vector<std::uint16_t> candidatePids;
};

struct RawEwbsPes {
    std::vector<std::uint8_t> data;
};

struct SectionAssembler {
    std::vector<std::uint8_t> data;
    std::size_t expected = 0;
    bool collecting = false;
    void Reset() { data.clear(); expected = 0; collecting = false; }
};

bool ParsePmtSection(const std::uint8_t* section, std::size_t size, PmtUpdate& result);

class EwbsDemux {
public:
    void Reset(std::uint16_t pmtPid, std::uint16_t pcrPid);
    void Feed(const std::uint8_t* packet, std::size_t size,
              std::vector<PmtUpdate>& pmtUpdates, std::vector<RawEwbsPes>& pesOut);

    std::uint16_t NetworkId() const { return networkId_; }
    std::uint16_t TransportStreamId() const { return transportStreamId_; }
    const std::wstring& CountryCode() const { return countryCode_; }
    const std::vector<std::uint16_t>& CandidatePids() const { return candidatePids_; }
    std::uint32_t Epoch() const { return epoch_; }

private:
    struct Candidate {
        std::uint16_t pid = 0x1FFF;
        std::vector<std::uint8_t> pes;
        std::size_t expected = 0;
        bool collecting = false;
        int lastCc = -1;
    };
    void ApplyPmt(const std::uint8_t* section, std::size_t size, std::vector<PmtUpdate>& updates);
    void HandlePat(const std::uint8_t* section, std::size_t size);
    void HandleNit(const std::uint8_t* section, std::size_t size);
    void HandleSdt(const std::uint8_t* section, std::size_t size);
    void HandleTot(const std::uint8_t* section, std::size_t size);
    void FeedCandidate(Candidate& candidate, const std::uint8_t* payload, std::size_t size,
                       bool start, int cc, std::vector<RawEwbsPes>& pesOut);
    void Emit(Candidate& candidate, std::vector<RawEwbsPes>& pesOut);

    std::uint16_t pmtPid_ = 0x1FFF;
    std::uint16_t pcrPid_ = 0x1FFF;
    std::uint32_t epoch_ = 0;
    std::uint16_t networkId_ = 0;
    std::uint16_t transportStreamId_ = 0;
    std::wstring countryCode_;
    std::vector<std::uint16_t> candidatePids_;
    std::vector<Candidate> candidates_;
    SectionAssembler pmt_;
    SectionAssembler pat_;
    SectionAssembler nit_;
    SectionAssembler sdt_;
    SectionAssembler tot_;
    int pmtCc_ = -1;
};

}
