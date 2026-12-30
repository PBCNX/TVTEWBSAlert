// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (c) 2026 PBCNX
// Adapted in part from TVTCaptionDTVph (Plugin.cpp: fullscreen/video geometry), Copyright (c) 2026 PBCNX, GPL-2.0-or-later. See NOTICE.
// Uses the TVTest plug-in SDK header (TVTestPlugin.h), Copyright DBCTRADO, CC0. See NOTICE.
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shellapi.h>

#include <gdiplus.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#define TVTEST_PLUGIN_CLASS_IMPLEMENT
#include "TVTestPlugin.h"

#include "Version.h"
#include "EwbsAreaPolicy.h"
#include "EwbsBandText.h"
#include "EwbsChime.h"
#include "EwbsDecoder.h"
#include "EwbsDemux.h"
#include "EwbsEngine.h"
#include "EwbsIdentity.h"
#include "EwbsOverlay.h"
#include "EwbsSettings.h"
#include "resource.h"

namespace {

using tvtc::AlertPresentation;
using tvtc::AlertView;
using tvtc::BandOverlay;
using tvtc::BandText;
using tvtc::BandView;
using tvtc::ChimeGate;
using tvtc::ChimePlayer;
using tvtc::EwbsDecoder;
using tvtc::EwbsDemux;
using tvtc::EwbsEngine;
using tvtc::EwbsMessage;
using tvtc::EwbsSettings;
using tvtc::OtherAreaMode;
using tvtc::PmtUpdate;
using tvtc::PresentationDecision;
using tvtc::RawEwbsPes;
using tvtc::SourceIdentity;
using tvtc::WarningState;
using tvtc::WarningMode;

constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTimerMs = 30;
constexpr std::size_t kMaxQueuedPackets = 32768;
constexpr wchar_t kIniSection[] = L"Settings";

std::wstring ModuleIniPath() {
    std::vector<wchar_t> buffer(32768);
    const DWORD length = GetModuleFileNameW(g_hinstDLL, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) return {};
    std::wstring path(buffer.data(), length);
    const std::size_t separator = path.find_last_of(L"\\/");
    const std::size_t dot = path.find_last_of(L'.');
    if (dot != std::wstring::npos && (separator == std::wstring::npos || dot > separator)) path.resize(dot);
    return path + L".ini";
}

std::uint64_t QpcMilliseconds() {
    static LARGE_INTEGER frequency = [] { LARGE_INTEGER f = {}; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER now = {};
    QueryPerformanceCounter(&now);
    if (frequency.QuadPart <= 0) return 0;
    return static_cast<std::uint64_t>(now.QuadPart * 1000 / frequency.QuadPart);
}

bool ClientAnimationsEnabled() {
    BOOL enabled = TRUE;
    if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0)) return true;
    return enabled != FALSE;
}

bool IsPhHostExecutable() {
    std::vector<wchar_t> buffer(32768);
    const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (length == 0 || length >= buffer.size()) return false;
    std::wstring path(buffer.data(), length);
    const std::size_t slash = path.find_last_of(L"\\/");
    std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
    for (wchar_t& ch : name) ch = static_cast<wchar_t>(std::towlower(ch));
    return name == L"tvtest-phl.exe";
}

std::unique_ptr<Gdiplus::Bitmap> LoadBrandLogo() {
    const HRSRC resource = FindResourceW(g_hinstDLL, MAKEINTRESOURCEW(IDR_PBCNX_LOGO), RT_RCDATA);
    if (resource == nullptr) return {};
    const DWORD size = SizeofResource(g_hinstDLL, resource);
    const HGLOBAL loaded = LoadResource(g_hinstDLL, resource);
    const void* bytes = loaded != nullptr ? LockResource(loaded) : nullptr;
    if (bytes == nullptr || size == 0) return {};
    IStream* stream = nullptr;
    if (CreateStreamOnHGlobal(nullptr, TRUE, &stream) != S_OK) return {};
    ULONG written = 0;
    const HRESULT wrote = stream->Write(bytes, size, &written);
    LARGE_INTEGER beginning = {};
    if (wrote == S_OK && written == size) stream->Seek(beginning, STREAM_SEEK_SET, nullptr);
    std::unique_ptr<Gdiplus::Bitmap> bitmap;
    if (wrote == S_OK && written == size) bitmap.reset(Gdiplus::Bitmap::FromStream(stream));
    stream->Release();
    if (!bitmap || bitmap->GetLastStatus() != Gdiplus::Ok) return {};
    return bitmap;
}

std::wstring TrimIniText(const std::wstring& value) {
    std::size_t first = 0;
    while (first < value.size() && std::iswspace(value[first])) ++first;
    std::size_t last = value.size();
    while (last > first && std::iswspace(value[last - 1])) --last;
    return value.substr(first, last - first);
}

