#pragma once
#include "pch.h"
#include "Core/State.h"
#include "Core/SystemProbe.h"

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

        void SetRuntimePath(const std::wstring& path);
        void SetGameDirectory(const std::wstring& directory);
        void RefreshRuntime();
        std::wstring GameExe() const;
        bool CanLaunch() const;

        std::wstring ProfileSummary() const;
        std::wstring RuntimeVersionLabel() const;
        std::wstring BuildArguments(bool preload) const;
        std::wstring BuildCommandLine(bool preload) const;

        bool SyncF1Settings(std::wstring& error);
        bool RunTool(const std::wstring& arguments, std::wstring& error);
        bool Launch(bool preload, std::wstring& error);
        bool IsGameRunning() const;
        DWORD LastProcessId() const;

    private:
        AppContext() = default;
        std::wstring BuildEnvironmentBlock() const;

        AppState state_;
        SystemInfo system_;
        RuntimeInfo runtime_;
        mutable std::mutex processMutex_;
        HANDLE process_ = nullptr;
        DWORD processId_ = 0;
    };
}
