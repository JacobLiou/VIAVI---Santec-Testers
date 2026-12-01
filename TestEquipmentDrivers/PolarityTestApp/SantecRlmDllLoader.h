#pragma once

#include <Windows.h>
#include <string>
#include <vector>

// Header-only use: avoid dllimport on POD types from DriverTypes.
#pragma push_macro("DRIVER_API")
#ifdef DRIVER_API
#undef DRIVER_API
#endif
#define DRIVER_API
#include "../UDL.SantecRLM/DriverTypes.h"
#pragma pop_macro("DRIVER_API")

typedef HANDLE (WINAPI *PFN_CreateDriverEx)(const char*, const char*, int, int, int);
typedef void   (WINAPI *PFN_DestroyDriver)(HANDLE);
typedef BOOL   (WINAPI *PFN_DriverConnect)(HANDLE);
typedef void   (WINAPI *PFN_DriverDisconnect)(HANDLE);
typedef BOOL   (WINAPI *PFN_DriverInitialize)(HANDLE);
typedef BOOL   (WINAPI *PFN_DriverIsConnected)(HANDLE);
typedef BOOL   (WINAPI *PFN_DriverConfigureWavelengths)(HANDLE, double*, int);
typedef BOOL   (WINAPI *PFN_DriverConfigureChannels)(HANDLE, int*, int);
typedef BOOL   (WINAPI *PFN_DriverTakeReferenceOnRoutes)(HANDLE, BOOL, double, double);
typedef BOOL   (WINAPI *PFN_DriverTakeMeasurement)(HANDLE);
typedef int    (WINAPI *PFN_DriverGetResults)(HANDLE, SantecRLM::CMeasurementResult*, int);
typedef int    (WINAPI *PFN_DriverGetLastFailedChannel)(HANDLE);
typedef BOOL   (WINAPI *PFN_DriverBindRemoteDetector)(HANDLE, const char*);
typedef BOOL   (WINAPI *PFN_DriverSetChannelRouteMode)(HANDLE, int, int);
typedef BOOL   (WINAPI *PFN_DriverGetDeviceInfo)(HANDLE, SantecRLM::CDeviceInfo*);
typedef int    (WINAPI *PFN_DriverCheckError)(HANDLE, char*, int);
typedef void   (WINAPI *PFN_DriverLogCallback)(int, const char*, const char*);
typedef void   (WINAPI *PFN_DriverSetLogCallback)(PFN_DriverLogCallback);
typedef int    (WINAPI *PFN_EnumerateVisaResources)(char*, int);

class CSantecRlmDllLoader
{
public:
    CSantecRlmDllLoader()
        : m_hDll(NULL), m_hDriver(NULL)
        , pfnCreateDriverEx(NULL), pfnDestroyDriver(NULL)
        , pfnConnect(NULL), pfnDisconnect(NULL), pfnInitialize(NULL), pfnIsConnected(NULL)
        , pfnConfigureWavelengths(NULL), pfnConfigureChannels(NULL)
        , pfnTakeReferenceOnRoutes(NULL), pfnTakeMeasurement(NULL), pfnGetResults(NULL)
        , pfnGetLastFailedChannel(NULL), pfnBindRemoteDetector(NULL)
        , pfnSetChannelRouteMode(NULL), pfnGetDeviceInfo(NULL), pfnCheckError(NULL)
        , pfnSetLogCallback(NULL), pfnEnumerateVisaResources(NULL)
    {}

    ~CSantecRlmDllLoader()
    {
        DisconnectAndDestroy();
        UnloadDll();
    }

