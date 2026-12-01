// Avoid Win32 IServiceProvider clash with System::IServiceProvider under /clr.
#define IServiceProvider IServiceProvider_Win32
#include <Windows.h>
#undef IServiceProvider

#include "PolarityCliSession.h"
#include <cstring>
#include <msclr/marshal_cppstd.h>

using namespace System;
using namespace System::Collections;
using namespace System::Collections::Generic;
using namespace System::Diagnostics;
using namespace System::IO;
using namespace System::Net;
using namespace System::Reflection;
using namespace System::Runtime::InteropServices;
using namespace Santec::Hardware::Devices::General;
using namespace Santec::Hardware::Devices::Polarity;
using namespace Santec::Hardware::Devices::ReturnLoss;
using namespace Santec::Hardware::Exceptions;
using namespace Santec::Hardware::Services;

#ifdef GetTempPath
#undef GetTempPath
#endif

SP_CLI_LogCallback g_polarityCliLogCallback = nullptr;

namespace {

const int kSP_OK = 0;
const int kSP_LOG_INFO = 1;
const int kSP_LOG_WARNING = 2;
const int kSP_LOG_ERROR = 3;
const int kSP_E_INVALID_ARGUMENT = -1;
const int kSP_E_INVALID_STATE = -2;
const int kSP_E_RDSP_NOT_FOUND = -10;
const int kSP_E_RLM_NOT_FOUND = -11;
const int kSP_E_HARDWARE_NOT_SUPPORTED = -17;
const int kSP_E_TIMEOUT = -20;
const int kSP_E_CANCELLED = -21;
const int kSP_E_COMMUNICATION = -22;
const int kSP_E_MAPPING_FAILED = -31;
const int kSP_E_INTERNAL = -100;
const int kSP_FIBER_PASS = 0;
const int kSP_FIBER_WRONG_MAPPING = 1;
const int kSP_FIBER_MISSING = 2;

void CopyNarrow(char* dest, size_t destSize, String^ src)
{
    if (!dest || destSize == 0)
        return;
    dest[0] = '\0';
    if (src == nullptr)
        return;
    msclr::interop::marshal_context ctx;
    std::string s = ctx.marshal_as<std::string>(src);
    strncpy_s(dest, destSize, s.c_str(), _TRUNCATE);
}

String^ FromUtf8(const char* p)
{
    if (!p || !*p)
        return nullptr;
    return Marshal::PtrToStringAnsi(IntPtr(const_cast<char*>(p)));
}

} // namespace

PolarityCliSession::PolarityCliSession()
    : m_opened(false)
    , m_cancel(false)
    , m_fiberCount(12)
    , m_connectTimeoutMs(0)
    , m_mappingTimeoutMs(0)
    , m_waitTimeoutMs(0)
{
    std::memset(&m_snapshot, 0, sizeof(m_snapshot));
    m_snapshot.structSize = sizeof(m_snapshot);
    m_snapshot.rlmOutputCount = 1;
    m_snapshot.switchNumber = 1;
    m_snapshot.switchChannelCount = 24;
    m_snapshot.polarityWavelengthNm = 1310;
    m_snapshot.remoteDetectorIndex = -1;
    std::memset(&m_summary, 0, sizeof(m_summary));
    m_summary.structSize = sizeof(m_summary);
}

PolarityCliSession::~PolarityCliSession()
{
    CleanupHardware();
}

void PolarityCliSession::SetError(String^ msg)
{
    if (msg == nullptr)
    {
        m_lastError.clear();
        return;
    }
    msclr::interop::marshal_context ctx;
    m_lastError = ctx.marshal_as<std::string>(msg);
}

void PolarityCliSession::Log(int level, String^ msg)
{
    if (g_polarityCliLogCallback == nullptr || msg == nullptr)
        return;
    msclr::interop::marshal_context ctx;
    std::string s = ctx.marshal_as<std::string>(msg);
    g_polarityCliLogCallback(level, "Cli", s.c_str());
}

