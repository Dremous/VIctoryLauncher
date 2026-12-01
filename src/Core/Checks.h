#pragma once
#include "pch.h"
#include "Core/State.h"
#include "Core/SystemProbe.h"

namespace VictoryLauncher::Core
{
    enum class CheckLevel
    {
        Info,
        Warning,
        Error,
    };

    struct CheckItem
    {
        CheckLevel level = CheckLevel::Info;
        std::wstring title;
        std::wstring detail;
        std::wstring suggestion;
    };

    struct ShaderCacheInfo
    {
        std::wstring path;
        bool exists = false;
        uint64_t bytes = 0;
        uint64_t files = 0;
    };

    std::vector<CheckItem> ValidateGraphics(const GraphicsConfig& graphics, const SystemInfo& system);
    void ApplySafeMode(GraphicsConfig& graphics);
    std::wstring ShaderCacheDirectory(const AppState& state, const GraphicsConfig& graphics);
    ShaderCacheInfo InspectShaderCache(const std::wstring& path);
    bool CreateZipFromDirectory(const std::wstring& sourceDirectory, const std::wstring& zipPath, std::wstring& error);
}