bool ReadIniText(const std::wstring& path, std::wstring& text) {
    // Never block the host's own save: share read/write/delete, then verify the snapshot in RefreshHostRegion.
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 2 || size.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(file);
        return false;
    }
    std::vector<char> bytes(static_cast<std::size_t>(size.QuadPart));
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        const DWORD want = static_cast<DWORD>(std::min<std::size_t>(bytes.size() - offset, 1u << 20));
        DWORD got = 0;
        if (!ReadFile(file, bytes.data() + offset, want, &got, nullptr) || got == 0) {
            CloseHandle(file);
            return false;
        }
        offset += got;
    }
    CloseHandle(file);
    if (static_cast<unsigned char>(bytes[0]) == 0xFF && static_cast<unsigned char>(bytes[1]) == 0xFE) {
        text.clear();
        for (std::size_t i = 2; i + 1 < bytes.size(); i += 2) {
            const unsigned short unit = static_cast<unsigned short>(
                static_cast<unsigned char>(bytes[i]) | (static_cast<unsigned char>(bytes[i + 1]) << 8));
            text.push_back(static_cast<wchar_t>(unit));
        }
        return true;
    }
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (count <= 0) return false;
    text.assign(static_cast<std::size_t>(count), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), text.data(), count);
    return true;
}

bool ParseHostSettings(const std::wstring& text, bool& regionJapan, std::uint16_t& locationCode) {
    bool sawSettings = false;
    std::wstring section;
    std::size_t start = 0;
    while (start < text.size()) {
        std::size_t end = text.find_first_of(L"\r\n", start);
        if (end == std::wstring::npos) end = text.size();
        const std::wstring line = TrimIniText(text.substr(start, end - start));
        start = end;
        while (start < text.size() && (text[start] == L'\r' || text[start] == L'\n')) ++start;
        if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
        if (line.front() == L'[' && line.back() == L']') {
            section = TrimIniText(line.substr(1, line.size() - 2));
            if (_wcsicmp(section.c_str(), L"Settings") == 0) sawSettings = true;
            continue;
        }
        if (_wcsicmp(section.c_str(), L"Settings") != 0) continue;
        const std::size_t equal = line.find(L'=');
        if (equal == std::wstring::npos) continue;
        const std::wstring key = TrimIniText(line.substr(0, equal));
        const std::wstring value = TrimIniText(line.substr(equal + 1));
        if (_wcsicmp(key.c_str(), L"Region") == 0) regionJapan = _wtoi(value.c_str()) != 0;
        if (_wcsicmp(key.c_str(), L"LocationCode") == 0) {
            locationCode = static_cast<std::uint16_t>(_wtoi(value.c_str()) & 0x0FFF);
        }
    }
    return sawSettings;
}

struct ChildSearch {
    std::wstring name;
    HWND found = nullptr;
};

BOOL CALLBACK ChildSearchProc(HWND hwnd, LPARAM lParam) {
    auto* search = reinterpret_cast<ChildSearch*>(lParam);
    wchar_t name[128] = {};
    if (GetClassNameW(hwnd, name, static_cast<int>(std::size(name))) > 0 && search->name == name) {
        search->found = hwnd;
        return FALSE;
    }
    return TRUE;
}

