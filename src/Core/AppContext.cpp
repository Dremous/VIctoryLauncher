#include "pch.h"
#include "Core/AppContext.h"
#include "Core/F1Settings.h"
#include "Core/Hash.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/Util.h"

#include <iomanip>
#include <locale>

namespace VictoryLauncher::Core
{
    namespace
    {
        struct CaseInsensitiveLess
        {
            bool operator()(const std::wstring& left, const std::wstring& right) const
            {
                return _wcsicmp(left.c_str(), right.c_str()) < 0;
            }
        };

        std::wstring FormatNumber(double value)
        {
            std::wostringstream stream;
            stream.imbue(std::locale::classic());
            stream << std::setprecision(6) << value;
            return Trim(stream.str());
        }

        std::wstring DllsText(const GraphicsConfig& graphics)
        {
            return Fmt(L"%ls", graphics.dlss.c_str());
        }

        struct WindowSearch
        {
            DWORD pid = 0;
            HWND window = nullptr;
        };

        BOOL CALLBACK FindProcessWindow(HWND hwnd, LPARAM parameter)
        {
            auto* search = reinterpret_cast<WindowSearch*>(parameter);
            if (!IsWindowVisible(hwnd))
            {
                return TRUE;
            }
            DWORD pid = 0;
            GetWindowThreadProcessId(hwnd, &pid);
            if (pid != search->pid)
            {
                return TRUE;
            }
            RECT rect{};
            GetWindowRect(hwnd, &rect);
            if (rect.right - rect.left < 320 || rect.bottom - rect.top < 240)
            {
                return TRUE;
            }
            LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
            if ((style & WS_CHILD) != 0)
            {
                return TRUE;
            }
            search->window = hwnd;
            return FALSE;
        }

