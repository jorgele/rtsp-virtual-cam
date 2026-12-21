#include "Log.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <mutex>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <share.h>
#include "WinUtil.h"
#endif

namespace rvc
{
    namespace
    {
        std::mutex g_lock;
        FILE* g_file = nullptr;
        bool g_stderr = false;
    }

    void SetLogFile(const std::string& path)
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (g_file)
        {
            fclose(g_file);
            g_file = nullptr;
        }
        if (path.empty())
            return;
#ifdef _WIN32
        std::wstring wpath = Utf8ToWide(path);
        WIN32_FILE_ATTRIBUTE_DATA data{};
        bool big = GetFileAttributesExW(wpath.c_str(), GetFileExInfoStandard, &data) &&
                   (data.nFileSizeHigh > 0 || data.nFileSizeLow > 2 * 1024 * 1024);
        g_file = _wfsopen(wpath.c_str(), big ? L"w" : L"a", _SH_DENYNO);
#else
        g_file = fopen(path.c_str(), "a");
#endif
    }

    void SetLogToStderr(bool value)
    {
        g_stderr = value;
    }

    void Log(const char* format, ...)
    {
        char msg[2048];
        va_list args;
        va_start(args, format);
        vsnprintf(msg, sizeof(msg), format, args);
        va_end(args);

        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        int ms = (int)(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
        unsigned long pid = GetCurrentProcessId();
#else
        localtime_r(&t, &tm);
        unsigned long pid = 0;
#endif
        char line[2200];
        snprintf(line, sizeof(line), "%04d-%02d-%02d %02d:%02d:%02d.%03d [%lu] %s\n",
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, ms, pid, msg);

        std::lock_guard<std::mutex> lock(g_lock);
#ifdef _WIN32
        OutputDebugStringW(Utf8ToWide(std::string("RtspVirtualCam: ") + line).c_str());
#endif
        if (g_stderr)
            fputs(line, stderr);
        if (g_file)
        {
            fputs(line, g_file);
            fflush(g_file);
        }
    }
}