    bool LoadDll(const char* dllPath)
    {
        if (m_hDll) UnloadDll();
        m_hDll = LoadLibraryA(dllPath);
        if (!m_hDll) return false;

        pfnCreateDriverEx = (PFN_CreateDriverEx)GetProcAddress(m_hDll, "CreateDriverEx");
        pfnDestroyDriver = (PFN_DestroyDriver)GetProcAddress(m_hDll, "DestroyDriver");
        pfnConnect = (PFN_DriverConnect)GetProcAddress(m_hDll, "DriverConnect");
        pfnDisconnect = (PFN_DriverDisconnect)GetProcAddress(m_hDll, "DriverDisconnect");
        pfnInitialize = (PFN_DriverInitialize)GetProcAddress(m_hDll, "DriverInitialize");
        pfnIsConnected = (PFN_DriverIsConnected)GetProcAddress(m_hDll, "DriverIsConnected");
        pfnConfigureWavelengths = (PFN_DriverConfigureWavelengths)GetProcAddress(m_hDll, "DriverConfigureWavelengths");
        pfnConfigureChannels = (PFN_DriverConfigureChannels)GetProcAddress(m_hDll, "DriverConfigureChannels");
        pfnTakeReferenceOnRoutes = (PFN_DriverTakeReferenceOnRoutes)GetProcAddress(m_hDll, "DriverTakeReferenceOnRoutes");
        pfnTakeMeasurement = (PFN_DriverTakeMeasurement)GetProcAddress(m_hDll, "DriverTakeMeasurement");
        pfnGetResults = (PFN_DriverGetResults)GetProcAddress(m_hDll, "DriverGetResults");
        pfnGetLastFailedChannel = (PFN_DriverGetLastFailedChannel)GetProcAddress(m_hDll, "DriverGetLastFailedChannel");
        pfnBindRemoteDetector = (PFN_DriverBindRemoteDetector)GetProcAddress(m_hDll, "DriverBindRemoteDetector");
        pfnSetChannelRouteMode = (PFN_DriverSetChannelRouteMode)GetProcAddress(m_hDll, "DriverSetChannelRouteMode");
        pfnGetDeviceInfo = (PFN_DriverGetDeviceInfo)GetProcAddress(m_hDll, "DriverGetDeviceInfo");
        pfnCheckError = (PFN_DriverCheckError)GetProcAddress(m_hDll, "DriverCheckError");
        pfnSetLogCallback = (PFN_DriverSetLogCallback)GetProcAddress(m_hDll, "DriverSetLogCallback");
        pfnEnumerateVisaResources = (PFN_EnumerateVisaResources)GetProcAddress(m_hDll, "EnumerateVisaResources");

        if (!pfnCreateDriverEx || !pfnDestroyDriver || !pfnConnect || !pfnDisconnect ||
            !pfnInitialize || !pfnConfigureWavelengths || !pfnConfigureChannels ||
            !pfnTakeReferenceOnRoutes || !pfnTakeMeasurement || !pfnGetResults ||
            !pfnGetLastFailedChannel || !pfnBindRemoteDetector || !pfnSetChannelRouteMode)
        {
            UnloadDll();
            return false;
        }
        return true;
    }

    void UnloadDll()
    {
        DisconnectAndDestroy();
        if (m_hDll)
        {
            FreeLibrary(m_hDll);
            m_hDll = NULL;
        }
        pfnCreateDriverEx = NULL; pfnDestroyDriver = NULL;
        pfnConnect = NULL; pfnDisconnect = NULL; pfnInitialize = NULL; pfnIsConnected = NULL;
        pfnConfigureWavelengths = NULL; pfnConfigureChannels = NULL;
        pfnTakeReferenceOnRoutes = NULL; pfnTakeMeasurement = NULL; pfnGetResults = NULL;
        pfnGetLastFailedChannel = NULL; pfnBindRemoteDetector = NULL;
        pfnSetChannelRouteMode = NULL; pfnGetDeviceInfo = NULL; pfnCheckError = NULL;
        pfnSetLogCallback = NULL; pfnEnumerateVisaResources = NULL;
    }

    bool IsLoaded() const { return m_hDll != NULL; }
    bool IsConnected() const
    {
        return m_hDriver && pfnIsConnected && pfnIsConnected(m_hDriver);
    }

    void SetLogCallback(PFN_DriverLogCallback cb)
    {
        if (pfnSetLogCallback) pfnSetLogCallback(cb);
    }