void PolarityCliSession::LogInfo(String^ msg) { Log(kSP_LOG_INFO, msg); }
void PolarityCliSession::LogWarn(String^ msg) { Log(kSP_LOG_WARNING, msg); }
void PolarityCliSession::LogError(String^ msg) { Log(kSP_LOG_ERROR, msg); }

int PolarityCliSession::CopyToUtf8(String^ src, char* buffer, uint32_t capacity, uint32_t* required)
{
    msclr::interop::marshal_context ctx;
    std::string s = (src == nullptr) ? std::string() : ctx.marshal_as<std::string>(src);
    const uint32_t need = static_cast<uint32_t>(s.size() + 1);
    if (required)
        *required = need;
    // Size query: allow NULL/0 buffer when required is provided.
    if (!buffer || capacity == 0)
        return required ? kSP_OK : kSP_E_INVALID_ARGUMENT;
    if (capacity < need)
        return kSP_E_INVALID_ARGUMENT;
    std::memcpy(buffer, s.c_str(), need);
    return kSP_OK;
}

void PolarityCliSession::SetWaitTimeoutMs(uint32_t timeoutMs)
{
    m_waitTimeoutMs = timeoutMs;
}

int PolarityCliSession::MapExceptionToStatus(Exception^ ex)
{
    if (ex == nullptr)
        return kSP_E_INTERNAL;
    if (dynamic_cast<TimeoutException^>(ex) != nullptr)
        return kSP_E_TIMEOUT;
    if (dynamic_cast<IOException^>(ex) != nullptr ||
        dynamic_cast<System::Net::Sockets::SocketException^>(ex) != nullptr)
        return kSP_E_COMMUNICATION;

    String^ msg = ex->ToString();
    if (msg != nullptr)
    {
        String^ lower = msg->ToLowerInvariant();
        if (lower->Contains("timeout") || lower->Contains("timed out"))
            return kSP_E_TIMEOUT;
        if (lower->Contains("visa") || lower->Contains("socket") ||
            lower->Contains("communication") || lower->Contains("i/o") ||
            lower->Contains("ioexception") || lower->Contains("not connected"))
            return kSP_E_COMMUNICATION;
        if (lower->Contains("hardware") || lower->Contains("requirement") ||
            lower->Contains("not supported") || lower->Contains("badimage"))
            return kSP_E_HARDWARE_NOT_SUPPORTED;
    }
    return kSP_E_HARDWARE_NOT_SUPPORTED;
}

void PolarityCliSession::CleanupHardware()
{
    try
    {
        if (static_cast<IRDP^>(m_rdp) != nullptr)
        {
            try
            {
                // Best-effort: end mapping if still active, then uninit.
                WaitTask(m_rdp->EndMappingPolarityAsync());
            }
            catch (...) {}
            try { safe_cast<IDevice^>(m_rdp)->Uninitialize(); } catch (...) {}
            m_rdp = nullptr;
        }
        if (static_cast<IRLM^>(m_rlm) != nullptr)
        {
            try { WaitTask(m_rlm->TurnOffLaserAsync()); } catch (...) {}
            try { safe_cast<IDevice^>(m_rlm)->Uninitialize(); } catch (...) {}
            m_rlm = nullptr;
        }
    }
    catch (...) {}
    m_factory = nullptr;
    m_detect = nullptr;
    m_opened = false;
}

