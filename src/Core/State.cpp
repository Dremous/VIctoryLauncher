#include "pch.h"
#include "Core/State.h"
#include "Core/Util.h"

using namespace winrt::Windows::Data::Json;

namespace VictoryLauncher::Core
{
    namespace
    {
        std::wstring GetString(const JsonObject& object, const wchar_t* key, std::wstring fallback = {})
        {
            if (!object.HasKey(key))
            {
                return fallback;
            }
            try
            {
                return std::wstring(object.GetNamedString(key, winrt::hstring(fallback)));
            }
            catch (...)
            {
                return fallback;
            }
        }

        bool GetBool(const JsonObject& object, const wchar_t* key, bool fallback)
        {
            if (!object.HasKey(key))
            {
                return fallback;
            }
            try
            {
                return object.GetNamedBoolean(key, fallback);
            }
            catch (...)
            {
                return fallback;
            }
        }

        double GetNumber(const JsonObject& object, const wchar_t* key, double fallback)
        {
            if (!object.HasKey(key))
            {
                return fallback;
            }
            try
            {
                return object.GetNamedNumber(key, fallback);
            }
            catch (...)
            {
                return fallback;
            }
        }

        JsonObject GetObject(const JsonObject& object, const wchar_t* key)
        {
            if (!object.HasKey(key))
            {
                return JsonObject{ nullptr };
            }
            try
            {
                return object.GetNamedObject(key);
            }
            catch (...)
            {
                return JsonObject{ nullptr };
            }
        }

        void SetString(JsonObject& object, const wchar_t* key, const std::wstring& value)
        {
            object.Insert(key, JsonValue::CreateStringValue(winrt::hstring(value)));
        }

        GraphicsConfig ReadGraphics(const JsonObject& root)
        {
            GraphicsConfig graphics;
            JsonObject object = GetObject(root, L"graphics");
            if (object == nullptr)
            {
                return graphics;
            }
            graphics.seriesS = GetBool(object, L"seriesS", graphics.seriesS);
            graphics.resolution = GetString(object, L"resolution", graphics.resolution);
            graphics.seriesSResolution = GetString(object, L"seriesSResolution", graphics.seriesSResolution);
            graphics.dlss = GetString(object, L"dlss", graphics.dlss);
            graphics.frameGeneration = static_cast<int>(GetNumber(object, L"frameGeneration", graphics.frameGeneration));
            graphics.frameGenerationType = GetString(object, L"frameGenerationType", graphics.frameGenerationType);
            graphics.fpsCap = static_cast<int>(GetNumber(object, L"fpsCap", graphics.fpsCap));
            graphics.fullscreen = GetBool(object, L"fullscreen", graphics.fullscreen);
            graphics.fullscreenMode = GetString(object, L"fullscreenMode", graphics.fullscreen ? L"1" : L"");
            if (graphics.fullscreenMode == L"0")
            {
                graphics.fullscreenMode.clear();
            }
            graphics.fullscreen = !graphics.fullscreenMode.empty();
            graphics.forceBorderless = GetBool(object, L"forceBorderless", graphics.forceBorderless);
            graphics.rayTracing = GetBool(object, L"rayTracing", graphics.rayTracing);
            graphics.hardwareRayTracing = GetBool(object, L"hardwareRayTracing", graphics.hardwareRayTracing);
            graphics.ambient = GetNumber(object, L"ambient", graphics.ambient);
            graphics.ambientOff = GetBool(object, L"ambientOff", graphics.ambientOff);
            graphics.shadowLift = GetNumber(object, L"shadowLift", graphics.shadowLift);
            graphics.textureRoomPercent = static_cast<int>(GetNumber(object, L"textureRoomPercent", graphics.textureRoomPercent));
            graphics.pipelineWorkers = static_cast<int>(GetNumber(object, L"pipelineWorkers", graphics.pipelineWorkers));
            graphics.preloadShaders = GetBool(object, L"preloadShaders", graphics.preloadShaders);
            graphics.syncF1 = GetBool(object, L"syncF1", graphics.syncF1);
            graphics.fpsLine = GetBool(object, L"fpsLine", graphics.fpsLine);
            graphics.statsPanel = GetBool(object, L"statsPanel", graphics.statsPanel);
            graphics.movieGate = GetBool(object, L"movieGate", graphics.movieGate);
            graphics.mfgUnlocker = GetBool(object, L"mfgUnlocker", graphics.mfgUnlocker);
            graphics.forceMfg = GetBool(object, L"forceMfg", graphics.forceMfg);
            graphics.nativeSize = GetString(object, L"nativeSize", graphics.nativeSize);
            graphics.extraEnv = GetString(object, L"extraEnv", graphics.extraEnv);
            graphics.extraArgs = GetString(object, L"extraArgs", graphics.extraArgs);
            if (object.HasKey(L"switches"))
            {
                try
                {
                    JsonObject switches = object.GetNamedObject(L"switches");
                    for (const auto& entry : switches)
                    {
                        std::wstring name(entry.Key());
                        std::wstring value;
                        try
                        {
                            value = std::wstring(entry.Value().GetString());
                        }
                        catch (...)
                        {
                            continue;
                        }
                        graphics.switches[name] = value;
                    }
                }
                catch (...)
                {
                }
            }
            return graphics;
        }

