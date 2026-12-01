#include "pch.h"
#include "Pages/GraphicsPage.xaml.h"
#include "GraphicsPage.g.cpp"

#include "Core/AppContext.h"
#include "Core/Paths.h"
#include "Core/Util.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Controls::Primitives;
using namespace winrt::Microsoft::UI::Xaml::Media;
using winrt::Windows::UI::Color;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    GraphicsPage::GraphicsPage()
    {
        InitializeComponent();
    }

    std::wstring GraphicsPage::SelectedTag(ComboBox const& combo)
    {
        int index = combo.SelectedIndex();
        if (index < 0)
        {
            return {};
        }
        auto item = combo.Items().GetAt(index).try_as<ComboBoxItem>();
        if (!item)
        {
            return {};
        }
        auto tag = item.Tag();
        if (!tag)
        {
            return {};
        }
        return std::wstring(unbox_value<hstring>(tag));
    }

    void GraphicsPage::SelectTag(ComboBox const& combo, std::wstring_view tag)
    {
        for (int i = 0; i < static_cast<int>(combo.Items().Size()); ++i)
        {
            auto item = combo.Items().GetAt(i).try_as<ComboBoxItem>();
            if (!item)
            {
                continue;
            }
            auto value = item.Tag();
            if (value && std::wstring(unbox_value<hstring>(value)) == tag)
            {
                combo.SelectedIndex(i);
                return;
            }
        }
    }

    void GraphicsPage::Reload()
    {
        loading_ = true;
        auto& context = AppContext::Get();
        GraphicsConfig& g = context.State().graphics;
        if (g.resolution == L"1080to4k")
        {
            g.dlss = L"performance";
        }

        SelectTag(ResolutionCombo(), g.resolution);
        SelectTag(SResCombo(), g.seriesSResolution);
        SelectTag(DlssCombo(), g.dlss);
        SelectTag(FrameGenCombo(), Fmt(L"%d", g.frameGeneration));
        SelectTag(FgTypeCombo(), g.frameGenerationType);
        SelectTag(FpsCombo(), Fmt(L"%d", g.fpsCap));
        SelectTag(TextureCombo(), Fmt(L"%d", g.textureRoomPercent));
        SelectTag(WorkersCombo(), Fmt(L"%d", g.pipelineWorkers));

        FullscreenToggle().IsOn(!g.fullscreenMode.empty());
        BorderlessToggle().IsOn(g.forceBorderless);
        AmbientOffToggle().IsOn(g.ambientOff);
        RtToggle().IsOn(g.rayTracing);
        HwRtToggle().IsOn(g.hardwareRayTracing);
        PreloadToggle().IsOn(g.preloadShaders);
        MfgToggle().IsOn(g.mfgUnlocker);
        ForceMfgToggle().IsOn(g.forceMfg);
        MovieGateToggle().IsOn(g.movieGate);
        FpsLineToggle().IsOn(g.fpsLine);
        PanelToggle().IsOn(g.statsPanel);
        SyncToggle().IsOn(g.syncF1);

        AmbientSlider().Value(g.ambient);
        ShadowSlider().Value(g.shadowLift);
        AmbientSlider().IsEnabled(!g.ambientOff);
        AmbientValueText().Text(hstring(Fmt(L"%.2f", g.ambient)));
        ShadowValueText().Text(hstring(Fmt(L"%.2f", g.shadowLift)));

        ApplySeriesVisuals();
        loading_ = false;
        UpdatePreview();
    }

    void GraphicsPage::ApplySeriesVisuals()
    {
        GraphicsConfig& g = AppContext::Get().State().graphics;
        bool dark = ActualTheme() == ElementTheme::Dark;
        Color selected = dark ? ColorHelper::FromArgb(0xFF, 0x1B, 0x2C, 0x44) : ColorHelper::FromArgb(0xFF, 0xE4, 0xED, 0xFF);
        Color normal = Colors::Transparent();
        Color border = dark ? ColorHelper::FromArgb(0xFF, 0x23, 0x30, 0x42) : ColorHelper::FromArgb(0xFF, 0xDC, 0xE5, 0xF0);
        SeriesXButton().Background(SolidColorBrush(g.seriesS ? normal : selected));
        SeriesXButton().BorderBrush(SolidColorBrush(border));
        SeriesXButton().BorderThickness(Thickness{1, 1, 1, 1});
        SeriesSButton().Background(SolidColorBrush(g.seriesS ? selected : normal));
        SeriesSButton().BorderBrush(SolidColorBrush(border));
        SeriesSButton().BorderThickness(Thickness{1, 1, 1, 1});

        ResolutionCombo().Visibility(g.seriesS ? Visibility::Collapsed : Visibility::Visible);
        SResRow().Visibility(g.seriesS ? Visibility::Visible : Visibility::Collapsed);
        bool fixedPerformance = !g.seriesS && g.resolution == L"1080to4k";
        if (fixedPerformance)
        {
            ResolutionHintText().Text(hstring(L"固定 DLSS 性能：1920×1080 场景 → 3840×2160 输出。需要 DLSS 可用。"));
            DlssHintText().Text(hstring(L"此档固定为 DLSS 性能，不能单独修改。"));
        }
        else
        {
            ResolutionHintText().Text(hstring(L"Series X 的输出尺寸；Series S 会落到 1080p 输出。"));
            DlssHintText().Text(hstring(g.seriesS
                                            ? L"Series S 的 DLSS 模式由场景尺寸决定：720 / 626 / 540 / 360。"
                                            : L"质量优先适合 1440p；4K 可以尝试平衡或性能。"));
        }
        DlssCombo().IsEnabled(!g.seriesS && !fixedPerformance);
    }

    void GraphicsPage::UpdatePreview()
    {
        auto& context = AppContext::Get();
        CommandPreviewText().Text(hstring(context.BuildCommandLine(false)));
    }

    void GraphicsPage::UpdateLeftPanel()
    {
        auto window = MainWindow::Current();
        if (window)
        {
            window->UpdateLeftPanel();
        }
    }

    void GraphicsPage::SaveAndRefresh()
    {
        AppContext::Get().Save();
        UpdatePreview();
        UpdateLeftPanel();
    }

    void GraphicsPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
    }

    void GraphicsPage::OnComboChanged(IInspectable const& sender, SelectionChangedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        auto combo = sender.try_as<ComboBox>();
        if (!combo || !combo.Tag())
        {
            return;
        }
        std::wstring name = std::wstring(unbox_value<hstring>(combo.Tag()));
        std::wstring value = SelectedTag(combo);
        GraphicsConfig& g = AppContext::Get().State().graphics;
        if (name == L"resolution")
        {
            g.resolution = value;
            if (value == L"1080to4k")
            {
                g.dlss = L"performance";
                loading_ = true;
                SelectTag(DlssCombo(), L"performance");
                loading_ = false;
            }
            ApplySeriesVisuals();
        }
        else if (name == L"sres")
        {
            g.seriesSResolution = value;
        }
        else if (name == L"dlss")
        {
            g.dlss = value;
        }
        else if (name == L"framegen")
        {
            g.frameGeneration = _wtoi(value.c_str());
        }
        else if (name == L"fgtype")
        {
            g.frameGenerationType = value;
        }
        else if (name == L"fps")
        {
            g.fpsCap = _wtoi(value.c_str());
        }
        else if (name == L"texture")
        {
            g.textureRoomPercent = _wtoi(value.c_str());
        }
        else if (name == L"workers")
        {
            g.pipelineWorkers = _wtoi(value.c_str());
        }
        SaveAndRefresh();
    }

    void GraphicsPage::OnToggleChanged(IInspectable const& sender, RoutedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        auto toggle = sender.try_as<ToggleSwitch>();
        if (!toggle || !toggle.Tag())
        {
            return;
        }
        std::wstring name = std::wstring(unbox_value<hstring>(toggle.Tag()));
        bool on = toggle.IsOn();
        GraphicsConfig& g = AppContext::Get().State().graphics;
        if (name == L"fullscreen")
        {
            g.fullscreenMode = on ? L"1" : L"";
            g.fullscreen = on;
            g.switches[L"VICTORY_FULLSCREEN"] = g.fullscreenMode;
        }
        else if (name == L"borderless") g.forceBorderless = on;
        else if (name == L"rt") g.rayTracing = on;
        else if (name == L"hwrt") g.hardwareRayTracing = on;
        else if (name == L"preload") g.preloadShaders = on;
        else if (name == L"mfg") g.mfgUnlocker = on;
        else if (name == L"forcefg") g.forceMfg = on;
        else if (name == L"moviegate") g.movieGate = on;
        else if (name == L"fpsline") g.fpsLine = on;
        else if (name == L"panel") g.statsPanel = on;
        else if (name == L"syncf1") g.syncF1 = on;
        else if (name == L"ambientoff")
        {
            g.ambientOff = on;
            AmbientSlider().IsEnabled(!on);
        }
        SaveAndRefresh();
    }

    void GraphicsPage::OnSliderChanged(IInspectable const& sender, Primitives::RangeBaseValueChangedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        auto slider = sender.try_as<Slider>();
        if (!slider || !slider.Tag())
        {
            return;
        }
        std::wstring name = std::wstring(unbox_value<hstring>(slider.Tag()));
        GraphicsConfig& g = AppContext::Get().State().graphics;
        if (name == L"ambient")
        {
            g.ambient = slider.Value();
            AmbientValueText().Text(hstring(Fmt(L"%.2f", g.ambient)));
        }
        else if (name == L"shadow")
        {
            g.shadowLift = slider.Value();
            ShadowValueText().Text(hstring(Fmt(L"%.2f", g.shadowLift)));
        }
        SaveAndRefresh();
    }

    void GraphicsPage::OnSeriesXClick(IInspectable const&, RoutedEventArgs const&)
    {
        GraphicsConfig& g = AppContext::Get().State().graphics;
        g.seriesS = false;
        AppContext::Get().Save();
        ApplySeriesVisuals();
        UpdatePreview();
        UpdateLeftPanel();
    }

    void GraphicsPage::OnSeriesSClick(IInspectable const&, RoutedEventArgs const&)
    {
        GraphicsConfig& g = AppContext::Get().State().graphics;
        g.seriesS = true;
        AppContext::Get().Save();
        ApplySeriesVisuals();
        UpdatePreview();
        UpdateLeftPanel();
    }

    void GraphicsPage::OnSyncNowClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring error;
        if (AppContext::Get().SyncF1Settings(error))
        {
            SyncStatusText().Text(hstring(Fmt(L"已写入 %ls", MenuFilePath(AppContext::Get().State().victoryHome).c_str())));
        }
        else
        {
            SyncStatusText().Text(hstring(L"写入失败：" + error));
        }
    }

    void GraphicsPage::OnOpenMenuClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring path = MenuFilePath(AppContext::Get().State().victoryHome);
        if (!FileExists(path))
        {
            MainWindow::Current()->ShowMessage(L"还没有设置文件", L"victory-settings.txt 会在第一次启动游戏后生成。可以先点「立即写入 F1」。");
            return;
        }
        OpenUrl(path);
    }

    void GraphicsPage::OnCopyCommandClick(IInspectable const&, RoutedEventArgs const&)
    {
        winrt::Windows::ApplicationModel::DataTransfer::DataPackage package;
        package.SetText(CommandPreviewText().Text());
        winrt::Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
        winrt::Windows::ApplicationModel::DataTransfer::Clipboard::Flush();
        SyncStatusText().Text(L"命令已复制到剪贴板。");
    }
}