DeviceDetector^ PolarityCliSession::SelectRemoteDetector(String^ preferredRdspSerial)
{
    if (static_cast<IRLM^>(m_rlm) == nullptr || m_rlm->Detectors == nullptr ||
        m_rlm->Detectors->Count <= 0)
        return nullptr;

    const bool wantPreferred =
        preferredRdspSerial != nullptr && preferredRdspSerial->Length > 0;

    DeviceDetector^ fallback = m_rlm->Detectors[0];
    DeviceDetector^ rdspPick = nullptr;

    for (int i = 0; i < m_rlm->Detectors->Count; ++i)
    {
        DeviceDetector^ d = m_rlm->Detectors[i];
        if (d == nullptr)
            continue;
        String^ info = d->ToString();
        LogInfo(String::Format("Detector[{0}] Index={1} IsRDSP={2} info={3}",
            i, d->Index, d->IsRDSP, info != nullptr ? info : "(null)"));

        if (wantPreferred && info != nullptr &&
            info->IndexOf(preferredRdspSerial, StringComparison::OrdinalIgnoreCase) >= 0)
            return d;

        if (d->IsRDSP && rdspPick == nullptr)
            rdspPick = d;
    }

    // Preferred serial supplied but none matched — do not silently bind another head.
    if (wantPreferred)
    {
        LogError("Preferred RD-SP/detector serial not found: " + preferredRdspSerial);
        return nullptr;
    }

    if (rdspPick != nullptr)
        return rdspPick;

    // Prefer highest index when multiple non-tagged detectors (common Remote Head layout).
    if (m_rlm->Detectors->Count > 1)
        fallback = m_rlm->Detectors[m_rlm->Detectors->Count - 1];
    return fallback;
}