    bool ConnectUsb(const char* visaAddressOrEmpty)
    {
        DisconnectAndDestroy();
        // COMM_USB = 2
        m_hDriver = pfnCreateDriverEx("santec", visaAddressOrEmpty ? visaAddressOrEmpty : "", 0, 0, 2);
        if (!m_hDriver) return false;
        if (!pfnConnect(m_hDriver))
        {
            pfnDestroyDriver(m_hDriver);
            m_hDriver = NULL;
            return false;
        }
        if (!pfnInitialize(m_hDriver))
        {
            pfnDisconnect(m_hDriver);
            pfnDestroyDriver(m_hDriver);
            m_hDriver = NULL;
            return false;
        }
        return true;
    }

    void DisconnectAndDestroy()
    {
        if (m_hDriver)
        {
            if (pfnDisconnect) pfnDisconnect(m_hDriver);
            if (pfnDestroyDriver) pfnDestroyDriver(m_hDriver);
            m_hDriver = NULL;
        }
    }

    bool PrepareStationRoutes(int fiberCount, const char* preferredDetectorSerial)
    {
        if (!m_hDriver) return false;
        if (!pfnBindRemoteDetector(m_hDriver, preferredDetectorSerial))
            return false;
        if (!pfnSetChannelRouteMode(m_hDriver, 1, 1)) // external SW1
            return false;
        double wl[2] = { 1310.0, 1550.0 };
        if (!pfnConfigureWavelengths(m_hDriver, wl, 2))
            return false;
        std::vector<int> ch(static_cast<size_t>(fiberCount));
        for (int i = 0; i < fiberCount; ++i)
            ch[static_cast<size_t>(i)] = i + 1;
        return pfnConfigureChannels(m_hDriver, &ch[0], fiberCount) != FALSE;
    }

    bool TakeReferenceOnRoutes()
    {
        return m_hDriver && pfnTakeReferenceOnRoutes(m_hDriver, FALSE, 0.0, 0.0);
    }

    bool TakeMeasurement()
    {
        return m_hDriver && pfnTakeMeasurement(m_hDriver);
    }

    int GetLastFailedChannel()
    {
        return m_hDriver && pfnGetLastFailedChannel ? pfnGetLastFailedChannel(m_hDriver) : 0;
    }

    int GetResults(SantecRLM::CMeasurementResult* buf, int maxCount)
    {
        if (!m_hDriver || !buf || maxCount <= 0) return 0;
        return pfnGetResults(m_hDriver, buf, maxCount);
    }

    std::string GetLastErrorMessage()
    {
        if (!m_hDriver || !pfnCheckError) return std::string();
        char msg[512] = {};
        pfnCheckError(m_hDriver, msg, sizeof(msg));
        return std::string(msg);
    }

private:
    HMODULE m_hDll;
    HANDLE m_hDriver;
    PFN_CreateDriverEx pfnCreateDriverEx;
    PFN_DestroyDriver pfnDestroyDriver;
    PFN_DriverConnect pfnConnect;
    PFN_DriverDisconnect pfnDisconnect;
    PFN_DriverInitialize pfnInitialize;
    PFN_DriverIsConnected pfnIsConnected;
    PFN_DriverConfigureWavelengths pfnConfigureWavelengths;
    PFN_DriverConfigureChannels pfnConfigureChannels;
    PFN_DriverTakeReferenceOnRoutes pfnTakeReferenceOnRoutes;
    PFN_DriverTakeMeasurement pfnTakeMeasurement;
    PFN_DriverGetResults pfnGetResults;
    PFN_DriverGetLastFailedChannel pfnGetLastFailedChannel;
    PFN_DriverBindRemoteDetector pfnBindRemoteDetector;
    PFN_DriverSetChannelRouteMode pfnSetChannelRouteMode;
    PFN_DriverGetDeviceInfo pfnGetDeviceInfo;
    PFN_DriverCheckError pfnCheckError;
    PFN_DriverSetLogCallback pfnSetLogCallback;
    PFN_EnumerateVisaResources pfnEnumerateVisaResources;
};
