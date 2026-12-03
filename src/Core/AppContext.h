#pragma once
#include "pch.h"
#include "Core/State.h"
#include "Core/SystemProbe.h"
#include "Core/PortWatch.h"

namespace VictoryLauncher::Core
{
    struct RuntimeInfo
    {
        bool found = false;
        std::wstring path;
        std::wstring tag;
        std::wstring sha256;
        std::wstring buildTime;
        uint64_t bytes = 0;
    };

    class AppContext
    {
    public:
        static AppContext& Get();

        void Initialize();
        bool Save();

        AppState& State() { return state_; }
        const AppState& State() const { return state_; }
        SystemInfo& System() { return system_; }
        const SystemInfo& System() const { return system_; }
        RuntimeInfo& Runtime() { return runtime_; }
        const RuntimeInfo& Runtime() const { return runtime_; }
        const PortWatchCatalog& Catalog() const { return catalog_; }
        const PortProject* SelectedProject() const;

        void SetCatalog(PortWatchCatalog catalog);
        bool SelectProject(const std::wstring& projectId, std::wstring& error);
        bool SetRuntimePath(const std::wstring& path, std::wstring* error = nullptr);
        void SetGameDirectory(const std::wstring& directory);
        void RefreshRuntime();
        std::wstring GameExe() const;
        bool CanLaunch() const;

        std::wstring ProfileSummary() const;
        std::wstring RuntimeVersionLabel() const;
        std::wstring BuildArguments() const;
        std::wstring BuildArguments(bool preload) const;
        std::wstring BuildCommandLine() const;
        std::wstring BuildCommandLine(bool preload) const;

        // Kept for the older pages and diagnostics code. The generic launcher
        // no longer writes VIctory's F1 file or runs preload/clear commands.
        bool SyncF1Settings(std::wstring& error);
        bool RunTool(const std::wstring& arguments, std::wstring& error);
        bool Launch(bool preload, std::wstring& error);
        bool IsGameRunning() const;
        DWORD LastProcessId() const;

    private:
        AppContext() = default;
        std::wstring BuildEnvironmentBlock() const;
        void ResolveProjectAndArguments();
        std::wstring FindRuntimeForProject() const;

        AppState state_;
        SystemInfo system_;
        RuntimeInfo runtime_;
        PortWatchCatalog catalog_;
        mutable std::mutex processMutex_;
        HANDLE process_ = nullptr;
        DWORD processId_ = 0;
    };
}