int PolarityCliSession::Open(const SP_CLI_OPEN_PARAMS* params)
{
    if (!params || params->structSize < sizeof(SP_CLI_OPEN_PARAMS))
        return kSP_E_INVALID_ARGUMENT;
    if (m_opened)
        return kSP_E_INVALID_STATE;

    m_cancel = false;
    m_diagPaths.clear();
    m_fiberCount = params->fiberCount;
    if (m_fiberCount != 12 && m_fiberCount != 24)
        m_fiberCount = 12;

    String^ wantRlm = FromUtf8(params->rlmSerialUtf8);
    String^ rlmAddress = FromUtf8(params->rlmAddressUtf8);
    m_connectTimeoutMs = params->connectTimeoutMs;
    m_mappingTimeoutMs = params->mappingTimeoutMs;
    SetWaitTimeoutMs(m_connectTimeoutMs);
    m_diagDir.clear();
    if (params->diagDirUtf8 && params->diagDirUtf8[0])
    {
        msclr::interop::marshal_context ctx;
        m_diagDir = ctx.marshal_as<std::string>(gcnew String(params->diagDirUtf8));
    }
    else
    {
        String^ tmp = Path::Combine(Environment::GetEnvironmentVariable("TEMP"), "UDL.SantecPolarity");
        msclr::interop::marshal_context ctx;
        m_diagDir = ctx.marshal_as<std::string>(tmp);
    }

    try
    {
        LogInfo(String::Format(
            "Open begin fibers={0} link={1} wantSN={2}",
            m_fiberCount,
            (rlmAddress != nullptr && rlmAddress->Length > 0) ? rlmAddress : "USB",
            wantRlm != nullptr ? wantRlm : "(any)"));

        m_factory = gcnew RDPFactory();
        m_detect = gcnew HardwareDetectionService();

        if (!m_factory->CheckForCamera())
        {
            SetError("Could not find RD-P/RD-SP camera (CheckForCamera failed)");
            LogError(gcnew String(m_lastError.c_str()));
            CleanupHardware();
            return kSP_E_RDSP_NOT_FOUND;
        }
        LogInfo("CheckForCamera OK");

        IRLM^ chosen = nullptr;

        if (rlmAddress != nullptr && rlmAddress->Length > 0)
        {
            IPAddress^ ip = nullptr;
            if (!IPAddress::TryParse(rlmAddress, ip))
            {
                SetError("Invalid rlmAddressUtf8 (expect IPv4)");
                LogError(gcnew String(m_lastError.c_str()));
                CleanupHardware();
                return kSP_E_INVALID_ARGUMENT;
            }
            LogInfo("Detect RLM via IP " + rlmAddress);
            ValueTuple<bool, IRLM^> detectResult = WaitTask(
                m_detect->TryDetectIPDeviceAsync<IRLM^>(ip));
            if (!detectResult.Item1 || detectResult.Item2 == nullptr)
            {
                SetError("TryDetectIPDeviceAsync failed for RLM IP " + rlmAddress);
                LogError(gcnew String(m_lastError.c_str()));
                CleanupHardware();
                return kSP_E_RLM_NOT_FOUND;
            }
            IRLM^ detected = detectResult.Item2;
            WaitTask(detected->InitializeAsync());
            if (wantRlm != nullptr)
            {
                String^ sn = detected->SerialNumber;
                if (sn == nullptr || !sn->Equals(wantRlm, StringComparison::OrdinalIgnoreCase))
                {
                    safe_cast<IDevice^>(detected)->Uninitialize();
                    SetError("RLM at IP found but serial mismatch");
                    LogError(String::Format("serial mismatch got={0} want={1}",
                        sn != nullptr ? sn : "(null)", wantRlm));
                    CleanupHardware();
                    return kSP_E_RLM_NOT_FOUND;
                }
            }
            if (!m_factory->CheckIfRLMMeetsHardwareRequirements(detected))
            {
                safe_cast<IDevice^>(detected)->Uninitialize();
                SetError("RLM at IP does not meet RD-P/RD-SP hardware requirements");
                LogError(gcnew String(m_lastError.c_str()));
                CleanupHardware();
                return kSP_E_HARDWARE_NOT_SUPPORTED;
            }
            chosen = detected;
        }
        else
        {
            LogInfo("Detect RLM via USB...");
            List<IRLM^>^ rlms = WaitTask(
                m_detect->DetectHardwareAsync<IRLM^>(EConnectionTypesToDetect::USB));
            LogInfo(String::Format("USB RLM count={0}", rlms->Count));

            for (int i = 0; i < rlms->Count; ++i)
            {
                IRLM^ detected = rlms[i];
                WaitTask(detected->InitializeAsync());
                String^ sn = detected->SerialNumber;
                LogInfo(String::Format("USB[{0}] SN={1}", i, sn != nullptr ? sn : "(null)"));
                if (wantRlm != nullptr)
                {
                    if (sn == nullptr || !sn->Equals(wantRlm, StringComparison::OrdinalIgnoreCase))
                    {
                        safe_cast<IDevice^>(detected)->Uninitialize();
                        LogInfo("  skip (serial filter)");
                        continue;
                    }
                }
                if (m_factory->CheckIfRLMMeetsHardwareRequirements(detected))
                {
                    chosen = detected;
                    LogInfo("  selected (meets RD-SP requirements)");
                    break;
                }
                safe_cast<IDevice^>(detected)->Uninitialize();
                LogInfo("  skip (hardware requirements)");
            }
        }

        if (chosen == nullptr)
        {
            SetError("No RLM meets RD-P/RD-SP hardware requirements (USB empty or serial mismatch)");
            LogError(gcnew String(m_lastError.c_str()));
            CleanupHardware();
            return kSP_E_RLM_NOT_FOUND;
        }

        m_rlm = chosen;
        m_rdp = m_factory->CreateRDP(m_rlm);
        WaitTask(m_rdp->InitializeAsync());
        LogInfo("CreateRDP + Initialize OK");

        CopyNarrow(m_snapshot.rlmSerial, sizeof(m_snapshot.rlmSerial), m_rlm->SerialNumber);
        CopyNarrow(m_snapshot.rlmPartNumber, sizeof(m_snapshot.rlmPartNumber), "RLM-100");
        CopyNarrow(m_snapshot.osxPartNumber, sizeof(m_snapshot.osxPartNumber), "OSX-100");
        CopyNarrow(m_snapshot.rdspPartNumber, sizeof(m_snapshot.rdspPartNumber), "RD-SP-100");
        String^ wantRdsp = nullptr;
        if (params->rdspSerialUtf8 && params->rdspSerialUtf8[0])
            wantRdsp = gcnew String(params->rdspSerialUtf8);
        CopyNarrow(m_snapshot.rdspSerial, sizeof(m_snapshot.rdspSerial),
            wantRdsp != nullptr ? wantRdsp : "");
        DeviceDetector^ detector = SelectRemoteDetector(wantRdsp);
        if (wantRdsp != nullptr && wantRdsp->Length > 0 && detector == nullptr)
        {
            SetError("Preferred RD-SP/detector serial not found: " + wantRdsp);
            LogError(gcnew String(m_lastError.c_str()));
            CleanupHardware();
            return kSP_E_HARDWARE_NOT_SUPPORTED;
        }
        m_snapshot.isRdsp = (detector != nullptr && detector->IsRDSP) ? 1 : 0;
        m_snapshot.remoteDetectorIndex = (detector != nullptr) ? detector->Index : -1;
        if (detector != nullptr)
        {
            try
            {
                String^ detInfo = detector->ToString();
                if (detInfo != nullptr && detInfo->Length > 0 && m_snapshot.rdspSerial[0] == '\0')
                    CopyNarrow(m_snapshot.rdspSerial, sizeof(m_snapshot.rdspSerial), detInfo);
            }
            catch (...) {}
        }
        m_snapshot.switchChannelCount = static_cast<int32_t>(m_fiberCount);
        m_snapshot.polarityWavelengthNm = 1310;
        m_snapshot.rlmOutputCount = 1;
        m_snapshot.switchNumber = 1;

        m_opened = true;
        SetError(nullptr);
        LogInfo(String::Format(
            "Open complete SN={0} isRDSP={1} detIdx={2} fibers={3}",
            m_rlm->SerialNumber != nullptr ? m_rlm->SerialNumber : "(null)",
            m_snapshot.isRdsp, m_snapshot.remoteDetectorIndex, m_fiberCount));
        return kSP_OK;
    }
    catch (Exception^ ex)
    {
        SetError(ex->ToString());
        LogError(ex->ToString());
        CleanupHardware();
        return MapExceptionToStatus(ex);
    }
}

