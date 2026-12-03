#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    struct GraphicsConfig
    {
        bool seriesS = false;
        std::wstring resolution = L"1440";
        std::wstring seriesSResolution = L"720";
        std::wstring dlss = L"quality";
        int frameGeneration = 2;
        std::wstring frameGenerationType = L"auto";
        int fpsCap = 1000;
        bool fullscreen = true;
        std::wstring fullscreenMode = L"1";
        bool forceBorderless = false;
        bool rayTracing = false;
        bool hardwareRayTracing = false;
        double ambient = 0.8;
        bool ambientOff = false;
        double shadowLift = 0.0;
        int textureRoomPercent = 0;
        int pipelineWorkers = 0;
        bool preloadShaders = false;
        bool syncF1 = true;
        bool fpsLine = false;
        bool statsPanel = false;
        bool movieGate = false;
        bool mfgUnlocker = false;
        bool forceMfg = false;
        std::wstring nativeSize;
        std::wstring extraEnv;
        std::wstring extraArgs;
        std::map<std::wstring, std::wstring> switches;
    };

    struct AppState
    {
        std::wstring runtimePath;
        std::wstring gameDir;
        std::wstring victoryHome;
        std::wstring theme = L"light";
        bool autoUpdateCheck = true;
        bool includePrereleases = false;
        std::wstring installedTag;
        std::wstring installedSha256;
        std::wstring installedAt;
        std::wstring projectId;
        std::wstring argumentsTemplate;
        bool customArguments = false;
        std::wstring extraArgs;
        std::wstring extraEnv;
        std::wstring workingDirectory = L"runtime";
        GraphicsConfig graphics;
    };

    AppState LoadState(std::wstring_view path);
    bool SaveState(std::wstring_view path, const AppState& state);
}
