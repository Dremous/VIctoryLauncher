#pragma once
#include "pch.h"

#include <string_view>

namespace VictoryLauncher::Core
{
    // Diagnostics log shared by the single-file stub and the WinUI process.
    // Lives in <launcher>\VictoryLauncher.runtime\log\launcher.log so it
    // survives launcher updates and is easy to ask a user for.
    std::wstring LauncherLogDirectory();
    std::wstring LauncherLogFile();

    void InitializeLogging(std::wstring_view directory, std::wstring_view appVersion);
    void InstallCrashHandlers();

    void LogInfo(std::wstring_view message);
    void LogWarn(std::wstring_view message);
    void LogError(std::wstring_view message);
    void LogException(std::wstring_view context, winrt::hresult_error const& error);
    void LogCrash(std::wstring_view message);
}
