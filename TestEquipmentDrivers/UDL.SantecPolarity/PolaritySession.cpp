#include "stdafx.h"
#include "PolaritySession.h"
#include "PolarityLogger.h"
#include <cstring>
#include <cstddef>
#include <fstream>
#include <sstream>
#include <cctype>

namespace {

void __stdcall ForwardCliLog(int level, const char* source, const char* message)
{
    PolarityLog::Write(level, source && source[0] ? source : "Cli", message ? message : "");
}

void CopyCStr(char* dest, size_t destSize, const char* src)
{
    if (!dest || destSize == 0)
        return;
    dest[0] = '\0';
    if (!src)
        return;
    strncpy_s(dest, destSize, src, _TRUNCATE);
}

void ZeroSnapshot(SP_HARDWARE_SNAPSHOT* s)
{
    std::memset(s, 0, sizeof(*s));
    s->structSize = sizeof(SP_HARDWARE_SNAPSHOT);
    s->version = 1;
    s->rlmOutputCount = 1;
    s->switchNumber = 1;
    s->switchChannelCount = 24;
    s->polarityWavelengthNm = 1310;
    s->remoteDetectorIndex = -1;
    CopyCStr(s->rlmPartNumber, sizeof(s->rlmPartNumber), "RLM-100-01-3500-S-09-FA-R");
    CopyCStr(s->osxPartNumber, sizeof(s->osxPartNumber), "OSX-100-1A-024-09-FA-00B");
    CopyCStr(s->rdspPartNumber, sizeof(s->rdspPartNumber), "RD-SP-100-SM");
}

void ZeroSummary(SP_RESULT_SUMMARY* s)
{
    std::memset(s, 0, sizeof(*s));
    s->structSize = sizeof(SP_RESULT_SUMMARY);
    s->version = 1;
}

} // namespace

CPolaritySession::CPolaritySession()
    : m_opened(false)
    , m_fiberCount(12)
    , m_cliHandle(NULL)
{
    ZeroSnapshot(&m_snapshot);
    ZeroSummary(&m_summary);
    SetError("");
}

CPolaritySession::~CPolaritySession()
{
    Close();
}

void CPolaritySession::SetError(const char* utf8)
{
    m_lastError = utf8 ? utf8 : "";
}

void CPolaritySession::PullCliError()
{
    if (!m_cli.IsLoaded() || !m_cli.GetLastErrorMsg || !m_cliHandle)
        return;
    uint32_t required = 0;
    m_cli.GetLastErrorMsg(m_cliHandle, NULL, 0, &required);
    if (required == 0)
        return;
    std::vector<char> buf(required + 1, 0);
    if (m_cli.GetLastErrorMsg(m_cliHandle, buf.data(), required, &required) == SP_OK && buf[0])
        SetError(buf.data());
}

SP_STATUS CPolaritySession::CopyUtf8(const std::string& src, char* buffer, uint32_t capacity, uint32_t* required)
{
    const uint32_t need = static_cast<uint32_t>(src.size() + 1);
    if (required)
        *required = need;
    if (!buffer || capacity == 0)
        return SP_E_INVALID_ARGUMENT;
    if (capacity < need)
        return SP_E_INVALID_ARGUMENT;
    std::memcpy(buffer, src.c_str(), need);
    return SP_OK;
}

void CPolaritySession::BuildDefaultExpected(uint32_t fiberCount)
{
    m_expectedMap.clear();
    m_expectedMap.reserve(fiberCount);
    for (uint32_t i = 1; i <= fiberCount; ++i)
        m_expectedMap.push_back(static_cast<int32_t>(i));
}

void CPolaritySession::BuildReverseExpected(uint32_t fiberCount)
{
    m_expectedMap.clear();
    m_expectedMap.reserve(fiberCount);
    for (uint32_t i = fiberCount; i >= 1; --i)
        m_expectedMap.push_back(static_cast<int32_t>(i));
}

