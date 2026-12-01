#include "stdafx.h"
#include "PolarityLogger.h"
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <mutex>

namespace PolarityLog
{
namespace
{
std::mutex g_mutex;
SP_LogCallback g_callback = nullptr;
std::string g_logPath;

const char* LevelName(int level)
{
    switch (level)
    {
    case SP_LOG_DEBUG: return "DEBUG";
    case SP_LOG_INFO: return "INFO";
    case SP_LOG_WARNING: return "WARN";
    case SP_LOG_ERROR: return "ERROR";
    default: return "?";
    }
}

void EnsureLogPathLocked()
{
    if (!g_logPath.empty())
        return;
    char tempDir[MAX_PATH] = {};
    DWORD n = ::GetEnvironmentVariableA("TEMP", tempDir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH)
        strncpy_s(tempDir, "C:\\Temp", _TRUNCATE);
    std::string dir = std::string(tempDir) + "\\UDL.SantecPolarity";
    ::CreateDirectoryA(dir.c_str(), NULL);
    g_logPath = dir + "\\session.log";
}
} // namespace

void SetCallback(SP_LogCallback callback)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_callback = callback;
}

SP_LogCallback GetCallback()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_callback;
}

std::string GetSessionLogPath()
{
    std::lock_guard<std::mutex> lock(g_mutex);
    EnsureLogPathLocked();
    return g_logPath;
}

void Write(int level, const char* source, const char* message)
{
    if (!message)
        message = "";
    if (!source || !source[0])
        source = "SP";

    time_t now = time(nullptr);
    struct tm tmNow = {};
    localtime_s(&tmNow, &now);
    char timeBuf[32] = {};
    strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%d %H:%M:%S", &tmNow);

    char line[2400] = {};
    _snprintf_s(line, sizeof(line), _TRUNCATE, "%s [%s] %s: %s\n",
        timeBuf, LevelName(level), source, message);

    SP_LogCallback cb = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        EnsureLogPathLocked();
        cb = g_callback;
        std::ofstream ofs(g_logPath, std::ios::out | std::ios::app | std::ios::binary);
        if (ofs)
            ofs.write(line, static_cast<std::streamsize>(strlen(line)));
    }

    OutputDebugStringA(line);

    if (cb)
        cb(level, source, message);
}

void Infof(const char* source, const char* fmt, ...)
{
    char buf[2048];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Write(SP_LOG_INFO, source, buf);
}

void Warnf(const char* source, const char* fmt, ...)
{
    char buf[2048];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Write(SP_LOG_WARNING, source, buf);
}

void Errorf(const char* source, const char* fmt, ...)
{
    char buf[2048];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Write(SP_LOG_ERROR, source, buf);
}
} // namespace PolarityLog