        void ForceBorderless(HWND window)
        {
            LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
            style &= ~(WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);
            style |= WS_POPUP | WS_VISIBLE;
            SetWindowLongPtrW(window, GWL_STYLE, style);

            HMONITOR monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
            MONITORINFO info{};
            info.cbSize = sizeof(info);
            if (GetMonitorInfoW(monitor, &info))
            {
                SetWindowPos(window, HWND_TOP,
                             info.rcMonitor.left, info.rcMonitor.top,
                             info.rcMonitor.right - info.rcMonitor.left,
                             info.rcMonitor.bottom - info.rcMonitor.top,
                             SWP_FRAMECHANGED | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
            }
        }

        void WatchForBorderless(DWORD pid)
        {
            for (int attempt = 0; attempt < 240; ++attempt)
            {
                WindowSearch search;
                search.pid = pid;
                EnumWindows(FindProcessWindow, reinterpret_cast<LPARAM>(&search));
                if (search.window)
                {
                    ForceBorderless(search.window);
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
            }
        }
    }

    std::wstring LegacyLauncherDirectory()
    {
        return JoinPath(LocalAppDataDirectory(), L"VictoryLauncher");
    }

    void MigrateLegacyPortableData()
    {
        const std::wstring legacyDirectory = LegacyLauncherDirectory();
        const std::wstring legacyState = JoinPath(legacyDirectory, L"state.json");
        if (!FileExists(StateFile()) && FileExists(legacyState))
        {
            EnsureDirectory(StateDirectory());
            if (CopyFileW(legacyState.c_str(), StateFile().c_str(), FALSE))
            {
                LogInfo(L"Migrated legacy state.json to " + StateFile());
            }
            else
            {
                LogWarn(L"Could not migrate legacy state.json, error " + std::to_wstring(GetLastError()));
            }
        }

        const std::wstring legacyRuntime = JoinPath(legacyDirectory, L"runtime\\victory.exe");
        const std::wstring portableRuntime = JoinPath(RuntimeInstallDirectory(), L"victory.exe");
        if (!FileExists(portableRuntime) && FileExists(legacyRuntime))
        {
            EnsureDirectory(RuntimeInstallDirectory());
            if (CopyFileW(legacyRuntime.c_str(), portableRuntime.c_str(), FALSE))
            {
                LogInfo(L"Migrated legacy runtime victory.exe to " + portableRuntime);
            }
            else
            {
                LogWarn(L"Could not migrate legacy runtime victory.exe, error " + std::to_wstring(GetLastError()));
            }
        }
    }

    void MigrateLegacyVictoryHome(const AppState& state)
    {
        if (!state.victoryHome.empty())
        {
            return;
        }
        const std::wstring target = MenuFilePath({});
        const std::wstring legacy = JoinPath(LocalAppDataDirectory(), L"victory\\victory-settings.txt");
        if (FileExists(target) || !FileExists(legacy))
        {
            return;
        }
        EnsureDirectory(ParentDirectory(target));
        if (CopyFileW(legacy.c_str(), target.c_str(), FALSE))
        {
            LogInfo(L"Migrated legacy victory-settings.txt to " + target);
        }
        else
        {
            LogWarn(L"Could not migrate legacy victory-settings.txt, error " + std::to_wstring(GetLastError()));
        }
    }

    AppContext& AppContext::Get()
    {
        static AppContext context;
        return context;
    }

    void AppContext::Initialize()
    {
        LogInfo(L"AppContext::Initialize, state file " + StateFile());
        MigrateLegacyPortableData();
        state_ = LoadState(StateFile());
        const std::wstring legacyRuntimeDir = JoinPath(LegacyLauncherDirectory(), L"runtime") + L"\\";
        const std::wstring portableRuntime = JoinPath(RuntimeInstallDirectory(), L"victory.exe");
        if (StartsWithInsensitive(state_.runtimePath, legacyRuntimeDir) && FileExists(portableRuntime))
        {
            state_.runtimePath = portableRuntime;
            LogInfo(L"Rewrote legacy runtime path to " + portableRuntime);
        }
        MigrateLegacyVictoryHome(state_);
        LogInfo(L"State loaded: gameDir=" + state_.gameDir + L", runtimePath=" + state_.runtimePath);

        // Portable use: when the launcher exe sits in the game folder, that
        // folder wins over a stale saved path (unless the saved path still
        // contains a valid game executable).
        const std::wstring launcherDir = LauncherDirectory();
        if (!launcherDir.empty() && !GameExeInDirectory(launcherDir).empty())
        {
            if (state_.gameDir.empty() || GameExeInDirectory(state_.gameDir).empty())
            {
                state_.gameDir = launcherDir;
            }
        }

        state_.runtimePath = GuessRuntimePath(state_.gameDir, state_.runtimePath);
        if (state_.gameDir.empty() && !state_.runtimePath.empty())
        {
            std::wstring beside = ParentDirectory(state_.runtimePath);
            if (!GameExeInDirectory(beside).empty())
            {
                state_.gameDir = beside;
            }
        }
        if (state_.runtimePath.empty() && !state_.gameDir.empty())
        {
            state_.runtimePath = RuntimeBesideGame(state_.gameDir);
        }
        system_ = ProbeSystem();
        RefreshRuntime();
        LogInfo(L"Runtime resolved: found=" + std::to_wstring(runtime_.found ? 1 : 0) +
                L", path=" + runtime_.path + L", bytes=" + std::to_wstring(runtime_.bytes) +
                L", build=" + runtime_.buildTime + L", tag=" + runtime_.tag);
        if (!Save())
        {
            LogWarn(L"Failed to persist state on initialize: " + StateFile());
        }
    }

    bool AppContext::Save()
    {
        bool ok = SaveState(StateFile(), state_);
        if (!ok)
        {
            LogWarn(L"Failed to save state: " + StateFile());
        }
        return ok;
    }

    void AppContext::SetRuntimePath(const std::wstring& path)
    {
        state_.runtimePath = path;
        state_.installedTag.clear();
        state_.installedSha256.clear();
        state_.installedAt.clear();
        if (state_.gameDir.empty() && !path.empty())
        {
            std::wstring beside = ParentDirectory(path);
            if (!GameExeInDirectory(beside).empty())
            {
                state_.gameDir = beside;
            }
        }
        RefreshRuntime();
        Save();
    }

    void AppContext::SetGameDirectory(const std::wstring& directory)
    {
        state_.gameDir = directory;
        if (state_.runtimePath.empty())
        {
            state_.runtimePath = RuntimeBesideGame(directory);
        }
        RefreshRuntime();
        Save();
    }

    void AppContext::RefreshRuntime()
    {
        runtime_ = RuntimeInfo{};
        if (state_.runtimePath.empty() || !FileExists(state_.runtimePath))
        {
            return;
        }
        runtime_.found = true;
        runtime_.path = state_.runtimePath;
        runtime_.bytes = FileSize(state_.runtimePath);
        ReadPeBuildTime(state_.runtimePath, runtime_.buildTime);
        runtime_.sha256 = Sha256File(state_.runtimePath);
        LogInfo(L"Runtime SHA-256 " + runtime_.sha256 + L" for " + state_.runtimePath);
        if (!state_.installedSha256.empty() && _wcsicmp(runtime_.sha256.c_str(), state_.installedSha256.c_str()) == 0)
        {
            runtime_.tag = state_.installedTag;
        }
        else if (!state_.installedTag.empty() && !state_.installedSha256.empty())
        {
            runtime_.tag = L"本地构建";
        }
        else if (!state_.installedTag.empty())
        {
            runtime_.tag = state_.installedTag;
        }
    }

    std::wstring AppContext::GameExe() const
    {
        return GameExeInDirectory(state_.gameDir);
    }

    bool AppContext::CanLaunch() const
    {
        return runtime_.found && !GameExe().empty();
    }

    std::wstring AppContext::ProfileSummary() const
    {
        const GraphicsConfig& graphics = state_.graphics;
        std::wstring console = graphics.seriesS ? L"Series S" : L"Series X";
        std::wstring resolution = graphics.seriesS ? graphics.seriesSResolution : graphics.resolution;
        std::wstring dlss;
        if (graphics.dlss == L"off")
        {
            dlss = L"DLSS 关";
        }
        else if (graphics.dlss == L"dlaa")
        {
            dlss = L"DLAA";
        }
        else if (graphics.dlss == L"quality")
        {
            dlss = L"DLSS 质量";
        }
        else if (graphics.dlss == L"balanced")
        {
            dlss = L"DLSS 平衡";
        }
        else if (graphics.dlss == L"performance")
        {
            dlss = L"DLSS 性能";
        }
        else if (graphics.dlss == L"ultraperformance")
        {
            dlss = L"DLSS 超性能";
        }
        else
        {
            dlss = graphics.dlss;
        }
        std::wstring frameGeneration = graphics.frameGeneration > 1 ? Fmt(L"补帧 %d×", graphics.frameGeneration) : L"补帧关";
        std::wstring display = resolution;
        if (!graphics.seriesS)
        {
            if (display == L"1080to1440")
            {
                display = L"1080p→1440p";
            }
            else if (display == L"1080to4k")
            {
                display = L"1080p→4K";
            }
            else if (display == L"4k")
            {
                display = L"4K";
            }
        }
        return Fmt(L"%ls · %ls · %ls · %ls", console.c_str(), display.c_str(), dlss.c_str(), frameGeneration.c_str());
    }

    std::wstring AppContext::RuntimeVersionLabel() const
    {
        if (!runtime_.found)
        {
            return L"未找到 victory.exe";
        }
        if (!runtime_.tag.empty())
        {
            return runtime_.tag;
        }
        return L"本地构建";
    }

    std::wstring AppContext::BuildArguments(bool preload) const
    {
        const GraphicsConfig& graphics = state_.graphics;
        std::wstring arguments;
        std::wstring game = GameExe();
        if (game.empty())
        {
            game = L"game_scarlett_master.exe";
        }
        arguments = (preload ? L"preload " : L"play ") + QuoteArgument(game);
        if (!preload)
        {
            if (graphics.seriesS)
            {
                arguments += L" --series-s";
            }
            else
            {
                std::wstring resolutionArg = graphics.resolution == L"1080to4k" ? L"4k" : graphics.resolution;
                std::wstring dlssArg = graphics.resolution == L"1080to4k" ? L"performance" : graphics.dlss;
                arguments += L" --res " + resolutionArg;
                arguments += L" --dlss " + dlssArg;
            }
            if (graphics.frameGeneration >= 2)
            {
                arguments += Fmt(L" --framegen %d", graphics.frameGeneration);
            }
            arguments += L" --fg-type " + graphics.frameGenerationType;
            arguments += Fmt(L" --fps %d", graphics.fpsCap);
            if (graphics.preloadShaders)
            {
                arguments += L" --preload";
            }
        }

        std::map<std::wstring, std::wstring, CaseInsensitiveLess> switches;
        auto set = [&switches](const wchar_t* name, const std::wstring& value)
        {
            switches[name] = value;
        };
        set(L"VICTORY_FULLSCREEN", graphics.fullscreen ? L"1" : L"0");
        set(L"VICTORY_BVH_BUILDER", graphics.rayTracing ? L"1" : L"0");
        set(L"VICTORY_HW_RT", graphics.hardwareRayTracing ? L"1" : L"0");
        set(L"VICTORY_AMBIENT", graphics.ambientOff ? L"" : FormatNumber(graphics.ambient));
        set(L"VICTORY_SHADOW_LIFT", FormatNumber(graphics.shadowLift));
        if (graphics.textureRoomPercent > 0)
        {
            set(L"VICTORY_TEXTURE_ROOM_PERCENT", Fmt(L"%d", graphics.textureRoomPercent));
        }
        if (graphics.pipelineWorkers > 0)
        {
            set(L"VICTORY_PIPELINE_WORKERS", Fmt(L"%d", graphics.pipelineWorkers));
        }
        if (!graphics.nativeSize.empty())
        {
            set(L"VICTORY_NATIVE_SIZE", graphics.nativeSize);
        }
        set(L"VICTORY_MOVIE_GATE", graphics.movieGate ? L"1" : L"0");
        set(L"VICTORY_MFG_UNLOCKER", graphics.mfgUnlocker ? L"1" : L"0");
        set(L"VICTORY_FORCE_MFG_RTX40", graphics.forceMfg ? L"1" : L"0");
        set(L"VICTORY_FPS_LINE", graphics.fpsLine ? L"1" : L"0");
        set(L"VICTORY_PANEL", graphics.statsPanel ? L"1" : L"0");
        for (const auto& [name, value] : graphics.switches)
        {
            set(name.c_str(), value);
        }

        for (const auto& [name, value] : switches)
        {
            if (name.empty())
            {
                continue;
            }
            arguments += L" --set " + name + L"=" + value;
        }

        std::wstring extra = Trim(graphics.extraArgs);
        if (!extra.empty())
        {
            arguments += L" " + extra;
        }
        return arguments;
    }

    std::wstring AppContext::BuildCommandLine(bool preload) const
    {
        std::wstring runtime = runtime_.found ? runtime_.path : (state_.runtimePath.empty() ? L"victory.exe" : state_.runtimePath);
        return QuoteArgument(runtime) + L" " + BuildArguments(preload);
    }

    std::wstring AppContext::BuildEnvironmentBlock() const
    {
        std::map<std::wstring, std::wstring, CaseInsensitiveLess> overrides;
        // Always forward a concrete VICTORY_HOME. With no explicit choice this
        // is the portable folder beside the exe, so victory.exe writes its
        // settings and logs there instead of %LOCALAPPDATA%\victory.
        overrides[L"VICTORY_HOME"] = state_.victoryHome.empty() ? DefaultVictoryHome() : state_.victoryHome;
        for (const auto& line : SplitLines(state_.graphics.extraEnv))
        {
            size_t equals = line.find(L'=');
            if (equals == std::wstring::npos || equals == 0)
            {
                continue;
            }
            std::wstring name = Trim(line.substr(0, equals));
            std::wstring value = Trim(line.substr(equals + 1));
            if (!name.empty())
            {
                overrides[name] = value;
            }
        }

        std::vector<std::wstring> entries;
        LPWCH block = GetEnvironmentStringsW();
        if (block)
        {
            for (LPWCH cursor = block; *cursor; cursor += wcslen(cursor) + 1)
            {
                std::wstring entry(cursor);
                if (entry.empty())
                {
                    continue;
                }
                size_t equals = entry.find(L'=');
                std::wstring name = equals == std::wstring::npos ? entry : entry.substr(0, equals);
                if (equals == 0)
                {
                    entries.push_back(entry);
                    continue;
                }
                overrides.erase(name);
                entries.push_back(entry);
            }
            FreeEnvironmentStringsW(block);
        }
        for (const auto& [name, value] : overrides)
        {
            entries.push_back(name + L"=" + value);
        }
        std::wstring result;
        for (const auto& entry : entries)
        {
            result += entry;
            result.push_back(L'\0');
        }
        result.push_back(L'\0');
        return result;
    }

    bool AppContext::SyncF1Settings(std::wstring& error)
    {
        if (!state_.graphics.syncF1)
        {
            return true;
        }
        const GraphicsConfig& graphics = state_.graphics;
        std::map<std::wstring, std::wstring> updates;
        updates[L"VICTORY_MENU_CONSOLE"] = graphics.seriesS ? L"series-s" : L"series-x";
        updates[L"VICTORY_MENU_RES"] = graphics.resolution == L"1080to4k" ? L"4k" : graphics.resolution;
        updates[L"VICTORY_MENU_S_RES"] = graphics.seriesSResolution;
        updates[L"VICTORY_MENU_DLSS"] = graphics.resolution == L"1080to4k" ? L"performance" : graphics.dlss;
        updates[L"VICTORY_MENU_FRAMEGEN"] = Fmt(L"%d", graphics.frameGeneration);
        updates[L"VICTORY_MENU_FG_TYPE"] = graphics.frameGenerationType;
        updates[L"VICTORY_MENU_FPS"] = Fmt(L"%d", graphics.fpsCap);
        updates[L"VICTORY_FULLSCREEN"] = graphics.fullscreen ? L"1" : L"";
        updates[L"VICTORY_BVH_BUILDER"] = graphics.rayTracing ? L"1" : L"";
        updates[L"VICTORY_HW_RT"] = graphics.hardwareRayTracing ? L"1" : L"";
        updates[L"VICTORY_AMBIENT"] = graphics.ambientOff ? L"" : FormatNumber(graphics.ambient);
        updates[L"VICTORY_SHADOW_LIFT"] = FormatNumber(graphics.shadowLift);
        updates[L"VICTORY_MOVIE_GATE"] = graphics.movieGate ? L"1" : L"";
        updates[L"VICTORY_MFG_UNLOCKER"] = graphics.mfgUnlocker ? L"1" : L"";
        updates[L"VICTORY_FORCE_MFG_RTX40"] = graphics.forceMfg ? L"1" : L"";
        updates[L"VICTORY_FPS_LINE"] = graphics.fpsLine ? L"1" : L"0";
        updates[L"VICTORY_PANEL"] = graphics.statsPanel ? L"1" : L"0";

        // The F1 page keeps most rows in the generic --set map. Write those
        // into victory-settings.txt as well, otherwise a value saved earlier
        // by the game's own F1 menu would override the launcher on next start.
        std::set<std::wstring> managed;
        for (const auto& [name, value] : updates)
        {
            managed.insert(ToLower(name));
        }
        for (const auto& [name, value] : graphics.switches)
        {
            if (StartsWithInsensitive(name, L"VICTORY_") && managed.insert(ToLower(name)).second)
            {
                updates[name] = value;
            }
        }

        std::wstring menuPath = MenuFilePath(state_.victoryHome);
        EnsureDirectory(ParentDirectory(menuPath));
        if (!WriteF1Settings(menuPath, updates, error))
        {
            return false;
        }
        return true;
    }

    bool AppContext::RunTool(const std::wstring& arguments, std::wstring& error)
    {
        error.clear();
        if (!runtime_.found)
        {
            error = L"还没有选择 victory.exe。";
            return false;
        }
        std::wstring commandLine = QuoteArgument(runtime_.path) + L" " + arguments;
        LogInfo(L"RunTool: " + commandLine);
        std::wstring environment = BuildEnvironmentBlock();
        std::wstring workingDirectory = ParentDirectory(runtime_.path);
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(runtime_.path.c_str(), commandLine.data(), nullptr, nullptr, FALSE,
                            CREATE_NEW_CONSOLE | CREATE_UNICODE_ENVIRONMENT, environment.data(),
                            workingDirectory.c_str(), &startup, &process))
        {
            error = Fmt(L"启动失败（错误 %lu）：%ls", GetLastError(), commandLine.c_str());
            LogError(L"RunTool failed: " + error);
            return false;
        }
        LogInfo(L"RunTool started, pid " + std::to_wstring(process.dwProcessId));
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return true;
    }

