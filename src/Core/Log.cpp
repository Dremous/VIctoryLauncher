#include "pch.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/Util.h"

#include <exception>
#include <filesystem>

namespace VictoryLauncher::Core
{
    namespace
    {
        constexpr uint64_t kMaxLogBytes = 2ull * 1024ull * 1024ull;

        std::mutex g_logMutex;
        std::wstring g_logDirectory;
        std::wstring g_logFile;
        bool g_logReady = false;

        std::wstring LogTimestamp()
        {
            SYSTEMTIME time{};
            GetLocalTime(&time);
            wchar_t buffer[64]{};
            swprintf_s(buffer, L"%04u-%02u-%02u %02u:%02u:%02u.%03u",
                       time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute,
                       time.wSecond, time.wMilliseconds);
            return buffer;
        }

        void RotateIfNeeded()
        {
            std::error_code error;
            if (!std::filesystem::exists(g_logFile, error))
            {
                return;
            }
            const auto size = std::filesystem::file_size(g_logFile, error);
            if (error || size < kMaxLogBytes)
            {
                return;
            }

            std::wstring oldest = JoinPath(g_logDirectory, L"launcher.4.log");
            std::filesystem::remove(oldest, error);
            for (int index = 3; index >= 1; --index)
            {
                std::wstring from = JoinPath(g_logDirectory, Fmt(L"launcher.%d.log", index));
                std::wstring to = JoinPath(g_logDirectory, Fmt(L"launcher.%d.log", index + 1));
                if (std::filesystem::exists(from, error))
                {
                    std::filesystem::remove(to, error);
                    std::filesystem::rename(from, to, error);
                }
            }
            std::filesystem::remove(JoinPath(g_logDirectory, L"launcher.1.log"), error);
            std::filesystem::rename(g_logFile, JoinPath(g_logDirectory, L"launcher.1.log"), error);
        }

        void AppendLineLocked(std::wstring_view level, std::wstring_view message)
        {
            if (!g_logReady)
            {
                return;
            }
            try
            {
                EnsureDirectory(g_logDirectory);
                RotateIfNeeded();

                std::filesystem::path path(g_logFile);
                std::ofstream stream(path, std::ios::binary | std::ios::app);
                if (!stream)
                {
                    return;
                }
                std::wstring line = LogTimestamp() + L" [" + std::wstring(level) + L"] [tid " +
                                    std::to_wstring(GetCurrentThreadId()) + L"] " +
                                    std::wstring(message) + L"\r\n";
                std::string utf8 = Utf8FromWide(line);
                stream.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
            }
            catch (...)
            {
            }
        }
    }

    std::wstring LauncherLogDirectory()
    {
        std::wstring directory = GetEnv(L"VICTORY_LAUNCHER_LOG_DIR");
        if (!directory.empty())
        {
            return directory;
        }
        return JoinPath(LauncherDirectory(), L"VictoryLauncher.runtime\\log");
    }

    std::wstring LauncherLogFile()
    {
        return JoinPath(LauncherLogDirectory(), L"launcher.log");
    }

    void InitializeLogging(std::wstring_view directory, std::wstring_view appVersion)
    {
        std::lock_guard lock(g_logMutex);
        g_logDirectory = std::wstring(directory);
        g_logFile = JoinPath(g_logDirectory, L"launcher.log");
        g_logReady = true;

        AppendLineLocked(L"INFO", L"==== VIctory Launcher " + std::wstring(appVersion) + L" starting ====");
        AppendLineLocked(L"INFO", L"process id " + std::to_wstring(GetCurrentProcessId()) +
                                      L", launcher dir " + LauncherDirectory() +
                                      L", log dir " + g_logDirectory);
    }

    void InstallCrashHandlers()
    {
        std::set_terminate([]()
        {
            // Do not take the normal mutex here: termination often happens
            // while a worker already holds it. Best-effort try lock only.
            if (g_logMutex.try_lock())
            {
                AppendLineLocked(L"FATAL", L"std::terminate: unhandled exception in a worker thread");
                g_logMutex.unlock();
            }
            std::_Exit(3);
        });
    }

    void LogInfo(std::wstring_view message)
    {
        std::lock_guard lock(g_logMutex);
        AppendLineLocked(L"INFO", message);
    }

    void LogWarn(std::wstring_view message)
    {
        std::lock_guard lock(g_logMutex);
        AppendLineLocked(L"WARN", message);
    }

    void LogError(std::wstring_view message)
    {
        std::lock_guard lock(g_logMutex);
        AppendLineLocked(L"ERROR", message);
    }

    void LogException(std::wstring_view context, winrt::hresult_error const& error)
    {
        std::lock_guard lock(g_logMutex);
        AppendLineLocked(L"ERROR", std::wstring(context) + L": " + std::wstring(error.message()) +
                                      L" (HRESULT 0x" + Fmt(L"%08X", static_cast<unsigned int>(error.code())) + L")");
    }

    void LogCrash(std::wstring_view message)
    {
        std::lock_guard lock(g_logMutex);
        AppendLineLocked(L"CRASH", message);
    }
}