        JsonObject WriteGraphics(const GraphicsConfig& graphics)
        {
            JsonObject object;
            object.Insert(L"seriesS", JsonValue::CreateBooleanValue(graphics.seriesS));
            SetString(object, L"resolution", graphics.resolution);
            SetString(object, L"seriesSResolution", graphics.seriesSResolution);
            SetString(object, L"dlss", graphics.dlss);
            object.Insert(L"frameGeneration", JsonValue::CreateNumberValue(graphics.frameGeneration));
            SetString(object, L"frameGenerationType", graphics.frameGenerationType);
            object.Insert(L"fpsCap", JsonValue::CreateNumberValue(graphics.fpsCap));
            object.Insert(L"fullscreen", JsonValue::CreateBooleanValue(graphics.fullscreen));
            SetString(object, L"fullscreenMode", graphics.fullscreenMode);
            object.Insert(L"forceBorderless", JsonValue::CreateBooleanValue(graphics.forceBorderless));
            object.Insert(L"rayTracing", JsonValue::CreateBooleanValue(graphics.rayTracing));
            object.Insert(L"hardwareRayTracing", JsonValue::CreateBooleanValue(graphics.hardwareRayTracing));
            object.Insert(L"ambient", JsonValue::CreateNumberValue(graphics.ambient));
            object.Insert(L"ambientOff", JsonValue::CreateBooleanValue(graphics.ambientOff));
            object.Insert(L"shadowLift", JsonValue::CreateNumberValue(graphics.shadowLift));
            object.Insert(L"textureRoomPercent", JsonValue::CreateNumberValue(graphics.textureRoomPercent));
            object.Insert(L"pipelineWorkers", JsonValue::CreateNumberValue(graphics.pipelineWorkers));
            object.Insert(L"preloadShaders", JsonValue::CreateBooleanValue(graphics.preloadShaders));
            object.Insert(L"syncF1", JsonValue::CreateBooleanValue(graphics.syncF1));
            object.Insert(L"fpsLine", JsonValue::CreateBooleanValue(graphics.fpsLine));
            object.Insert(L"statsPanel", JsonValue::CreateBooleanValue(graphics.statsPanel));
            object.Insert(L"movieGate", JsonValue::CreateBooleanValue(graphics.movieGate));
            object.Insert(L"mfgUnlocker", JsonValue::CreateBooleanValue(graphics.mfgUnlocker));
            object.Insert(L"forceMfg", JsonValue::CreateBooleanValue(graphics.forceMfg));
            SetString(object, L"nativeSize", graphics.nativeSize);
            SetString(object, L"extraEnv", graphics.extraEnv);
            SetString(object, L"extraArgs", graphics.extraArgs);

            JsonObject switches;
            for (const auto& [name, value] : graphics.switches)
            {
                switches.Insert(name, JsonValue::CreateStringValue(value));
            }
            object.Insert(L"switches", switches);
            return object;
        }
    }

    AppState LoadState(std::wstring_view path)
    {
        AppState state;
        bool ok = false;
        std::wstring text = ReadTextFile(path, &ok);
        if (!ok || text.empty())
        {
            return state;
        }
        try
        {
            JsonObject root = JsonObject::Parse(winrt::hstring(text));
            state.runtimePath = GetString(root, L"runtimePath");
            state.gameDir = GetString(root, L"gameDir");
            state.victoryHome = GetString(root, L"victoryHome");
            state.theme = GetString(root, L"theme", state.theme);
            state.autoUpdateCheck = GetBool(root, L"autoUpdateCheck", state.autoUpdateCheck);
            state.includePrereleases = GetBool(root, L"includePrereleases", state.includePrereleases);
            state.installedTag = GetString(root, L"installedTag");
            state.installedSha256 = GetString(root, L"installedSha256");
            state.installedAt = GetString(root, L"installedAt");
            state.projectId = GetString(root, L"projectId");
            state.argumentsTemplate = GetString(root, L"argumentsTemplate");
            state.customArguments = GetBool(root, L"customArguments", state.customArguments);
            state.extraArgs = GetString(root, L"extraArgs");
            state.extraEnv = GetString(root, L"extraEnv");
            state.workingDirectory = GetString(root, L"workingDirectory", state.workingDirectory);
            state.graphics = ReadGraphics(root);
        }
        catch (...)
        {
        }
        return state;
    }

    bool SaveState(std::wstring_view path, const AppState& state)
    {
        JsonObject root;
        SetString(root, L"runtimePath", state.runtimePath);
        SetString(root, L"gameDir", state.gameDir);
        SetString(root, L"victoryHome", state.victoryHome);
        SetString(root, L"theme", state.theme);
        root.Insert(L"autoUpdateCheck", JsonValue::CreateBooleanValue(state.autoUpdateCheck));
        root.Insert(L"includePrereleases", JsonValue::CreateBooleanValue(state.includePrereleases));
        SetString(root, L"installedTag", state.installedTag);
        SetString(root, L"installedSha256", state.installedSha256);
        SetString(root, L"installedAt", state.installedAt);
        SetString(root, L"projectId", state.projectId);
        SetString(root, L"argumentsTemplate", state.argumentsTemplate);
        root.Insert(L"customArguments", JsonValue::CreateBooleanValue(state.customArguments));
        SetString(root, L"extraArgs", state.extraArgs);
        SetString(root, L"extraEnv", state.extraEnv);
        SetString(root, L"workingDirectory", state.workingDirectory);
        root.Insert(L"graphics", WriteGraphics(state.graphics));
        return WriteTextFile(path, std::wstring(root.Stringify()));
    }
}
