#pragma once

#include "SPTypes.h"
#include <string>

// 极性驱动过程日志：回调 + %TEMP%\UDL.SantecPolarity\session.log

enum SP_LogLevel
{
    SP_LOG_DEBUG = 0,
    SP_LOG_INFO = 1,
    SP_LOG_WARNING = 2,
    SP_LOG_ERROR = 3
};

namespace PolarityLog
{
void SetCallback(SP_LogCallback callback);
SP_LogCallback GetCallback();

void Write(int level, const char* source, const char* message);
void Infof(const char* source, const char* fmt, ...);
void Warnf(const char* source, const char* fmt, ...);
void Errorf(const char* source, const char* fmt, ...);

// 确保目录存在，返回 session.log 完整路径（UTF-8 / ANSI 路径）
std::string GetSessionLogPath();
}