int PolarityCliSession::Close()
{
    CleanupHardware();
    m_fibers.clear();
    m_diagPaths.clear();
    std::memset(&m_summary, 0, sizeof(m_summary));
    m_summary.structSize = sizeof(m_summary);
    SetError(nullptr);
    return kSP_OK;
}

int PolarityCliSession::GetSnapshot(SP_CLI_SNAPSHOT* snapshot)
{
    if (!snapshot || snapshot->structSize < sizeof(SP_CLI_SNAPSHOT))
        return kSP_E_INVALID_ARGUMENT;
    *snapshot = m_snapshot;
    return kSP_OK;
}

void PolarityCliSession::FillResults(
    IReadOnlyList<Nullable<int>>^ map,
    List<int>^ expected,
    List<bool>^ detected)
{
    m_fibers.clear();
    uint32_t pass = 0;
    uint32_t fail = 0;
    const int n = expected->Count;
    for (int i = 0; i < n; ++i)
    {
        SP_CLI_FIBER_RESULT fr;
        std::memset(&fr, 0, sizeof(fr));
        fr.inputFiber = i + 1;
        fr.switchChannel = i + 1;
        fr.expectedOutput = expected[i];
        fr.observedOutput = 0;
        fr.lightDetected = 0;
        fr.status = kSP_FIBER_MISSING;
        fr.acquisitionMs = 0;

        if (detected != nullptr && i < detected->Count && detected[i])
            fr.lightDetected = 1;

        if (map != nullptr && i < map->Count && map[i].HasValue)
        {
            fr.observedOutput = map[i].Value;
            if (fr.observedOutput == fr.expectedOutput)
            {
                fr.status = kSP_FIBER_PASS;
                ++pass;
            }
            else
            {
                fr.status = kSP_FIBER_WRONG_MAPPING;
                ++fail;
            }
        }
        else
        {
            ++fail;
        }
        m_fibers.push_back(fr);
    }
    m_summary.fiberCount = static_cast<uint32_t>(n);
    m_summary.passCount = pass;
    m_summary.failCount = fail;
    m_summary.overallPass = (fail == 0 && n > 0) ? 1 : 0;
}

