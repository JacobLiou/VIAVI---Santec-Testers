#pragma once

// Cross-driver exclusive lock for one RLM-100 station.
// Name: Global\UDL_SANTEC_RLM100_<serial>
// Uses a named semaphore (count 1) so the same thread cannot re-enter
// (Win32 mutexes are recursive and would not block SP_Open → DriverConnect).
// Note: unlike mutex, a crashed owner does not auto-release (no WAIT_ABANDONED).

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#include <string.h>
#include <string>

namespace SantecRlmLock {

inline std::wstring BuildMutexName(const char* rlmSerialUtf8)
{
    std::wstring name = L"Global\\UDL_SANTEC_RLM100_";
    if (!rlmSerialUtf8 || !*rlmSerialUtf8)
    {
        name += L"UNKNOWN";
        return name;
    }
    for (const char* p = rlmSerialUtf8; *p; ++p)
    {
        const unsigned char c = static_cast<unsigned char>(*p);
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_')
            name.push_back(static_cast<wchar_t>(c));
        else
            name.push_back(L'_');
    }
    return name;
}

class Guard
{
public:
    Guard()
        : m_sem(NULL)
        , m_owned(false)
    {
    }

    ~Guard()
    {
        Release();
    }

    // Returns true if acquired; false if busy or create failed.
    bool TryAcquire(const char* rlmSerialUtf8, DWORD timeoutMs = 0)
    {
        Release();
        m_key = rlmSerialUtf8 ? rlmSerialUtf8 : "";
        const std::wstring name = BuildMutexName(rlmSerialUtf8);
        // Initial count 1, max 1 — second Wait (even same thread) fails when timeout is 0.
        m_sem = CreateSemaphoreW(NULL, 1, 1, name.c_str());
        if (!m_sem)
            return false;
        const DWORD rc = WaitForSingleObject(m_sem, timeoutMs);
        if (rc == WAIT_OBJECT_0)
        {
            m_owned = true;
            return true;
        }
        CloseHandle(m_sem);
        m_sem = NULL;
        m_key.clear();
        return false;
    }

    void Release()
    {
        if (m_sem)
        {
            if (m_owned)
            {
                ReleaseSemaphore(m_sem, 1, NULL);
                m_owned = false;
            }
            CloseHandle(m_sem);
            m_sem = NULL;
        }
        m_key.clear();
    }

    // Atomically move ownership to a new serial: acquire new while still holding old, then drop old.
    bool Rekey(const char* newSerialUtf8)
    {
        if (!newSerialUtf8 || !*newSerialUtf8)
            return false;
        if (m_owned && _stricmp(m_key.c_str(), newSerialUtf8) == 0)
            return true;

        const std::wstring name = BuildMutexName(newSerialUtf8);
        HANDLE newSem = CreateSemaphoreW(NULL, 1, 1, name.c_str());
        if (!newSem)
            return false;
        if (WaitForSingleObject(newSem, 0) != WAIT_OBJECT_0)
        {
            CloseHandle(newSem);
            return false;
        }

        // Drop previous key (if any) only after new key is held.
        if (m_sem)
        {
            if (m_owned)
                ReleaseSemaphore(m_sem, 1, NULL);
            CloseHandle(m_sem);
        }
        m_sem = newSem;
        m_owned = true;
        m_key = newSerialUtf8;
        return true;
    }

    bool Owned() const { return m_owned; }
    const std::string& OwnedKey() const { return m_key; }

private:
    Guard(const Guard&);
    Guard& operator=(const Guard&);

    HANDLE m_sem;
    bool m_owned;
    std::string m_key;
};

} // namespace SantecRlmLock