bool CPolaritySession::LoadExpectedFromProfile(const char* profilePathUtf8, uint32_t fiberCount)
{
    // Empty / omitted → straight 1..N (valid default for Host).
    if (!profilePathUtf8 || !profilePathUtf8[0])
    {
        BuildDefaultExpected(fiberCount);
        return true;
    }

    // Literal keyword (TestApp / integrators)
    std::string key = profilePathUtf8;
    for (char& c : key)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (key == "reverse")
    {
        BuildReverseExpected(fiberCount);
        return true;
    }
    if (key == "straight" || key == "default")
    {
        BuildDefaultExpected(fiberCount);
        return true;
    }

    std::ifstream in(profilePathUtf8);
    if (!in)
    {
        m_expectedMap.clear();
        return false;
    }

    m_expectedMap.clear();
    char ch;
    std::string cur;
    while (in.get(ch) || !cur.empty())
    {
        const bool eof = !in;
        if (!eof && (std::isdigit(static_cast<unsigned char>(ch)) || ch == '-'))
        {
            cur.push_back(ch);
        }
        else
        {
            if (!cur.empty())
            {
                m_expectedMap.push_back(static_cast<int32_t>(std::atoi(cur.c_str())));
                cur.clear();
            }
            if (eof)
                break;
        }
    }
    if (m_expectedMap.size() != fiberCount)
    {
        m_expectedMap.clear();
        return false;
    }
    return true;
}

