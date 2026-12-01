#include "pch.h"
#include "Core/Checks.h"
#include "Core/Paths.h"
#include "Core/Util.h"

#include <cmath>

namespace VictoryLauncher::Core
{
    namespace
    {
        std::wstring SwitchValue(const GraphicsConfig& graphics, const std::wstring& key, const std::wstring& fallback = {})
        {
            auto exact = graphics.switches.find(key);
            if (exact != graphics.switches.end())
            {
                return exact->second;
            }
            for (const auto& [name, value] : graphics.switches)
            {
                if (_wcsicmp(name.c_str(), key.c_str()) == 0)
                {
                    return value;
                }
            }
            return fallback;
        }

        bool SwitchOn(const GraphicsConfig& graphics, const std::wstring& key, const std::wstring& fallback = {})
        {
            std::wstring value = SwitchValue(graphics, key, fallback);
            return !value.empty() && value != L"0";
        }

        const GpuInfo* SelectedGpu(const GraphicsConfig& graphics, const SystemInfo& system, bool& missingAdapter)
        {
            missingAdapter = false;
            std::wstring adapter = SwitchValue(graphics, L"VICTORY_ADAPTER");
            if (!adapter.empty())
            {
                for (const GpuInfo& gpu : system.gpus)
                {
                    if (_wcsicmp(gpu.name.c_str(), adapter.c_str()) == 0)
                    {
                        return &gpu;
                    }
                }
                missingAdapter = true;
                return nullptr;
            }
            const GpuInfo* best = nullptr;
            for (const GpuInfo& gpu : system.gpus)
            {
                if (gpu.software)
                {
                    continue;
                }
                if (!best || gpu.vramBytes > best->vramBytes)
                {
                    best = &gpu;
                }
            }
            if (!best)
            {
                for (const GpuInfo& gpu : system.gpus)
                {
                    best = &gpu;
                    break;
                }
            }
            return best;
        }

        bool HasText(const std::wstring& value, const wchar_t* text)
        {
            return ToLower(value).find(text) != std::wstring::npos;
        }

        bool IsDxrCapable(const GpuInfo& gpu)
        {
            std::wstring name = ToLower(gpu.name);
            return name.find(L"rtx") != std::wstring::npos ||
                   name.find(L"rx 6") != std::wstring::npos ||
                   name.find(L"rx 7") != std::wstring::npos ||
                   name.find(L"arc") != std::wstring::npos;
        }

        bool IsRtx40(const GpuInfo& gpu)
        {
            return HasText(gpu.name, L"rtx 40");
        }

        bool IsRtx50(const GpuInfo& gpu)
        {
            return HasText(gpu.name, L"rtx 50");
        }

        bool IsRtx40OrNewer(const GpuInfo& gpu)
        {
            return IsRtx40(gpu) || IsRtx50(gpu);
        }

        uint64_t Gb(uint64_t bytes)
        {
            return (bytes + (1ull << 30) / 2) >> 30;
        }

        void Add(std::vector<CheckItem>& items, CheckLevel level, std::wstring title, std::wstring detail, std::wstring suggestion)
        {
            items.push_back({level, std::move(title), std::move(detail), std::move(suggestion)});
        }