int PolarityCliSession::RunMapping(const int32_t* expectedMap, uint32_t expectedCount)
{
    if (!m_opened || static_cast<IRDP^>(m_rdp) == nullptr || static_cast<IRLM^>(m_rlm) == nullptr)
        return kSP_E_INVALID_STATE;

    m_cancel = false;
    m_diagPaths.clear();
    m_fibers.clear();

    List<int>^ expected = gcnew List<int>();
    if (expectedMap && expectedCount > 0)
    {
        for (uint32_t i = 0; i < expectedCount; ++i)
            expected->Add(expectedMap[i]);
    }
    else
    {
        for (uint32_t i = 1; i <= m_fiberCount; ++i)
            expected->Add(static_cast<int>(i));
    }

    const int fiberCount = expected->Count;
    List<bool>^ detectedFlags = gcnew List<bool>();
    for (int i = 0; i < fiberCount; ++i)
        detectedFlags->Add(false);

    Stopwatch^ sw = Stopwatch::StartNew();
    SetWaitTimeoutMs(m_mappingTimeoutMs);
    try
    {
        LogInfo(String::Format("Mapping begin fibers={0}", fiberCount));
        m_rdp->SetMappingMode(EMappingMode::MPO);
        m_rdp->SetMappingSensitivity(EMappingSensitivity::Connector);
        WaitTask(m_rdp->SetLossCompensationAsync(0));

        WaitTask(m_rdp->StartMappingPolarityAsync(fiberCount));
        WaitTask(m_rlm->SetInteractionModeAsync(EInteractionMode::Remote));
        LogInfo("StartMappingPolarity + Remote mode OK");

        int wavelength = 1310;
        bool foundWl = false;
        for (int wi = 0; wi < m_rlm->Wavelengths->Count; ++wi)
        {
            const int w = m_rlm->Wavelengths[wi];
            if (w == 1310 || w == 1300)
            {
                wavelength = w;
                foundWl = true;
                break;
            }
        }
        if (!foundWl && m_rlm->Wavelengths->Count > 0)
            wavelength = m_rlm->Wavelengths[0];
        m_snapshot.polarityWavelengthNm = wavelength;
        LogInfo(String::Format("Wavelength={0} nm", wavelength));

        WaitTask(m_rlm->TurnOnLaserAsync(wavelength));
        WaitTask(m_rlm->ChangeOutputChannelAsync(1));
        LogInfo("Laser ON, output channel=1");

        DeviceDetector^ detector = SelectRemoteDetector(nullptr);
        if (m_snapshot.remoteDetectorIndex >= 0 && m_rlm->Detectors != nullptr)
        {
            for (int di = 0; di < m_rlm->Detectors->Count; ++di)
            {
                DeviceDetector^ d = m_rlm->Detectors[di];
                if (d != nullptr && d->Index == m_snapshot.remoteDetectorIndex)
                {
                    detector = d;
                    break;
                }
            }
        }

        for (int i = 0; i < fiberCount; ++i)
        {
            if (m_cancel)
            {
                LogWarn(String::Format("Cancel at fiber {0}/{1}", i + 1, fiberCount));
                try { WaitTask(m_rlm->TurnOffLaserAsync()); } catch (...) {}
                try { WaitTask(m_rdp->EndMappingPolarityAsync()); } catch (...) {}
                SetError("Mapping cancelled");
                return kSP_E_CANCELLED;
            }

            if (detector != nullptr && detector->IsRDSP)
            {
                try
                {
                    WaitTask(m_rlm->ReadILAsync(detector->Index, wavelength));
                    WaitTask(m_rlm->TurnOnLaserAsync(wavelength));
                }
                catch (...) {}
            }

            WaitTask(m_rlm->ChangeSwitchChannelAsync(1, i + 1));
            const bool fiberDetected = WaitTask(m_rdp->CollectOutputMappingDataAsync(i + 1));
            detectedFlags[i] = fiberDetected;
            LogInfo(String::Format(
                "Fiber {0}/{1} SW1->{2} Collect={3}",
                i + 1, fiberCount, i + 1, fiberDetected ? "true" : "false"));
        }

        WaitTask(m_rlm->TurnOffLaserAsync());
        WaitTask(m_rlm->SetInteractionModeAsync(EInteractionMode::Local));
        LogInfo("Laser OFF, Local mode; ProcessMappingData...");

        List<Nullable<int>>^ expectedNullable = gcnew List<Nullable<int>>();
        for (int i = 0; i < expected->Count; ++i)
            expectedNullable->Add(Nullable<int>(expected[i]));

        IReadOnlyList<Nullable<int>>^ map = nullptr;
        try
        {
            map = m_rdp->ProcessMappingData(expectedNullable);
        }
        catch (PolarityMappingFailedException^ ex)
        {
            LogError("ProcessMappingData failed: " + ex->Message);
            SaveDiagnosticImages(ex);
            try { WaitTask(m_rdp->EndMappingPolarityAsync()); } catch (...) {}
            SetError(ex->Message);
            m_summary.diagnosticImageCount = static_cast<uint32_t>(m_diagPaths.size());
            sw->Stop();
            m_summary.elapsedMs = static_cast<uint64_t>(sw->ElapsedMilliseconds);
            LogInfo(String::Format("Diag images={0} elapsedMs={1}",
                m_summary.diagnosticImageCount, m_summary.elapsedMs));
            return kSP_E_MAPPING_FAILED;
        }

        WaitTask(m_rdp->EndMappingPolarityAsync());
        FillResults(map, expected, detectedFlags);
        m_summary.diagnosticImageCount = static_cast<uint32_t>(m_diagPaths.size());
        sw->Stop();
        m_summary.elapsedMs = static_cast<uint64_t>(sw->ElapsedMilliseconds);
        SetError(nullptr);
        LogInfo(String::Format(
            "Mapping done pass={0} ok={1} fail={2} elapsedMs={3}",
            m_summary.overallPass, m_summary.passCount, m_summary.failCount,
            m_summary.elapsedMs));
        return kSP_OK;
    }
    catch (Exception^ ex)
    {
        LogError(ex->ToString());
        SetWaitTimeoutMs(0); // best-effort cleanup without timeout trap
        try { WaitTask(m_rlm->TurnOffLaserAsync()); } catch (...) {}
        try
        {
            if (static_cast<IRDP^>(m_rdp) != nullptr)
                WaitTask(m_rdp->EndMappingPolarityAsync());
        }
        catch (...) {}
        SetError(ex->ToString());
        sw->Stop();
        m_summary.elapsedMs = static_cast<uint64_t>(sw->ElapsedMilliseconds);
        m_fibers.clear();
        std::memset(&m_summary, 0, sizeof(m_summary));
        m_summary.structSize = sizeof(m_summary);
        m_summary.elapsedMs = static_cast<uint64_t>(sw->ElapsedMilliseconds);
        return MapExceptionToStatus(ex);
    }
}

