#include "pch.h"
#include "Pages/LaunchPage.xaml.h"
#include "LaunchPage.g.cpp"

#include "Core/AppContext.h"
#include "Core/SystemProbe.h"
#include "Core/Util.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Media;
using namespace winrt::Microsoft::UI::Xaml::Shapes;
using winrt::Windows::UI::Color;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        Brush DotBrush(int kind)
        {
            if (kind == 0)
            {
                return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x1F, 0x88, 0x3D));
            }
            if (kind == 1)
            {
                return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xC2, 0x7C, 0x0E));
            }
            return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xCE, 0x21, 0x11));
        }
    }

    LaunchPage::LaunchPage()
    {
        InitializeComponent();
    }

    void LaunchPage::Reload()
    {
        auto& context = AppContext::Get();
        const auto& runtime = context.Runtime();
        RuntimeDot().Fill(DotBrush(runtime.found ? 0 : 2));
        RuntimeText().Text(hstring(runtime.found ? (runtime.path + L"  ·  " + context.RuntimeVersionLabel()) : L"未找到 victory.exe，请从上游 releases 下载或在左侧选择"));

        std::wstring game = context.GameExe();
        GameDot().Fill(DotBrush(game.empty() ? 2 : 0));
        GameText().Text(hstring(game.empty() ? L"未找到 game_scarlett_master.exe，请在左侧选择游戏目录" : game));

        const auto& system = context.System();
        if (system.gpus.empty())
        {
            GpuDot().Fill(DotBrush(1));
            GpuText().Text(L"未检测到可用显卡（DXGI 枚举为空）");
        }
        else
        {
            const GpuInfo& gpu = system.gpus.front();
            std::wstring text = gpu.name + L"  ·  " + HumanBytes(gpu.vramBytes);
            if (!system.hasNvidia)
            {
                text += L"  ·  非 NVIDIA 显卡，DLSS 与补帧不可用";
            }
            GpuDot().Fill(DotBrush(system.hasNvidia ? 0 : 1));
            GpuText().Text(hstring(text));
        }

        bool memoryOk = system.ramBytes >= (32ull << 30);
        bool osOk = system.build >= 19041;
        MemoryDot().Fill(DotBrush(memoryOk && osOk ? 0 : 1));
        MemoryText().Text(hstring(Fmt(L"%ls  ·  %ls  ·  Build %u  ·  %ux%u @ %uHz",
                                      HumanBytes(system.ramBytes).c_str(),
                                      system.osName.c_str(),
                                      system.build,
                                      system.screenWidth,
                                      system.screenHeight,
                                      system.refreshHz)));

        HeroVersionText().Text(hstring(runtime.found ? context.RuntimeVersionLabel() : L"等待选择 victory.exe"));
        const GraphicsConfig& graphics = context.State().graphics;
        HeroProfileText().Text(hstring(graphics.seriesS
                                           ? Fmt(L"Series S · %ls", graphics.seriesSResolution.c_str())
                                           : Fmt(L"Series X · %ls", graphics.resolution.c_str())));
    }

    void LaunchPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
    }

    void LaunchPage::OnRefreshClick(IInspectable const&, RoutedEventArgs const&)
    {
        auto& context = AppContext::Get();
        context.RefreshRuntime();
        Reload();
        MainWindow::Current()->UpdateLeftPanel();
    }

    void LaunchPage::OnPresetRecommended(IInspectable const&, RoutedEventArgs const&)
    {
        ApplyPreset(0);
    }

    void LaunchPage::OnPresetPerformance(IInspectable const&, RoutedEventArgs const&)
    {
        ApplyPreset(1);
    }

    void LaunchPage::OnPresetCompatibility(IInspectable const&, RoutedEventArgs const&)
    {
        ApplyPreset(2);
    }

    void LaunchPage::ApplyPreset(int preset)
    {
        auto& context = AppContext::Get();
        GraphicsConfig& graphics = context.State().graphics;
        if (preset == 0)
        {
            graphics.seriesS = false;
            graphics.resolution = L"1440";
            graphics.dlss = L"quality";
            graphics.frameGeneration = 2;
            graphics.frameGenerationType = L"auto";
            graphics.fpsCap = 1000;
            graphics.fullscreen = true;
            graphics.fullscreenMode = L"1";
            graphics.textureRoomPercent = 0;
            graphics.pipelineWorkers = 0;
        }
        else if (preset == 1)
        {
            graphics.seriesS = true;
            graphics.seriesSResolution = L"540";
            graphics.dlss = L"performance";
            graphics.frameGeneration = 2;
            graphics.frameGenerationType = L"auto";
            graphics.fpsCap = 60;
            graphics.fullscreen = true;
            graphics.fullscreenMode = L"1";
            graphics.textureRoomPercent = 80;
            graphics.pipelineWorkers = 4;
        }
        else
        {
            graphics.seriesS = true;
            graphics.seriesSResolution = L"720";
            graphics.dlss = L"off";
            graphics.frameGeneration = 0;
            graphics.frameGenerationType = L"auto";
            graphics.fpsCap = 30;
            graphics.fullscreen = false;
            graphics.fullscreenMode.clear();
            graphics.textureRoomPercent = 70;
            graphics.pipelineWorkers = 4;
        }
        context.Save();
        Reload();
        auto window = MainWindow::Current();
        if (window)
        {
            window->UpdateLeftPanel();
            window->ShowMessage(L"已应用预设", L"画面配置已保存。提示：如果游戏的 F1 菜单里已经保存过设置，启动时会自动同步覆盖。");
        }
    }
}