SP_STATUS CPolaritySession::Open(const SP_OPEN_OPTIONS* options)
{
    // Accept v1 (without address/fiber) or full current sizeof.
    const uint32_t kMinSize = offsetof(SP_OPEN_OPTIONS, mappingTimeoutMs) + sizeof(uint32_t);
    if (!options || options->structSize < kMinSize)
        return SP_E_INVALID_ARGUMENT;
    if (m_opened)
        return SP_E_INVALID_STATE;

    m_rlmSerial = options->rlmSerialUtf8 ? options->rlmSerialUtf8 : "";
    m_rlmAddress.clear();
    if (options->structSize >= sizeof(SP_OPEN_OPTIONS) && options->rlmAddressUtf8)
        m_rlmAddress = options->rlmAddressUtf8;

    const char* lockKey = !m_rlmSerial.empty() ? m_rlmSerial.c_str()
        : (!m_rlmAddress.empty() ? m_rlmAddress.c_str() : "");
    if (!m_rlmLock.TryAcquire(lockKey, 0))
    {
        SetError("RLM device lock busy (Global\\UDL_SANTEC_RLM100_*); another session owns this RLM");
        PolarityLog::Errorf("Native", "Open blocked: device lock busy key=%s",
            lockKey[0] ? lockKey : "(empty)");
        return SP_E_DEVICE_BUSY;
    }

    if (!m_cli.Load())
    {
        SetError(m_cli.LoaderError());
        PolarityLog::Errorf("Native", "Cli Load failed: %s", m_cli.LoaderError());
        m_rlmLock.Release();
        return SP_E_WORKER_UNAVAILABLE;
    }

    if (m_cli.SetLogCallback)
        m_cli.SetLogCallback(&ForwardCliLog);

    const int createRc = m_cli.Create(&m_cliHandle);
    if (createRc != SP_OK || !m_cliHandle)
    {
        SetError("SP_Cli_Create failed");
        PolarityLog::Errorf("Native", "SP_Cli_Create failed rc=%d", createRc);
        m_cli.Unload();
        m_rlmLock.Release();
        return createRc != SP_OK ? static_cast<SP_STATUS>(createRc) : SP_E_INTERNAL;
    }

    m_fiberCount = 12;
    if (options->structSize >= sizeof(SP_OPEN_OPTIONS) &&
        (options->fiberCount == 12 || options->fiberCount == 24))
    {
        m_fiberCount = options->fiberCount;
    }
    if (!LoadExpectedFromProfile(options->profilePathUtf8, m_fiberCount))
    {
        SetError("Expected map profile missing or fiber count mismatch");
        PolarityLog::Errorf("Native", "Open profile mismatch path=%s fibers=%u",
            options->profilePathUtf8 ? options->profilePathUtf8 : "(null)", m_fiberCount);
        m_cli.Destroy(m_cliHandle);
        m_cliHandle = NULL;
        m_cli.Unload();
        m_rlmLock.Release();
        return SP_E_PROFILE_MISMATCH;
    }

    PolarityLog::Infof("Native", "Open start fibers=%u link=%s sn=%s profile=%s",
        m_fiberCount,
        m_rlmAddress.empty() ? "USB" : m_rlmAddress.c_str(),
        m_rlmSerial.empty() ? "(any)" : m_rlmSerial.c_str(),
        options->profilePathUtf8 && options->profilePathUtf8[0]
            ? options->profilePathUtf8 : "straight");

    SP_CLI_OPEN_PARAMS params;
    std::memset(&params, 0, sizeof(params));
    params.structSize = sizeof(params);
    params.version = 1;
    params.stationIdUtf8 = options->stationIdUtf8;
    params.rlmSerialUtf8 = options->rlmSerialUtf8;
    params.rdspSerialUtf8 = options->rdspSerialUtf8;
    params.fiberCount = m_fiberCount;
    params.connectTimeoutMs = options->connectTimeoutMs;
    params.mappingTimeoutMs = options->mappingTimeoutMs;
    params.rlmAddressUtf8 = m_rlmAddress.empty() ? NULL : m_rlmAddress.c_str();
    params.diagDirUtf8 = NULL;

    const int openRc = m_cli.Open(m_cliHandle, &params);
    if (openRc != SP_OK)
    {
        PullCliError();
        if (m_lastError.empty())
            SetError("SP_Cli_Open failed");
        PolarityLog::Errorf("Native", "SP_Cli_Open failed rc=%d err=%s",
            openRc, m_lastError.c_str());
        m_cli.Destroy(m_cliHandle);
        m_cliHandle = NULL;
        m_cli.Unload();
        m_rlmLock.Release();
        return static_cast<SP_STATUS>(openRc);
    }

    SP_CLI_SNAPSHOT snap;
    std::memset(&snap, 0, sizeof(snap));
    snap.structSize = sizeof(snap);
    if (m_cli.GetSnapshot(m_cliHandle, &snap) == SP_OK)
    {
        CopyCStr(m_snapshot.rlmPartNumber, sizeof(m_snapshot.rlmPartNumber), snap.rlmPartNumber);
        CopyCStr(m_snapshot.rlmSerial, sizeof(m_snapshot.rlmSerial), snap.rlmSerial);
        CopyCStr(m_snapshot.rlmFirmware, sizeof(m_snapshot.rlmFirmware), snap.rlmFirmware);
        CopyCStr(m_snapshot.osxPartNumber, sizeof(m_snapshot.osxPartNumber), snap.osxPartNumber);
        CopyCStr(m_snapshot.rdspPartNumber, sizeof(m_snapshot.rdspPartNumber), snap.rdspPartNumber);
        CopyCStr(m_snapshot.rdspSerial, sizeof(m_snapshot.rdspSerial), snap.rdspSerial);
        m_snapshot.rlmOutputCount = snap.rlmOutputCount;
        m_snapshot.switchNumber = snap.switchNumber;
        m_snapshot.switchChannelCount = snap.switchChannelCount;
        m_snapshot.polarityWavelengthNm = snap.polarityWavelengthNm;
        m_snapshot.remoteDetectorIndex = snap.remoteDetectorIndex;
        // Keep caller-selected fiberCount / expected map; only fill empty serial from device.
        if (m_rlmSerial.empty() && snap.rlmSerial[0])
            m_rlmSerial = snap.rlmSerial;
    }

    // Re-key station lock to device serial when Open used empty/address key.
    if (snap.rlmSerial[0])
    {
        const std::string deviceSn = snap.rlmSerial;
        const std::string curKey = m_rlmLock.OwnedKey();
        if (_stricmp(curKey.c_str(), deviceSn.c_str()) != 0)
        {
            if (!m_rlmLock.Rekey(deviceSn.c_str()))
            {
                SetError("RLM device lock busy when re-keying to device serial");
                PolarityLog::Errorf("Native", "Open rekey busy deviceSN=%s oldKey=%s",
                    deviceSn.c_str(), curKey.empty() ? "(empty)" : curKey.c_str());
                if (m_cli.Close)
                    m_cli.Close(m_cliHandle);
                m_cli.Destroy(m_cliHandle);
                m_cliHandle = NULL;
                m_cli.Unload();
                m_rlmLock.Release();
                return SP_E_DEVICE_BUSY;
            }
            PolarityLog::Infof("Native", "Open rekeyed lock %s -> %s",
                curKey.empty() ? "(empty/UNKNOWN)" : curKey.c_str(), deviceSn.c_str());
        }
    }

    m_opened = true;
    SetError("");
    PolarityLog::Infof("Native", "Open OK rlmSN=%s fibers=%u wl=%d",
        m_snapshot.rlmSerial, m_fiberCount, m_snapshot.polarityWavelengthNm);
    return SP_OK;
}

