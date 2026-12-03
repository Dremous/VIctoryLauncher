#include "pch.h"
#include "Core/Paths.h"
#include "Core/Util.h"

namespace VictoryLauncher::Core
{
    std::wstring StateDirectory()
    {
        // Portable layout: every launcher-owned file lives beside the exe.
        return JoinPath(LauncherDirectory(), L"VictoryLauncher.runtime\\data");
    }

    std::wstring StateFile()
    {
        return JoinPath(StateDirectory(), L"state.json");
    }

    std::wstring PortWatchCacheFile()
    {
        return JoinPath(StateDirectory(), L"portwatch.json");
    }

    std::wstring RuntimeInstallDirectory()
    {
        return JoinPath(LauncherDirectory(), L"VictoryLauncher.runtime\\runtime");
    }

    std::wstring LauncherDirectory()
    {
        // The single-file stub sets this to the folder the user actually put
        // VictoryLauncher.exe in. The UI itself runs from an unpacked folder
        // under VictoryLauncher.runtime\app, so GetModuleFileName would
        // otherwise point at the runtime copy instead of the game folder.
        std::wstring portable = GetEnv(L"VICTORY_LAUNCHER_DIR");
        if (!portable.empty())
        {
            return portable;
        }
        wchar_t buffer[MAX_PATH * 2]{};
        GetModuleFileNameW(nullptr, buffer, static_cast<DWORD>(std::size(buffer)));
        return ParentDirectory(buffer);
    }

    std::wstring LauncherExecutable()
    {
        // The stub passes the exact single-file exe path, which matters when
        // the user renamed VictoryLauncher.exe. Fall back to the canonical
        // name for older stubs that do not set VICTORY_LAUNCHER_EXE yet.
        std::wstring explicitPath = GetEnv(L"VICTORY_LAUNCHER_EXE");
        if (!explicitPath.empty() && FileExists(explicitPath))
        {
            return explicitPath;
        }
        return JoinPath(LauncherDirectory(), L"VictoryLauncher.exe");
    }

    std::wstring DefaultVictoryHome()
    {
        // Ignore a stray process-level VICTORY_HOME here: the portable default
        // must stay beside the exe. A user-chosen path in state.json still wins
        // and is forwarded by BuildEnvironmentBlock.
        return JoinPath(LauncherDirectory(), L"VictoryLauncher.runtime\\victory-home");
    }

    std::wstring GuessRuntimePath(const std::wstring& gameDir, const std::wstring& savedPath)
    {
        std::vector<std::wstring> candidates;
        if (!savedPath.empty())
        {
            candidates.push_back(savedPath);
        }
        candidates.push_back(JoinPath(RuntimeInstallDirectory(), L"victory.exe"));
        if (!gameDir.empty())
        {
            candidates.push_back(JoinPath(gameDir, L"victory.exe"));
        }
        candidates.push_back(JoinPath(LauncherDirectory(), L"victory.exe"));
        candidates.push_back(JoinPath(GetEnv(L"USERPROFILE"), L"Downloads\\victory.exe"));
        for (const auto& candidate : candidates)
        {
            if (FileExists(candidate))
            {
                return candidate;
            }
        }
        return savedPath;
    }

    std::wstring GameExeInDirectory(const std::wstring& gameDir)
    {
        if (gameDir.empty())
        {
            return {};
        }
        std::wstring path = JoinPath(gameDir, L"game_scarlett_master.exe");
        return FileExists(path) ? path : std::wstring{};
    }

    std::wstring RuntimeBesideGame(const std::wstring& gameDir)
    {
        std::wstring path = JoinPath(gameDir, L"victory.exe");
        return FileExists(path) ? path : std::wstring{};
    }

    std::wstring MenuFilePath(const std::wstring& victoryHome)
    {
        std::wstring home = victoryHome.empty() ? DefaultVictoryHome() : victoryHome;
        return JoinPath(home, L"victory-settings.txt");
    }
}