void PolarityCliSession::SaveDiagnosticImages(Exception^ ex)
{
    m_diagPaths.clear();
    try
    {
        String^ dir = gcnew String(m_diagDir.c_str());
        if (String::IsNullOrEmpty(dir))
            dir = Path::Combine(Environment::GetEnvironmentVariable("TEMP"), "UDL.SantecPolarity");
        Directory::CreateDirectory(dir);
        String^ stamp = DateTime::Now.ToString("yyyyMMdd_HHmmss");

        if (ex == nullptr)
            return;

        // Avoid importing OpenCvSharp::Mat into C++/CLI: read images via reflection.
        PropertyInfo^ imagesProp = ex->GetType()->GetProperty("PolarityMappingDetectorImages");
        if (imagesProp == nullptr)
            return;
        Object^ listObj = imagesProp->GetValue(ex, nullptr);
        if (listObj == nullptr)
            return;

        System::Collections::IEnumerable^ list =
            safe_cast<System::Collections::IEnumerable^>(listObj);
        int index = 0;
        for each (Object^ imgObj in list)
        {
            if (imgObj == nullptr)
                continue;
            ++index;
            String^ path = Path::Combine(dir,
                String::Format("mapping_fail_{0}_det{1}.png", stamp, index));
            Type^ t = imgObj->GetType();
            MethodInfo^ mi = t->GetMethod("SaveImage", gcnew array<Type^>{ String::typeid });
            if (mi != nullptr)
            {
                mi->Invoke(imgObj, gcnew array<Object^>{ path });
            }
            else
            {
                array<Assembly^>^ assemblies = AppDomain::CurrentDomain->GetAssemblies();
                for (int ai = 0; ai < assemblies->Length; ++ai)
                {
                    Type^ ext = assemblies[ai]->GetType("OpenCvSharp.MatExtension");
                    if (ext == nullptr)
                        continue;
                    mi = ext->GetMethod("SaveImage", BindingFlags::Public | BindingFlags::Static);
                    if (mi != nullptr)
                    {
                        mi->Invoke(nullptr, gcnew array<Object^>{ imgObj, path });
                        break;
                    }
                }
            }
            if (File::Exists(path))
            {
                msclr::interop::marshal_context ctx;
                m_diagPaths.push_back(ctx.marshal_as<std::string>(path));
            }
        }
    }
    catch (Exception^ saveEx)
    {
        String^ baseMsg = (ex != nullptr) ? ex->Message : "mapping failed";
        SetError(baseMsg + " | diag save: " + saveEx->Message);
    }
}