    bool AppContext::Launch(bool preload, std::wstring& error)
    {
        error.clear();
        {
            std::lock_guard<std::mutex> lock(processMutex_);
            if (process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT)
            {
                error = L"游戏正在运行。";
                return false;
            }
            if (process_)
            {
                CloseHandle(process_);
                process_ = nullptr;
            }
        }
        if (!runtime_.found)
        {
            error = L"还没有选择 victory.exe。";
            return false;
        }
        if (!preload && GameExe().empty())
        {
            error = L"游戏目录里没有 game_scarlett_master.exe。请选择包含游戏本体的目录。";
            return false;
        }
        if (!preload)
        {
            std::wstring syncError;
            if (!SyncF1Settings(syncError) && !syncError.empty())
            {
                error = L"无法同步 F1 设置：" + syncError;
                LogError(L"Launch failed while syncing F1 settings: " + syncError);
                return false;
            }
            LogInfo(L"F1 settings synchronized");
        }

        std::wstring commandLine = BuildCommandLine(preload);
        LogInfo(L"Launch command: " + commandLine);
        std::wstring environment = BuildEnvironmentBlock();
        std::wstring workingDirectory = ParentDirectory(runtime_.path);
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        DWORD flags = CREATE_NEW_CONSOLE | CREATE_UNICODE_ENVIRONMENT;
        if (!CreateProcessW(runtime_.path.c_str(), commandLine.data(), nullptr, nullptr, FALSE, flags, environment.data(), workingDirectory.c_str(), &startup, &process))
        {
            error = Fmt(L"启动失败（错误 %lu）：%ls", GetLastError(), commandLine.c_str());
            LogError(L"Launch failed: " + error);
            return false;
        }
        LogInfo(L"Game launched, pid " + std::to_wstring(process.dwProcessId) +
                L", working dir " + workingDirectory);
        CloseHandle(process.hThread);
        {
            std::lock_guard<std::mutex> lock(processMutex_);
            process_ = process.hProcess;
            processId_ = process.dwProcessId;
        }
        if (!preload && state_.graphics.fullscreen && state_.graphics.forceBorderless)
        {
            DWORD pid = process.dwProcessId;
            std::thread([pid]() { WatchForBorderless(pid); }).detach();
        }
        return true;
    }

    bool AppContext::IsGameRunning() const
    {
        std::lock_guard<std::mutex> lock(processMutex_);
        return process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT;
    }

    DWORD AppContext::LastProcessId() const
    {
        std::lock_guard<std::mutex> lock(processMutex_);
        return processId_;
    }
}
