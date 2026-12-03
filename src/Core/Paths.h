#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    std::wstring StateDirectory();
    std::wstring StateFile();
    std::wstring PortWatchCacheFile();
    std::wstring RuntimeInstallDirectory();
    std::wstring LauncherDirectory();
    std::wstring LauncherExecutable();
    std::wstring DefaultVictoryHome();

    std::wstring GuessRuntimePath(const std::wstring& gameDir, const std::wstring& savedPath);
    std::wstring GameExeInDirectory(const std::wstring& gameDir);
    std::wstring RuntimeBesideGame(const std::wstring& gameDir);
    std::wstring MenuFilePath(const std::wstring& victoryHome);
}