class CPlugin final : public TVTest::CTVTestPlugin {
public:
    bool GetPluginInfo(TVTest::PluginInfo* info) override;
    bool Initialize() override;
    bool Finalize() override;

private:
    static LRESULT CALLBACK EventCallback(UINT event, LPARAM lParam1, LPARAM lParam2, void* clientData);
    static BOOL CALLBACK StreamCallback(BYTE* data, void* clientData);
    static void TimerCallback(void* clientData);
    static INT_PTR CALLBACK SettingsDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam, void* clientData);

    LRESULT HandleEvent(UINT event, LPARAM lParam1, LPARAM lParam2);
    bool StartWatching();
    void StopWatching();
    void ResetTransport(bool newSource);
    void RefreshService(bool forceReset);
    void RefreshHostRegion(std::uint64_t nowMs);
    void RefreshIdentity();
    bool ModeAllowsWarning() const;
    void PublishWarningState(tvtc::WarningState state);
    void DrawBrandBlock(const DRAWITEMSTRUCT& item) const;
    void OpenPublicPage(HWND owner) const;
    void ShowSettings(HWND owner);
    void SyncOverlayOwner();
    HWND FindVideoContainer();
    bool GetVideoScreenRect(RECT& rect);
    void OnTimer();
    void Log(const std::wstring& text) const;

    EwbsSettings settings_;
    std::wstring iniPath_;
    BandOverlay overlay_;
    EwbsDecoder decoder_;
    EwbsEngine engine_;
    ChimePlayer chime_;
    std::unique_ptr<Gdiplus::Bitmap> brandLogo_;
    HWND settingsDialog_ = nullptr;
    ULONG_PTR gdiplusToken_ = 0;
    bool gdiplusStarted_ = false;

    bool hostEnabled_ = false;
    std::atomic<bool> running_{false};
    tvtc::WarningState warningState_ = tvtc::WarningState::StandsAside;
    bool warningStateLogged_ = false;
    bool previewActive_ = false;
    bool hostRegionKnown_ = false;
    bool hostRegionJapan_ = false;
    std::uint16_t hostLocationCode_ = 0;
    std::wstring hostIniPath_;
    FILETIME hostIniStamp_ = {};
    bool hostIniStampValid_ = false;
    std::uint64_t hostIniSize_ = 0;
    std::uint64_t lastIniCheckMs_ = 0;
    bool serviceInitialized_ = false;
    std::uint16_t serviceId_ = 0;
    std::uint16_t pmtPid_ = 0x1FFF;
    std::uint16_t pcrPid_ = 0x1FFF;
    std::uint16_t hostNetworkId_ = 0;
    std::uint16_t hostTransportStreamId_ = 0;
    std::wstring serviceName_;
    bool streamKnown_ = false;
    bool streamJapan_ = false;
    ChimeGate chimeGate_;
    bool readyLogged_ = false;
    bool chimeErrorLogged_ = false;

    std::mutex queueMutex_;
    std::deque<std::array<std::uint8_t, 188>> packets_;
    std::atomic<std::uint64_t> packetCount_{0};
    std::uint64_t lastTimerCount_ = 0;
    std::uint64_t lastTimerMs_ = 0;
    std::uint64_t playbackNowMs_ = 0;

    EwbsDemux demux_;
};

bool CPlugin::GetPluginInfo(TVTest::PluginInfo* info) {
    if (info == nullptr) return false;
    info->Type = TVTest::PLUGIN_TYPE_NORMAL;
    info->Flags = TVTest::PLUGIN_FLAG_HASSETTINGS | TVTest::PLUGIN_FLAG_ENABLEDEFAULT;
    info->pszPluginName = L"EWBS Alert";
    info->pszCopyright = L"PBCNX";
    info->pszDescription = L"Shows emergency warnings on screen";
    return true;
}

void CPlugin::Log(const std::wstring& text) const {
    if (m_pApp != nullptr) m_pApp->AddLog((L"TVTEWBSAlert: " + text).c_str());
}

bool CPlugin::Initialize() {
    iniPath_ = ModuleIniPath();
    tvtc::LoadEwbsSettings(iniPath_, settings_);
    if (!gdiplusStarted_) {
        Gdiplus::GdiplusStartupInput input;
        if (Gdiplus::GdiplusStartup(&gdiplusToken_, &input, nullptr) != Gdiplus::Ok) return false;
        gdiplusStarted_ = true;
    }
    brandLogo_ = LoadBrandLogo();
    if (!overlay_.Initialize(g_hinstDLL, m_pApp->GetAppWindow())) return false;
    overlay_.SetTickCallback(&CPlugin::TimerCallback, this);
    if (!m_pApp->SetEventCallback(EventCallback, this)) return false;
    // PLUGIN_FLAG_ENABLEDEFAULT makes the host mark us enabled before this call;
    // it will not send EVENT_PLUGINENABLE for that initial state.
    hostEnabled_ = true;
    previewActive_ = m_pApp->GetPreview();
    RefreshHostRegion(QpcMilliseconds());
    PublishWarningState(ModeAllowsWarning() ? WarningState::OnDutyWaiting : WarningState::StandsAside);
    if (tvtc::ShouldStartWatching(hostEnabled_, settings_.warning)) {
        if (!StartWatching()) {
            Log(L"could not register the transport-stream callback");
            return false;
        }
    }
    return true;
}

bool CPlugin::Finalize() {
    if (settingsDialog_ != nullptr && IsWindow(settingsDialog_)) {
        DestroyWindow(settingsDialog_);
        settingsDialog_ = nullptr;
    }
    if (running_.load()) StopWatching();
    chime_.Stop();
    brandLogo_.reset();
    overlay_.Shutdown();
    if (gdiplusStarted_) {
        Gdiplus::GdiplusShutdown(gdiplusToken_);
        gdiplusStarted_ = false;
    }
    return true;
}

LRESULT CALLBACK CPlugin::EventCallback(UINT event, LPARAM lParam1, LPARAM lParam2, void* clientData) {
    return static_cast<CPlugin*>(clientData)->HandleEvent(event, lParam1, lParam2);
}