SP_STATUS CPolaritySession::Close()
{
    PolarityLog::Infof("Native", "Close begin ownedLock=%d opened=%d",
        m_rlmLock.Owned() ? 1 : 0, m_opened ? 1 : 0);
    // Always tear down Cli + release station lock, even if Cli Close throws/fails.
    try
    {
        if (m_cliHandle && m_cli.IsLoaded())
        {
            if (m_cli.Close)
            {
                const int closeRc = m_cli.Close(m_cliHandle);
                if (closeRc != SP_OK)
                    PolarityLog::Warnf("Native", "SP_Cli_Close rc=%d (continuing teardown)", closeRc);
            }
            if (m_cli.Destroy)
                m_cli.Destroy(m_cliHandle);
            m_cliHandle = NULL;
        }
    }
    catch (...)
    {
        PolarityLog::Errorf("Native", "Close: exception during Cli teardown");
        m_cliHandle = NULL;
    }

    try
    {
        m_cli.Unload();
    }
    catch (...)
    {
        PolarityLog::Errorf("Native", "Close: exception during Cli Unload");
    }

    m_rlmLock.Release();
    m_opened = false;
    m_fibers.clear();
    m_diagnosticPaths.clear();
    ZeroSummary(&m_summary);
    PolarityLog::Infof("Native", "Close complete (lock released)");
    return SP_OK;
}

SP_STATUS CPolaritySession::GetHardwareSnapshot(SP_HARDWARE_SNAPSHOT* snapshot)
{
    if (!snapshot || snapshot->structSize < sizeof(SP_HARDWARE_SNAPSHOT))
        return SP_E_INVALID_ARGUMENT;
    *snapshot = m_snapshot;
    return SP_OK;
}

