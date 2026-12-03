#include "pch.h"
#include "Core/AppContext.h"
#include "Core/Hash.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/PortAdapters.h"
#include "Core/Util.h"

#include <iomanip>
#include <utility>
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

        std::wstring LowerFileName(std::wstring_view path)
        {
            return ToLower(FileName(path));
        }

        std::wstring InferProjectFromRuntime(std::wstring_view path)
        {
            std::wstring name = LowerFileName(path);
            if (name.find(L"kelvaroq") != std::wstring::npos)
            {
                return L"kelvaroq";
            }
            if (name == L"xcl.exe")
            {
                return L"xcl";
            }
            if (name.find(L"percy") != std::wstring::npos)
            {
                return L"percyscarlett";
            }
            if (name == L"victory.exe")
            {
                return L"victory-nvidia";
            }
            return {};
        }

        bool AdapterKnowsExe(const PortAdapterInfo& adapter, std::wstring_view path)
        {
            for (const auto& name : adapter.exeNames)
            {
                if (_wcsicmp(FileName(path).c_str(), name.c_str()) == 0)
                {
                    return true;
                }
            }
            return false;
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
            }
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
        }

        const std::wstring launcherDir = LauncherDirectory();
        if (!launcherDir.empty() && !GameExeInDirectory(launcherDir).empty())
        {
            if (state_.gameDir.empty() || GameExeInDirectory(state_.gameDir).empty())
            {
                state_.gameDir = launcherDir;
            }
        }
        if (state_.runtimePath.empty() && !state_.gameDir.empty())
        {
            std::wstring beside = RuntimeBesideGame(state_.gameDir);
            if (!beside.empty())
            {
                state_.runtimePath = beside;
            }
        }

        catalog_ = LoadCachedPortWatchCatalog();
        if (!catalog_.ok)
        {
            catalog_ = LoadBundledPortWatchCatalog();
        }
        ResolveProjectAndArguments();

        if (state_.runtimePath.empty() || !FileExists(state_.runtimePath))
        {
            std::wstring found = FindRuntimeForProject();
            if (!found.empty())
            {
                state_.runtimePath = found;
            }
        }

        system_ = ProbeSystem();
        RefreshRuntime();
        LogInfo(L"Selected project: " + state_.projectId +
                L", runtime: " + state_.runtimePath +
                L", arguments: " + BuildArguments());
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

    const PortProject* AppContext::SelectedProject() const
    {
        return FindPortProject(catalog_, state_.projectId);
    }

    void AppContext::SetCatalog(PortWatchCatalog catalog)
    {
        catalog_ = std::move(catalog);
        ResolveProjectAndArguments();
        Save();
    }

    void AppContext::ResolveProjectAndArguments()
    {
        if (catalog_.projects.empty())
        {
            return;
        }

        if (state_.projectId.empty())
        {
            state_.projectId = InferProjectFromRuntime(state_.runtimePath);
        }
        if (FindPortProject(catalog_, state_.projectId) == nullptr)
        {
            const PortProject* fallback = nullptr;
            for (const auto& project : catalog_.projects)
            {
                if (!fallback)
                {
                    fallback = &project;
                }
                if (project.score.playable && project.hasPublicRepo)
                {
                    fallback = &project;
                    break;
                }
            }
            state_.projectId = fallback ? fallback->id : catalog_.projects.front().id;
        }

        const PortProject* project = SelectedProject();
        if (project && !state_.customArguments)
        {
            state_.argumentsTemplate = project->adapter.argumentsTemplate;
        }
        if (state_.workingDirectory.empty())
        {
            state_.workingDirectory = L"runtime";
        }
    }

    std::wstring AppContext::FindRuntimeForProject() const
    {
        const PortProject* project = SelectedProject();
        if (!project)
        {
            return {};
        }
        std::vector<std::wstring> roots;
        if (!state_.gameDir.empty())
        {
            roots.push_back(state_.gameDir);
        }
        roots.push_back(LauncherDirectory());
        roots.push_back(RuntimeInstallDirectory());
        for (const auto& root : roots)
        {
            for (const auto& name : project->adapter.exeNames)
            {
                std::wstring candidate = JoinPath(root, name);
                if (FileExists(candidate))
                {
                    return candidate;
                }
            }
        }
        return {};
    }

    bool AppContext::SelectProject(const std::wstring& projectId, std::wstring& error)
    {
        error.clear();
        const PortProject* project = FindPortProject(catalog_, projectId);
        if (!project)
        {
            error = L"PortWatch 目录里没有这个项目。";
            return false;
        }
        state_.projectId = project->id;
        if (!state_.customArguments)
        {
            state_.argumentsTemplate = project->adapter.argumentsTemplate;
        }

        if (!AdapterKnowsExe(project->adapter, state_.runtimePath))
        {
            std::wstring found = FindRuntimeForProject();
            if (!found.empty())
            {
                state_.runtimePath = found;
            }
        }
        RefreshRuntime();
        Save();
        LogInfo(L"Selected project " + project->id + L", adapter " + project->adapter.label +
                L", runtime " + state_.runtimePath);
        return true;
    }

    bool AppContext::SetRuntimePath(const std::wstring& path, std::wstring* error)
    {
        if (error)
        {
            error->clear();
        }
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
        return true;
    }

    void AppContext::SetGameDirectory(const std::wstring& directory)
    {
        state_.gameDir = directory;
        if (state_.runtimePath.empty() || !FileExists(state_.runtimePath))
        {
            std::wstring found = FindRuntimeForProject();
            if (!found.empty())
            {
                state_.runtimePath = found;
            }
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
        return SelectedProject() != nullptr && runtime_.found && !GameExe().empty();
    }

    std::wstring AppContext::ProfileSummary() const
    {
        const PortProject* project = SelectedProject();
        if (!project)
        {
            return L"未选择项目";
        }
        return Fmt(L"%ls · 可游玩度 %.1f%% · %ls",
                   project->name.c_str(), project->score.score, project->adapter.label.c_str());
    }

    std::wstring AppContext::RuntimeVersionLabel() const
    {
        if (!runtime_.found)
        {
            return L"未选择运行库";
        }
        if (!runtime_.tag.empty())
        {
            return runtime_.tag;
        }
        return L"本地构建";
    }

    std::wstring AppContext::BuildArguments() const
    {
        const PortProject* project = SelectedProject();
        std::wstring argumentsTemplate = state_.argumentsTemplate;
        if (argumentsTemplate.empty() && project && !state_.customArguments)
        {
            argumentsTemplate = project->adapter.argumentsTemplate;
        }
        std::wstring arguments = ExpandPortArguments(argumentsTemplate, state_.gameDir, GameExe(),
                                                     state_.projectId, project ? project->name : std::wstring{});
        std::wstring extra = Trim(state_.extraArgs);
        if (!extra.empty())
        {
            if (!arguments.empty())
            {
                arguments += L" ";
            }
            arguments += extra;
        }
        return arguments;
    }

    std::wstring AppContext::BuildArguments(bool) const
    {
        return BuildArguments();
    }

    std::wstring AppContext::BuildCommandLine() const
    {
        std::wstring runtime = runtime_.found ? runtime_.path : (state_.runtimePath.empty() ? L"runtime.exe" : state_.runtimePath);
        std::wstring arguments = BuildArguments();
        return QuoteArgument(runtime) + (arguments.empty() ? L"" : L" " + arguments);
    }

    std::wstring AppContext::BuildCommandLine(bool) const
    {
        return BuildCommandLine();
    }

    std::wstring AppContext::BuildEnvironmentBlock() const
    {
        std::map<std::wstring, std::wstring, CaseInsensitiveLess> overrides;
        const PortProject* project = SelectedProject();
        if (project && project->adapter.id == L"victory")
        {
            // Only VIctory-compatible runtimes use this legacy variable; it
            // points their settings and logs at the portable folder.
            overrides[L"VICTORY_HOME"] = state_.victoryHome.empty() ? DefaultVictoryHome() : state_.victoryHome;
        }
        for (const auto& line : SplitLines(state_.extraEnv))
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
        error.clear();
        return true;
    }

    bool AppContext::RunTool(const std::wstring& arguments, std::wstring& error)
    {
        error.clear();
        if (!runtime_.found)
        {
            error = L"还没有选择运行库。";
            return false;
        }
        std::wstring commandLine = QuoteArgument(runtime_.path) + (arguments.empty() ? L"" : L" " + arguments);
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
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return true;
    }

    bool AppContext::Launch(bool, std::wstring& error)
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
            error = L"还没有选择运行库。";
            return false;
        }
        const PortProject* project = SelectedProject();
        if (!project)
        {
            error = L"还没有选择 PortWatch 项目。";
            return false;
        }
        if (GameExe().empty())
        {
            error = L"游戏目录里没有 game_scarlett_master.exe。请选择包含游戏本体的目录。";
            return false;
        }

        std::wstring commandLine = BuildCommandLine();
        LogInfo(L"Launch command: " + commandLine);
        std::wstring environment = BuildEnvironmentBlock();
        std::wstring workingDirectory = ParentDirectory(runtime_.path);
        if (state_.workingDirectory == L"game" && !state_.gameDir.empty())
        {
            workingDirectory = state_.gameDir;
        }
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