int PolarityCliSession::Cancel()
{
    m_cancel = true;
    LogWarn("Cancel flag set (takes effect between fibers)");
    return kSP_OK;
}

int PolarityCliSession::GetSummary(SP_CLI_SUMMARY* summary)
{
    if (!summary || summary->structSize < sizeof(SP_CLI_SUMMARY))
        return kSP_E_INVALID_ARGUMENT;
    *summary = m_summary;
    return kSP_OK;
}

int PolarityCliSession::GetFiberCount(uint32_t* count)
{
    if (!count)
        return kSP_E_INVALID_ARGUMENT;
    *count = static_cast<uint32_t>(m_fibers.size());
    return kSP_OK;
}

int PolarityCliSession::GetFibers(SP_CLI_FIBER_RESULT* buffer, uint32_t capacity, uint32_t* written)
{
    if (!written)
        return kSP_E_INVALID_ARGUMENT;
    *written = 0;
    if (m_fibers.empty())
        return kSP_OK;
    if (!buffer || capacity == 0)
        return kSP_E_INVALID_ARGUMENT;
    const uint32_t n = (capacity < m_fibers.size()) ? capacity : static_cast<uint32_t>(m_fibers.size());
    for (uint32_t i = 0; i < n; ++i)
        buffer[i] = m_fibers[i];
    *written = n;
    return kSP_OK;
}

int PolarityCliSession::GetDiagnosticPath(uint32_t index, char* buffer, uint32_t capacity, uint32_t* required)
{
    if (index >= m_diagPaths.size())
        return kSP_E_INVALID_ARGUMENT;
    String^ s = gcnew String(m_diagPaths[index].c_str());
    return CopyToUtf8(s, buffer, capacity, required);
}

int PolarityCliSession::GetLastErrorMsg(char* buffer, uint32_t capacity, uint32_t* required)
{
    String^ s = gcnew String(m_lastError.c_str());
    return CopyToUtf8(s, buffer, capacity, required);
}