        bool RunHidden(const std::wstring& commandLine, std::wstring& error)
        {
            std::wstring command = commandLine;
            STARTUPINFOW startup{};
            startup.cb = sizeof(startup);
            startup.dwFlags = STARTF_USESHOWWINDOW;
            startup.wShowWindow = SW_HIDE;
            PROCESS_INFORMATION process{};
            if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                                nullptr, nullptr, &startup, &process))
            {
                error = Fmt(L"无法启动命令（错误 %lu）", GetLastError());
                return false;
            }
            DWORD wait = WaitForSingleObject(process.hProcess, 300000);
            DWORD exitCode = 1;
            if (wait == WAIT_TIMEOUT)
            {
                TerminateProcess(process.hProcess, 1);
                error = L"命令超时";
            }
            else
            {
                GetExitCodeProcess(process.hProcess, &exitCode);
                if (exitCode != 0)
                {
                    error = Fmt(L"命令返回错误码 %lu", exitCode);
                }
            }
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
            return wait != WAIT_TIMEOUT && exitCode == 0;
        }

        std::wstring PowerShellQuote(const std::wstring& value)
        {
            std::wstring out = L"'";
            for (wchar_t c : value)
            {
                if (c == L'\'')
                {
                    out += L"''";
                }
                else
                {
                    out += c;
                }
            }
            out += L"'";
            return out;
        }
    }

    std::vector<CheckItem> ValidateGraphics(const GraphicsConfig& graphics, const SystemInfo& system)
    {
        std::vector<CheckItem> items;
        bool missingAdapter = false;
        const GpuInfo* gpu = SelectedGpu(graphics, system, missingAdapter);
        if (missingAdapter)
        {
            Add(items, CheckLevel::Error, L"指定的 GPU 适配器不存在",
                L"F1 的 GPU ADAPTER 指向一块当前系统里找不到的显卡；游戏可能回退到默认显卡或启动失败。",
                L"在 F1 页把 VICTORY_ADAPTER 改回「自动」，或重新选择当前系统里的显卡。");
        }
        if (!gpu)
        {
            Add(items, CheckLevel::Info, L"未识别到独立显卡",
                L"启动器没有读到可用的非软件 GPU；下面的显存/光追检查可能不准确。",
                L"更新显卡驱动后重启启动器，或在 F1 页选择正确的 GPU 适配器。");
            return items;
        }
        if (gpu->software)
        {
            Add(items, CheckLevel::Error, L"当前选择的是软件渲染设备",
                L"软件适配器没有硬件光追和足够的显存，游戏会非常慢或无法启动。",
                L"在 F1 页把 GPU ADAPTER 改成独立显卡，或改回「自动」。");
        }

        const uint64_t vramGb = Gb(gpu->vramBytes);
        if (graphics.seriesS && graphics.dlss == L"dlaa")
        {
            Add(items, CheckLevel::Error, L"Series S 不能使用 DLAA",
                L"上游说明：Series S 选择 DLAA 会在启动时直接停住游戏。",
                L"把 DLSS 改成 Quality / Balanced / Performance / Ultra Performance 或 Off。");
        }
        if (graphics.seriesS && graphics.seriesSResolution != L"720" && graphics.dlss == L"off")
        {
            Add(items, CheckLevel::Warning, L"Series S 的小尺寸需要 DLSS",
                L"除了 720p，其他 Series S 场景尺寸都需要 DLSS 才能生效；当前 DLSS 是 Off，游戏会回到 720p。",
                L"把 DLSS 改成 Performance（540）或 Balanced（626），或把场景尺寸改回 720。");
        }
        if (graphics.seriesS && graphics.seriesSResolution == L"360")
        {
            Add(items, CheckLevel::Warning, L"360p 场景会出现手臂闪烁",
                L"上游 README 明确记录 640×360 超性能档会出现角色手臂闪烁。",
                L"如果画面异常，改用 540 性能档；360 只适合追求极限帧率。");
        }

        if (graphics.hardwareRayTracing && !IsDxrCapable(*gpu))
        {
            Add(items, CheckLevel::Error, L"显卡可能不支持硬件光追",
                L"当前显卡名称没有识别到 DXR 能力（RTX / RX 6000+ / Arc）。硬件光追需要 DXR 1.1，开启后可能直接报错或黑屏。",
                L"关闭硬件光追；如果确认显卡支持 DXR，可忽略此提示并用游戏内 F3 验证。");
        }
        if (graphics.hardwareRayTracing && vramGb > 0 && vramGb < 10)
        {
            Add(items, CheckLevel::Warning, L"硬件光追可能超出显存",
                L"上游 README 提示 Max 档硬件光追会占用 10GB 以上显存；当前显卡约 " + std::to_wstring(vramGb) + L" GB。",
                L"关闭硬件光追、改用 Series S，或把显存预算降到显卡容量以下。");
        }
        if (!graphics.seriesS && graphics.resolution == L"4k" && vramGb > 0 && vramGb < 10)
        {
            Add(items, CheckLevel::Warning, L"4K 对当前显存偏重",
                L"4K 的像素约是 1440p 的 2.25 倍，8GB 级显卡在 4K + 光追下更容易爆显存。",
                L"改用 1080p→1440p / 1440p，或 Series S + DLSS Performance。");
        }
        std::wstring budgetText = SwitchValue(graphics, L"VICTORY_VRAM_BUDGET_MB");
        if (!budgetText.empty() && vramGb > 0)
        {
            int budgetMb = _wtoi(budgetText.c_str());
            if (budgetMb > 0 && static_cast<uint64_t>(budgetMb) > gpu->vramBytes / (1024ull * 1024ull))
            {
                Add(items, CheckLevel::Warning, L"显存预算高于显卡容量",
                    L"VICTORY_VRAM_BUDGET_MB=" + budgetText + L" MB，但当前显卡约 " + std::to_wstring(vramGb) + L" GB；预算高于物理显存不会提速。",
                    L"改成 Auto，或设成略低于显卡容量的值（例如 8GB 卡设 7168–7680 MB）。");
            }
        }

        const bool frameGen = graphics.frameGeneration >= 2;
        if (frameGen && graphics.dlss == L"off")
        {
            Add(items, CheckLevel::Warning, L"帧生成通常需要 DLSS 超分",
                L"上游说明 FSR 3 帧生成也要求 DLSS 超分开启；当前 DLSS 是 Off，补帧可能不生效。",
                L"把 DLSS 改成 Quality / Balanced / Performance / Ultra Performance，或关闭帧生成。");
        }
        if (graphics.frameGeneration >= 3 && !IsRtx50(*gpu) && !graphics.forceMfg)
        {
            Add(items, CheckLevel::Warning, L"3× 以上帧生成需要 RTX 50 或 MFG Unlocker",
                L"当前显卡不是 RTX 50，且没有开启「RTX 40 强制 3×」；游戏可能回退到 2× 或补帧不工作。",
                L"改成 2×；RTX 40 用户可开启 MFG Unlocker 后再试 3×。");
        }
        if (graphics.forceMfg && !graphics.mfgUnlocker)
        {
            Add(items, CheckLevel::Warning, L"强制 3× 需要先启用 MFG Unlocker",
                L"VICTORY_FORCE_MFG_RTX40 依赖 MFG Unlocker 模组；未装模组时该开关没有实际作用。",
                L"先打开 MFG Unlocker，或在 F1 页关闭强制 3×。");
        }
        if (frameGen && graphics.frameGenerationType == L"dlss" && !IsRtx40OrNewer(*gpu) && !graphics.mfgUnlocker)
        {
            Add(items, CheckLevel::Warning, L"DLSS 帧生成需要 RTX 40 或模组",
                L"当前显卡不是 RTX 40/50，且没有 MFG Unlocker；DLSS 帧生成通常不可用。",
                L"把帧生成类型改成 Auto/FSR 3，或关闭帧生成。");
        }
        if (frameGen && !SwitchOn(graphics, L"VICTORY_THIN", L"1") && !SwitchOn(graphics, L"VICTORY_ASYNC_SUBMIT"))
        {
            Add(items, CheckLevel::Warning, L"帧生成缺少提交路径",
                L"上游要求 THIN LISTS 或 ASYNC SUBMIT 至少有一个开启，否则帧生成无法工作。",
                L"在 F1 高级页打开 THIN LISTS 或 ASYNC SUBMIT。");
        }
        if (frameGen && graphics.movieGate)
        {
            Add(items, CheckLevel::Info, L"过场暂停帧生成可能让补帧长时间关闭",
                L"MOVIE GATE 在开放世界几乎每帧都像过场，可能让帧生成一直暂停。",
                L"如果补帧时有时无，先在 F1 页关闭 MOVIE GATE。");
        }

        if (graphics.fullscreenMode == L"stretch" && graphics.forceBorderless)
        {
            Add(items, CheckLevel::Warning, L"拉伸全屏会被启动器的无边框接管覆盖",
                L"同时开启 Stretch 和「强制无边框」时，启动器会在游戏启动后把窗口改成无边框置顶，Stretch 的拉伸效果可能消失。",
                L"只保留一个：用游戏内 Stretch，或关闭强制无边框。");
        }
        if (graphics.fullscreenMode == L"stretch" && system.screenWidth > 0 && system.screenHeight > 0)
        {
            const double screenRatio = static_cast<double>(system.screenWidth) / system.screenHeight;
            if (std::fabs(screenRatio - 16.0 / 9.0) > 0.02)
            {
                Add(items, CheckLevel::Info, L"非 16:9 屏幕使用 Stretch 会变形",
                    L"当前屏幕比例约 " + Fmt(L"%.2f", screenRatio) + L":1；Stretch 会把 16:9 画面拉满，几何和 HUD 可能变形。",
                    L"优先用「无边框全屏（保持比例）」；需要填满屏幕再用 Stretch。");
            }
        }

        std::wstring controls = SwitchValue(graphics, L"VICTORY_CONTROLS");
        const bool mnk = SwitchOn(graphics, L"VICTORY_MNK");
        if (controls == L"keyboard" && !mnk)
        {
            Add(items, CheckLevel::Info, L"键盘模式与鼠标键盘开关不一致",
                L"CONTROLS=keyboard 会强制键鼠输入，但 MOUSE AND KEYBOARD 关闭时按键绑定页不可用。",
                L"如果要用键鼠游玩，打开 MOUSE AND KEYBOARD；否则把 CONTROLS 改回 Auto。");
        }
        if (SwitchOn(graphics, L"VICTORY_MOUSE_CAPTURE") && !mnk)
        {
            Add(items, CheckLevel::Info, L"鼠标捕获需要键鼠模式",
                L"MOUSE CAPTURE 在 MOUSE AND KEYBOARD 关闭时通常不会生效。",
                L"打开 MOUSE AND KEYBOARD，或关闭鼠标捕获。");
        }
        if (graphics.textureRoomPercent >= 95 && vramGb > 0 && vramGb <= 8)
        {
            Add(items, CheckLevel::Warning, L"纹素预算对 8GB 级显卡偏高",
                L"纹素预算 " + std::to_wstring(graphics.textureRoomPercent) + L"% + 8GB 显存容易在开放世界爆显存。",
                L"8GB 卡建议 70–80%，并配合 Series S 或关闭硬件光追。");
        }
        if (graphics.rayTracing && graphics.hardwareRayTracing)
        {
            Add(items, CheckLevel::Info, L"软件光追会硬件光追覆盖",
                L"同时开启 Software 与 Hardware 光追时，上游会让硬件光追优先，软件 BVH 构建被关闭。",
                L"只保留需要的那个即可，功能上不会叠加。");
        }
        if (!graphics.extraArgs.empty())
        {
            Add(items, CheckLevel::Info, L"额外命令行参数可能覆盖界面设置",
                L"「高级」页的额外参数会追加到 play 命令末尾；例如 --res/--dlss 可能覆盖这里的档位。",
                L"排错时先清空额外参数，确认问题是否来自它们。");
        }
        return items;
    }

    void ApplySafeMode(GraphicsConfig& graphics)
    {
        graphics.seriesS = true;
        graphics.resolution = L"1440";
        graphics.seriesSResolution = L"720";
        graphics.dlss = L"off";
        graphics.frameGeneration = 0;
        graphics.frameGenerationType = L"auto";
        graphics.fpsCap = 60;
        graphics.fullscreen = false;
        graphics.fullscreenMode.clear();
        graphics.forceBorderless = false;
        graphics.rayTracing = false;
        graphics.hardwareRayTracing = false;
        graphics.ambientOff = false;
        graphics.ambient = 0.8;
        graphics.shadowLift = 0.0;
        graphics.textureRoomPercent = 70;
        graphics.pipelineWorkers = 4;
        graphics.preloadShaders = false;
        graphics.movieGate = false;
        graphics.mfgUnlocker = false;
        graphics.forceMfg = false;
        graphics.fpsLine = true;
        graphics.statsPanel = false;
        graphics.nativeSize.clear();
        graphics.switches.clear();
        graphics.extraEnv.clear();
        graphics.extraArgs.clear();
    }

    std::wstring ShaderCacheDirectory(const AppState& state, const GraphicsConfig& graphics)
    {
        std::wstring custom = SwitchValue(graphics, L"VICTORY_CACHE_DIR");
        if (!custom.empty())
        {
            return custom;
        }
        std::wstring home = state.victoryHome.empty() ? DefaultVictoryHome() : state.victoryHome;
        return JoinPath(home, L"cache");
    }

    ShaderCacheInfo InspectShaderCache(const std::wstring& path)
    {
        ShaderCacheInfo info;
        info.path = path;
        if (path.empty() || !DirectoryExists(path))
        {
            return info;
        }
        info.exists = true;
        std::error_code error;
        try
        {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(path, std::filesystem::directory_options::skip_permission_denied, error))
            {
                if (error)
                {
                    error.clear();
                    continue;
                }
                if (entry.is_regular_file(error))
                {
                    ++info.files;
                    info.bytes += entry.file_size(error);
                    error.clear();
                }
            }
        }
        catch (...)
        {
        }
        return info;
    }

    bool CreateZipFromDirectory(const std::wstring& sourceDirectory, const std::wstring& zipPath, std::wstring& error)
    {
        error.clear();
        if (!DirectoryExists(sourceDirectory))
        {
            error = L"支持包临时目录不存在";
            return false;
        }
        EnsureDirectory(ParentDirectory(zipPath));
        DeleteFileW(zipPath.c_str());

        std::wstring tarCommand = L"tar.exe -a -c -f " + QuoteArgument(zipPath) + L" -C " + QuoteArgument(sourceDirectory) + L" .";
        if (RunHidden(tarCommand, error) && FileExists(zipPath) && FileSize(zipPath) > 0)
        {
            return true;
        }

        std::wstring pattern = sourceDirectory + L"\\*";
        std::wstring powershell = L"powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"$ErrorActionPreference='Stop'; Compress-Archive -Force -Path " +
                                   PowerShellQuote(pattern) + L" -DestinationPath " + PowerShellQuote(zipPath) + L"\"";
        error.clear();
        if (RunHidden(powershell, error) && FileExists(zipPath) && FileSize(zipPath) > 0)
        {
            return true;
        }
        if (error.empty())
        {
            error = L"压缩工具未能生成 zip";
        }
        DeleteFileW(zipPath.c_str());
        return false;
    }
}