BOOL CALLBACK CPlugin::StreamCallback(BYTE* data, void* clientData) {
    auto* self = static_cast<CPlugin*>(clientData);
    if (!self->running_.load() || data == nullptr) return TRUE;
    std::lock_guard<std::mutex> lock(self->queueMutex_);
    if (self->packets_.size() >= kMaxQueuedPackets) {
        self->packets_.pop_front();
    }
    std::array<std::uint8_t, 188> packet;
    std::memcpy(packet.data(), data, packet.size());
    self->packets_.push_back(packet);
    self->packetCount_.fetch_add(1);
    return TRUE;
}

void CPlugin::TimerCallback(void* clientData) {
    static_cast<CPlugin*>(clientData)->OnTimer();
}

LRESULT CPlugin::HandleEvent(UINT event, LPARAM lParam1, LPARAM) {
    switch (event) {
    case TVTest::EVENT_PLUGINENABLE:
        hostEnabled_ = lParam1 != 0;
        if (!hostEnabled_) {
            StopWatching();
        } else if (tvtc::ShouldStartWatching(hostEnabled_, settings_.warning) && !running_.load()) {
            if (!StartWatching()) Log(L"could not start watching");
        }
        return TRUE;
    case TVTest::EVENT_PLUGINSETTINGS:
        ShowSettings(reinterpret_cast<HWND>(lParam1));
        return TRUE;
    case TVTest::EVENT_CHANNELCHANGE:
    case TVTest::EVENT_SERVICECHANGE:
        if (running_.load()) RefreshService(true);
        return TRUE;
    case TVTest::EVENT_SERVICEUPDATE:
        if (running_.load()) RefreshService(false);
        return TRUE;
    case TVTest::EVENT_RESET:
        if (running_.load()) ResetTransport(false);
        return TRUE;
    case TVTest::EVENT_FULLSCREENCHANGE:
        SyncOverlayOwner();
        overlay_.ClearVideoRect();
        overlay_.Flush();
        return TRUE;
    case TVTest::EVENT_VIDEOFORMATCHANGE:
        overlay_.ClearVideoRect();
        return TRUE;
    case TVTest::EVENT_PREVIEWCHANGE:
        previewActive_ = lParam1 != 0;
        if (!previewActive_) {
            overlay_.SetVisible(false);
            overlay_.Flush();
        }
        return TRUE;
    default:
        return FALSE;
    }
}

bool CPlugin::StartWatching() {
    if (running_.load()) return true;
    serviceInitialized_ = false;
    running_.store(true);
    if (!m_pApp->SetStreamCallback(TVTest::STREAM_CALLBACK_NONE, StreamCallback, this)) {
        running_.store(false);
        return false;
    }
    RefreshService(true);
    SetTimer(overlay_.Window(), kTimerId, kTimerMs, nullptr);
    return true;
}

void CPlugin::StopWatching() {
    if (!running_.exchange(false)) {
        PublishWarningState(WarningState::StandsAside);
        return;
    }
    if (overlay_.Window() != nullptr) KillTimer(overlay_.Window(), kTimerId);
    m_pApp->SetStreamCallback(TVTest::STREAM_CALLBACK_REMOVE, StreamCallback);
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        packets_.clear();
    }
    chime_.Stop();
    engine_.Reset();
    decoder_.Reset();
    demux_.Reset(pmtPid_, pcrPid_);
    chimeGate_.Reset();
    readyLogged_ = false;
    serviceInitialized_ = false;
    overlay_.SetView({});
    overlay_.SetVisible(false);
    overlay_.ClearVideoRect();
    overlay_.Flush();
    PublishWarningState(WarningState::StandsAside);
}

void CPlugin::ResetTransport(bool newSource) {
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        packets_.clear();
    }
    packetCount_.store(0);
    lastTimerCount_ = 0;
    lastTimerMs_ = 0;
    playbackNowMs_ = 0;
    engine_.Reset();
    decoder_.Reset();
    demux_.Reset(pmtPid_, pcrPid_);
    chimeGate_.OnTransportReset(newSource);
    readyLogged_ = false;
    streamKnown_ = false;
    streamJapan_ = false;
    overlay_.SetView({});
    overlay_.SetVisible(false);
    overlay_.ClearVideoRect();
    overlay_.Flush();
    PublishWarningState(ModeAllowsWarning() ? WarningState::OnDutyWaiting : WarningState::StandsAside);
}