SP_STATUS CPolaritySession::RunMapping()
{
    if (!m_opened || !m_cliHandle || !m_cli.RunMapping)
        return SP_E_INVALID_STATE;

    PolarityLog::Infof("Native", "RunMapping start expectedCount=%u",
        static_cast<unsigned>(m_expectedMap.size()));
    const int rc = m_cli.RunMapping(
        m_cliHandle,
        m_expectedMap.empty() ? NULL : &m_expectedMap[0],
        static_cast<uint32_t>(m_expectedMap.size()));
    if (rc != SP_OK)
    {
        // Never leave previous DUT summary/fibers visible after a failed run.
        m_fibers.clear();
        m_diagnosticPaths.clear();
        ZeroSummary(&m_summary);
        PullCliError();
        if (m_lastError.empty())
            SetError("SP_Cli_RunMapping failed");
        PolarityLog::Errorf("Native", "RunMapping failed rc=%d err=%s",
            rc, m_lastError.c_str());
        return static_cast<SP_STATUS>(rc);
    }

    SP_CLI_SUMMARY sum;
    std::memset(&sum, 0, sizeof(sum));
    sum.structSize = sizeof(sum);
    if (m_cli.GetSummary(m_cliHandle, &sum) == SP_OK)
    {
        m_summary.overallPass = sum.overallPass;
        m_summary.fiberCount = sum.fiberCount;
        m_summary.passCount = sum.passCount;
        m_summary.failCount = sum.failCount;
        m_summary.diagnosticImageCount = sum.diagnosticImageCount;
        m_summary.elapsedMs = sum.elapsedMs;
    }

    uint32_t count = 0;
    m_cli.GetFiberCount(m_cliHandle, &count);
    m_fibers.clear();
    if (count > 0)
    {
        std::vector<SP_CLI_FIBER_RESULT> tmp(count);
        uint32_t written = 0;
        if (m_cli.GetFibers(m_cliHandle, &tmp[0], count, &written) == SP_OK)
        {
            m_fibers.resize(written);
            for (uint32_t i = 0; i < written; ++i)
            {
                m_fibers[i].inputFiber = tmp[i].inputFiber;
                m_fibers[i].switchChannel = tmp[i].switchChannel;
                m_fibers[i].expectedOutput = tmp[i].expectedOutput;
                m_fibers[i].observedOutput = tmp[i].observedOutput;
                m_fibers[i].lightDetected = tmp[i].lightDetected;
                m_fibers[i].status = static_cast<SP_FIBER_STATUS>(tmp[i].status);
                m_fibers[i].acquisitionMs = tmp[i].acquisitionMs;
            }
        }
    }

    m_diagnosticPaths.clear();
    for (uint32_t i = 0; i < m_summary.diagnosticImageCount; ++i)
    {
        char path[520];
        uint32_t required = 0;
        if (m_cli.GetDiagnosticPath(m_cliHandle, i, path, sizeof(path), &required) == SP_OK)
            m_diagnosticPaths.push_back(path);
    }

    SetError("");
    PolarityLog::Infof("Native",
        "RunMapping OK pass=%d fibers=%u ok=%u fail=%u diag=%u elapsedMs=%llu",
        m_summary.overallPass, m_summary.fiberCount, m_summary.passCount,
        m_summary.failCount, m_summary.diagnosticImageCount,
        static_cast<unsigned long long>(m_summary.elapsedMs));
    return SP_OK;
}

SP_STATUS CPolaritySession::Cancel()
{
    PolarityLog::Warnf("Native", "Cancel requested");
    if (!m_cliHandle || !m_cli.Cancel)
        return SP_OK;
    return static_cast<SP_STATUS>(m_cli.Cancel(m_cliHandle));
}

SP_STATUS CPolaritySession::GetSummary(SP_RESULT_SUMMARY* summary)
{
    if (!summary || summary->structSize < sizeof(SP_RESULT_SUMMARY))
        return SP_E_INVALID_ARGUMENT;
    *summary = m_summary;
    return SP_OK;
}

SP_STATUS CPolaritySession::GetFiberResultCount(uint32_t* count)
{
    if (!count)
        return SP_E_INVALID_ARGUMENT;
    *count = static_cast<uint32_t>(m_fibers.size());
    return SP_OK;
}

SP_STATUS CPolaritySession::GetFiberResults(SP_FIBER_RESULT* buffer, uint32_t capacity, uint32_t* written)
{
    if (!written)
        return SP_E_INVALID_ARGUMENT;
    *written = 0;
    if (m_fibers.empty())
        return SP_OK;
    if (!buffer || capacity == 0)
        return SP_E_INVALID_ARGUMENT;
    const uint32_t n = static_cast<uint32_t>((capacity < m_fibers.size()) ? capacity : m_fibers.size());
    for (uint32_t i = 0; i < n; ++i)
        buffer[i] = m_fibers[i];
    *written = n;
    return SP_OK;
}

SP_STATUS CPolaritySession::GetDiagnosticPathUtf8(uint32_t index, char* buffer, uint32_t capacity, uint32_t* required)
{
    if (index >= m_diagnosticPaths.size())
        return SP_E_INVALID_ARGUMENT;
    return CopyUtf8(m_diagnosticPaths[index], buffer, capacity, required);
}

SP_STATUS CPolaritySession::GetLastErrorUtf8(char* buffer, uint32_t capacity, uint32_t* required)
{
    return CopyUtf8(m_lastError, buffer, capacity, required);
}