void CPlugin::RefreshService(bool forceReset) {
    TVTest::ServiceInfo2 info = {};
    info.Size = sizeof(info);
    info.Flags = TVTest::SERVICE_INFO2_FLAG_NONE;
    const bool ok = m_pApp->GetServiceInfo2(-1, &info);
    if (!ok) return;  // Keep the last good PMT/PCR/service; a momentary miss cannot end an alert.
    const std::uint16_t pmt = info.PMT_PID != 0xFFFF ? info.PMT_PID : pmtPid_;
    const std::uint16_t pcr = info.PCR_PID != 0xFFFF ? info.PCR_PID : pcrPid_;
    const std::uint16_t service = info.ServiceID;
    const SourceIdentity previous{serviceId_, hostNetworkId_, hostTransportStreamId_, pmtPid_, pcrPid_};
    const SourceIdentity current{service, info.NetworkID, info.TransportStreamID, pmt, pcr};
    const bool newSource = tvtc::IsNewSourceIdentity(serviceInitialized_, previous, current);
    const bool changed = forceReset || newSource;
    serviceId_ = service;
    pmtPid_ = pmt;
    pcrPid_ = pcr;
    hostNetworkId_ = info.NetworkID;
    hostTransportStreamId_ = info.TransportStreamID;
    serviceName_ = info.szServiceName != nullptr ? info.szServiceName : L"";
    RefreshHostRegion(QpcMilliseconds());
    if (changed) {
        serviceInitialized_ = true;
        ResetTransport(newSource);
    }
}

void CPlugin::RefreshHostRegion(std::uint64_t nowMs) {
    hostRegionKnown_ = IsPhHostExecutable();
    if (!hostRegionKnown_) {
        hostRegionJapan_ = false;
        hostLocationCode_ = 0;
        return;
    }
    if (m_pApp == nullptr) return;
    if (hostIniPath_.empty()) {
        std::vector<wchar_t> ini(32768);
        if (m_pApp->GetSetting(L"IniFilePath", ini.data(), static_cast<DWORD>(ini.size())) > 0) {
            hostIniPath_.assign(ini.data());
        }
    }
    if (hostIniPath_.empty()) return;
    if (lastIniCheckMs_ != 0 && nowMs >= lastIniCheckMs_ && nowMs - lastIniCheckMs_ < 1000) return;
    lastIniCheckMs_ = nowMs;
    WIN32_FILE_ATTRIBUTE_DATA attributes = {};
    if (!GetFileAttributesExW(hostIniPath_.c_str(), GetFileExInfoStandard, &attributes)) return;
    const std::uint64_t size = (static_cast<std::uint64_t>(attributes.nFileSizeHigh) << 32) | attributes.nFileSizeLow;
    if (hostIniStampValid_ && CompareFileTime(&attributes.ftLastWriteTime, &hostIniStamp_) == 0 && size == hostIniSize_) return;
    std::wstring text;
    if (!ReadIniText(hostIniPath_, text)) return;
    WIN32_FILE_ATTRIBUTE_DATA after = {};
    if (!GetFileAttributesExW(hostIniPath_.c_str(), GetFileExInfoStandard, &after)) return;
    const std::uint64_t afterSize = (static_cast<std::uint64_t>(after.nFileSizeHigh) << 32) | after.nFileSizeLow;
    if (afterSize != size || CompareFileTime(&after.ftLastWriteTime, &attributes.ftLastWriteTime) != 0) return;
    bool regionJapan = hostRegionJapan_;
    std::uint16_t locationCode = hostLocationCode_;
    if (!ParseHostSettings(text, regionJapan, locationCode)) return;
    hostRegionJapan_ = regionJapan;
    hostLocationCode_ = locationCode;
    hostIniStamp_ = attributes.ftLastWriteTime;
    hostIniSize_ = size;
    hostIniStampValid_ = true;
}

void CPlugin::RefreshIdentity() {
    const std::uint16_t demuxNid = demux_.NetworkId();
    const std::uint16_t demuxTsid = demux_.TransportStreamId();
    const std::uint16_t nid = demuxNid != 0 ? demuxNid : hostNetworkId_;
    const std::uint16_t tsid = demuxTsid != 0 ? demuxTsid : hostTransportStreamId_;
    const bool tsidKnown = demuxTsid != 0 || hostTransportStreamId_ != 0;
    streamKnown_ = false;
    streamJapan_ = false;
    if (nid != 0) {
        streamKnown_ = true;
        streamJapan_ = tvtc::IsJapanStreamIdentity(nid, tsidKnown, tsid);
    } else if (!demux_.CountryCode().empty()) {
        streamKnown_ = true;
        streamJapan_ = demux_.CountryCode() == L"JPN";
    } else if (tvtc::NameSuggestsJapan(serviceName_)) {
        streamKnown_ = true;
        streamJapan_ = true;
    }
}

bool CPlugin::ModeAllowsWarning() const {
    if (settings_.warning == WarningMode::Always) return true;
    if (settings_.warning == WarningMode::Off) return false;
    return tvtc::AutomaticShowsWarning(streamKnown_, streamJapan_, hostRegionKnown_, hostRegionJapan_);
}

void CPlugin::PublishWarningState(WarningState state) {
    if (warningStateLogged_ && state == warningState_) return;
    warningState_ = state;
    warningStateLogged_ = true;
    overlay_.SetWarningState(static_cast<int>(state));
    Log(L"state " + std::to_wstring(static_cast<int>(state)));
}

void CPlugin::DrawBrandBlock(const DRAWITEMSTRUCT& item) const {
    if (item.hDC == nullptr) return;
    FillRect(item.hDC, &item.rcItem, GetSysColorBrush(COLOR_BTNFACE));
    UINT dpi = GetDpiForWindow(item.hwndItem);
    if (dpi == 0) dpi = 96;
    const float scale = static_cast<float>(dpi) / 96.0f;
    const float left = 0.0f;
    float top = 0.0f;
    Gdiplus::Graphics graphics(item.hDC);
    graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeHighQuality);
    graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    if (brandLogo_ && brandLogo_->GetWidth() > 0) {
        const float logoWidth = 120.0f * scale;
        const float logoHeight = logoWidth * static_cast<float>(brandLogo_->GetHeight()) /
                                 static_cast<float>(brandLogo_->GetWidth());
        graphics.DrawImage(brandLogo_.get(), Gdiplus::RectF(left, top, logoWidth, logoHeight));
        top += logoHeight + 2.0f * scale;
    }
    Gdiplus::FontFamily family(L"Segoe UI");
    Gdiplus::Font nameFont(&family, 13.0f * scale, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush black(Gdiplus::Color(255, 0, 0, 0));
    graphics.DrawString(TVTEWBSALERT_BRAND_LINE_WIDE_STRING,
                        static_cast<INT>(std::wcslen(TVTEWBSALERT_BRAND_LINE_WIDE_STRING)),
                        &nameFont, Gdiplus::PointF(left, top), &black);
    top += nameFont.GetHeight(&graphics) + 1.0f * scale;
    Gdiplus::Font linkFont(&family, 11.0f * scale, Gdiplus::FontStyleUnderline, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush linkBlue(Gdiplus::Color(255, 5, 99, 193));
    graphics.DrawString(TVTEWBSALERT_PUBLIC_URL_WIDE_STRING,
                        static_cast<INT>(std::wcslen(TVTEWBSALERT_PUBLIC_URL_WIDE_STRING)),
                        &linkFont, Gdiplus::PointF(left, top), &linkBlue);
}

void CPlugin::OpenPublicPage(HWND owner) const {
    ShellExecuteW(owner, L"open", TVTEWBSALERT_PUBLIC_URL_WIDE_STRING, nullptr, nullptr, SW_SHOWNORMAL);
}

INT_PTR CALLBACK CPlugin::SettingsDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam, void* clientData) {
            auto* self = static_cast<CPlugin*>(clientData);
            if (message == WM_INITDIALOG) {
                self->settingsDialog_ = dialog;
                SendDlgItemMessageW(dialog, IDC_SET_WARNING, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Automatic"));
                SendDlgItemMessageW(dialog, IDC_SET_WARNING, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Always"));
                SendDlgItemMessageW(dialog, IDC_SET_WARNING, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Off (kept across restarts)"));
                SendDlgItemMessageW(dialog, IDC_SET_WARNING, CB_SETCURSEL,
                    static_cast<WPARAM>(tvtc::WarningModeToInt(self->settings_.warning)), 0);
                SendDlgItemMessageW(dialog, IDC_SET_OTHER_AREAS, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Show nothing"));
                SendDlgItemMessageW(dialog, IDC_SET_OTHER_AREAS, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Quiet strip, no chime"));
                SendDlgItemMessageW(dialog, IDC_SET_OTHER_AREAS, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Full band, no chime"));
                SendDlgItemMessageW(dialog, IDC_SET_OTHER_AREAS, CB_SETCURSEL,
                    static_cast<WPARAM>(tvtc::OtherAreaModeToInt(self->settings_.otherAreas)), 0);
                CheckDlgButton(dialog, IDC_SET_SOUND, self->settings_.sound ? BST_CHECKED : BST_UNCHECKED);
                return TRUE;
            }
            if (message == WM_DESTROY) {
                if (self != nullptr && self->settingsDialog_ == dialog) self->settingsDialog_ = nullptr;
                return FALSE;
            }
            if (message == WM_DRAWITEM && self != nullptr && wParam == IDC_SET_VERSION) {
                self->DrawBrandBlock(*reinterpret_cast<const DRAWITEMSTRUCT*>(lParam));
                return TRUE;
            }
            if (message == WM_COMMAND) {
                if (LOWORD(wParam) == IDC_SET_VERSION && HIWORD(wParam) == STN_CLICKED && self != nullptr) {
                    self->OpenPublicPage(dialog);
                    return TRUE;
                }
                if (LOWORD(wParam) == IDOK && self != nullptr) {
                    const LRESULT mode = SendDlgItemMessageW(dialog, IDC_SET_WARNING, CB_GETCURSEL, 0, 0);
                    if (mode >= 0 && mode <= 2) self->settings_.warning = tvtc::WarningModeFromInt(static_cast<int>(mode));
                    const LRESULT otherAreas = SendDlgItemMessageW(dialog, IDC_SET_OTHER_AREAS, CB_GETCURSEL, 0, 0);
                    if (otherAreas >= 0 && otherAreas <= 2) {
                        self->settings_.otherAreas = tvtc::OtherAreaModeFromInt(static_cast<int>(otherAreas));
                    }
                    self->settings_.sound = IsDlgButtonChecked(dialog, IDC_SET_SOUND) == BST_CHECKED;
                    self->settings_.Clamp();
                    tvtc::SaveEwbsSettings(self->iniPath_, self->settings_);
                    if (self->settings_.warning == WarningMode::Off) {
                        self->StopWatching();
                    } else if (self->hostEnabled_ && !self->running_.load()) {
                        if (!self->StartWatching()) self->Log(L"could not start watching after settings changed");
                    }
                    DestroyWindow(dialog);
                    return TRUE;
                }
                if (LOWORD(wParam) == IDCANCEL) {
                    DestroyWindow(dialog);
                    return TRUE;
                }
            }
            return FALSE;
}

void CPlugin::ShowSettings(HWND owner) {
    if (settingsDialog_ != nullptr && IsWindow(settingsDialog_)) {
        ShowWindow(settingsDialog_, SW_SHOW);
        SetForegroundWindow(settingsDialog_);
        return;
    }
    TVTest::ShowDialogInfo info = {};
    info.Size = sizeof(info);
    info.Flags = TVTest::SHOW_DIALOG_FLAG_MODELESS | TVTest::SHOW_DIALOG_FLAG_DISABLE_DARK_MODE;
    info.hinst = g_hinstDLL;
    info.pszTemplate = MAKEINTRESOURCEW(IDD_SETTINGS);
    info.pMessageFunc = SettingsDialogProc;
    info.pClientData = this;
    info.hwndOwner = owner;
    const INT_PTR result = m_pApp->ShowDialog(&info);
    if (result != 0) {
        if (settingsDialog_ == nullptr) settingsDialog_ = reinterpret_cast<HWND>(result);
        ShowWindow(settingsDialog_, SW_SHOW);
        SetForegroundWindow(settingsDialog_);
    }
}

void CPlugin::SyncOverlayOwner() {
    HWND container = FindVideoContainer();
    HWND owner = container != nullptr ? GetAncestor(container, GA_ROOT) : nullptr;
    if (owner == nullptr) owner = m_pApp->GetAppWindow();
    if (owner == nullptr || owner == overlay_.Owner()) return;
    if (!overlay_.SetOwner(owner)) return;
    if (running_.load()) SetTimer(overlay_.Window(), kTimerId, kTimerMs, nullptr);
}

HWND CPlugin::FindVideoContainer() {
    TVTest::HostInfo host = {};
    host.Size = sizeof(host);
    if (!m_pApp->GetHostInfo(&host) || host.pszAppName == nullptr) return nullptr;
    const std::wstring appName(host.pszAppName);
    HWND top = m_pApp->GetAppWindow();
    if (m_pApp->GetFullscreen()) {
        const std::wstring fullscreenClass = appName + L" Fullscreen";
        HWND candidate = nullptr;
        while ((candidate = FindWindowExW(nullptr, candidate, fullscreenClass.c_str(), nullptr)) != nullptr) {
            DWORD processId = 0;
            GetWindowThreadProcessId(candidate, &processId);
            if (processId == GetCurrentProcessId()) {
                top = candidate;
                break;
            }
        }
    }
    if (top == nullptr) return nullptr;
    ChildSearch search{appName + L" Video Container", nullptr};
    EnumChildWindows(top, ChildSearchProc, reinterpret_cast<LPARAM>(&search));
    return search.found;
}

bool CPlugin::GetVideoScreenRect(RECT& rect) {
    HWND container = FindVideoContainer();
    if (container == nullptr || !IsWindowVisible(container) || IsIconic(m_pApp->GetAppWindow())) return false;
    RECT client = {};
    if (!GetClientRect(container, &client)) return false;
    const double clientWidth = client.right - client.left;
    const double clientHeight = client.bottom - client.top;
    if (clientWidth <= 0 || clientHeight <= 0) return false;
    double aspect = 16.0 / 9.0;
    double crop = 1.0;
    TVTest::VideoInfo video = {};
    video.Size = sizeof(video);
    if (m_pApp->GetVideoInfo(&video)) {
        if (video.Height == 480 && video.YAspect * 4 == 3 * video.XAspect) {
            aspect = 4.0 / 3.0;
        } else if (video.XAspect > 0 && video.YAspect > 0) {
            aspect = static_cast<double>(video.XAspect) / video.YAspect;
        }
        if (video.Width > 0) {
            const int sourceWidth = video.SourceRect.right - video.SourceRect.left;
            if (sourceWidth > 0 && sourceWidth <= video.Width) crop = static_cast<double>(sourceWidth) / video.Width;
        }
    }
    double videoWidth = clientWidth;
    double videoHeight = clientHeight;
    double left = 0;
    double top = 0;
    if (clientWidth / clientHeight > aspect * crop) {
        videoWidth = clientHeight * aspect * crop;
        left = (clientWidth - videoWidth) / 2.0;
    } else {
        videoHeight = clientWidth / (aspect * crop);
        top = (clientHeight - videoHeight) / 2.0;
    }
    POINT origin = {0, 0};
    if (!ClientToScreen(container, &origin)) return false;
    rect.left = origin.x + static_cast<LONG>(left);
    rect.top = origin.y + static_cast<LONG>(top);
    rect.right = rect.left + static_cast<LONG>(videoWidth);
    rect.bottom = rect.top + static_cast<LONG>(videoHeight);
    return rect.right > rect.left && rect.bottom > rect.top;
}

void CPlugin::OnTimer() {
    if (!running_.load()) return;
    const std::uint64_t now = QpcMilliseconds();
    RefreshHostRegion(now);
    const std::uint64_t count = packetCount_.load();
    if (lastTimerMs_ != 0 && count != lastTimerCount_) {
        const std::uint64_t elapsed = now > lastTimerMs_ ? now - lastTimerMs_ : 0;
        playbackNowMs_ += std::min<std::uint64_t>(elapsed, 100);
    }
    lastTimerMs_ = now;
    lastTimerCount_ = count;

    std::deque<std::array<std::uint8_t, 188>> incoming;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        incoming.swap(packets_);
    }

    bool pmtSeen = false;
    for (const auto& packet : incoming) {
        std::vector<PmtUpdate> updates;
        std::vector<RawEwbsPes> completed;
        demux_.Feed(packet.data(), packet.size(), updates, completed);
        for (const PmtUpdate& update : updates) {
            pmtSeen = true;
            engine_.OnDescriptor(update.emergency.active, update.emergency.areas);
        }
        for (const RawEwbsPes& pes : completed) {
            const EwbsMessage message = decoder_.DecodePes(pes.data.data(), pes.data.size());
            engine_.OnMessage(message, playbackNowMs_);
        }
    }
    engine_.Tick(playbackNowMs_);
    if (pmtSeen && !readyLogged_ && m_pApp != nullptr) {
        Log(L"ready, watching service " + std::to_wstring(serviceId_));
        readyLogged_ = true;
    }

    RefreshIdentity();
    const AlertView alert = engine_.View();
    if (!alert.visible && pmtSeen) chimeGate_.AlertGone();
    const std::uint16_t viewerLocation = hostRegionJapan_ ? 0 : hostLocationCode_;
    const bool modeAllows = ModeAllowsWarning();
    const PresentationDecision decision = tvtc::DecidePresentation(alert, settings_.warning, modeAllows,
                                                                   hostRegionKnown_, viewerLocation, settings_.otherAreas);
    RECT video = {};
    const bool pictureOn = previewActive_ && GetVideoScreenRect(video);
    PublishWarningState(tvtc::DecideWarningState(alert, modeAllows, decision.presentation, pictureOn));
    const bool wantsChime = chimeGate_.Observe(decision.chimeEligible, previewActive_);
    if (wantsChime && settings_.sound) {
        if (!chime_.Play() && !chimeErrorLogged_) {
            chimeErrorLogged_ = true;
            Log(L"chime could not start");
        }
    }

    const bool show = decision.presentation != AlertPresentation::None && pictureOn;
    if (show) {
        BandView view;
        const BandText text = tvtc::BuildBandText(alert.areas, demux_.CountryCode(), streamJapan_,
                                                  hostRegionJapan_, hostRegionKnown_, viewerLocation);
        view.title = text.title;
        view.codes = text.codes;
        view.quietStrip = decision.presentation == AlertPresentation::QuietStrip;
        if (alert.textActive) view.runs = alert.runs;
        overlay_.SetView(view);
        overlay_.SetVideoRect(video);
        overlay_.SetVisible(true);
    } else {
        overlay_.SetVisible(false);
        overlay_.ClearVideoRect();
    }
    overlay_.SetPulseTime(GetTickCount64(), ClientAnimationsEnabled());
    overlay_.Flush();
}

}

TVTest::CTVTestPlugin* CreatePluginClass() {
    return new CPlugin;
}
