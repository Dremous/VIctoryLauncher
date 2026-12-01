#include "pch.h"
#include "Pages/AdvancedPage.xaml.h"
#if __has_include("AdvancedPage.g.cpp")
#include "AdvancedPage.g.cpp"
#endif

#include "Core/AppContext.h"
#include "Core/Paths.h"
#include "Core/Util.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        bool ParseSize(std::wstring text, uint32_t& width, uint32_t& height)
        {
            text = ReplaceAll(text, L"×", L"x");
            text = ReplaceAll(text, L"X", L"x");
            auto parts = Split(text, L'x');
            if (parts.size() != 2)
            {
                return false;
            }
            int w = _wtoi(Trim(parts[0]).c_str());
            int h = _wtoi(Trim(parts[1]).c_str());
            if (w < 1280 || w > 7680 || h < 720 || h > 4320)
            {
                return false;
            }
            if (w % 2 || h % 2)
            {
                return false;
            }
            width = static_cast<uint32_t>(w);
            height = static_cast<uint32_t>(h);
            return true;
        }

        std::wstring SwitchesText(const std::map<std::wstring, std::wstring>& switches)
        {
            std::wstring text;
            for (const auto& [name, value] : switches)
            {
                text += name + L"=" + value + L"\r\n";
            }
            return text;
        }
    }

    AdvancedPage::AdvancedPage()
    {
        InitializeComponent();
    }

    void AdvancedPage::Reload()
    {
        auto& context = AppContext::Get();
        GraphicsConfig& g = context.State().graphics;
        NativeSizeBox().Text(hstring(g.nativeSize));
        EnvBox().Text(hstring(g.extraEnv));
        ArgsBox().Text(hstring(g.extraArgs));
        SwitchesBox().Text(hstring(SwitchesText(g.switches)));
        NativeSizeStatus().Text(L"");
        EnvStatus().Text(L"");
        ArgsStatus().Text(L"");
        SwitchesStatus().Text(L"");
        MaintenanceStatus().Text(L"");
    }

    void AdvancedPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
    }

    void AdvancedPage::UpdateLeftPanel()
    {
        auto window = MainWindow::Current();
        if (window)
        {
            window->UpdateLeftPanel();
        }
    }

    void AdvancedPage::OnApplyNativeSizeClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring text = Trim(std::wstring(NativeSizeBox().Text()));
        GraphicsConfig& g = AppContext::Get().State().graphics;
        if (text.empty())
        {
            g.nativeSize.clear();
            AppContext::Get().Save();
            NativeSizeStatus().Text(L"已设为自动。");
            return;
        }
        uint32_t width = 0;
        uint32_t height = 0;
        if (!ParseSize(text, width, height))
        {
            NativeSizeStatus().Text(L"尺寸无效：需要 1280–7680 × 720–4320 的偶数。");
            return;
        }
        g.nativeSize = Fmt(L"%ux%u", width, height);
        AppContext::Get().Save();
        NativeSizeBox().Text(hstring(g.nativeSize));
        NativeSizeStatus().Text(L"已保存，写入 VICTORY_NATIVE_SIZE。");
    }

    void AdvancedPage::OnSaveEnvClick(IInspectable const&, RoutedEventArgs const&)
    {
        AppContext::Get().State().graphics.extraEnv = std::wstring(EnvBox().Text());
        AppContext::Get().Save();
        EnvStatus().Text(L"已保存，下次启动生效。");
    }

    void AdvancedPage::OnClearEnvClick(IInspectable const&, RoutedEventArgs const&)
    {
        EnvBox().Text(L"");
        AppContext::Get().State().graphics.extraEnv.clear();
        AppContext::Get().Save();
        EnvStatus().Text(L"已清空。");
    }

    void AdvancedPage::OnSaveSwitchesClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::map<std::wstring, std::wstring> switches;
        int invalid = 0;
        for (const auto& line : SplitLines(std::wstring(SwitchesBox().Text())))
        {
            std::wstring value = Trim(line);
            if (value.empty() || StartsWithInsensitive(value, L"#"))
            {
                continue;
            }
            size_t equals = value.find(L'=');
            if (equals == std::wstring::npos)
            {
                ++invalid;
                continue;
            }
            std::wstring name = Trim(value.substr(0, equals));
            std::wstring setting = Trim(value.substr(equals + 1));
            if (!StartsWithInsensitive(name, L"VICTORY_"))
            {
                ++invalid;
                continue;
            }
            switches[name] = setting;
        }
        if (invalid)
        {
            SwitchesStatus().Text(Fmt(L"有 %d 行格式不对：需要 VICTORY_NAME=VALUE。", invalid));
            return;
        }
        AppContext::Get().State().graphics.switches = switches;
        AppContext::Get().Save();
        SwitchesStatus().Text(Fmt(L"已保存 %d 个开关。", static_cast<int>(switches.size())));
    }

    void AdvancedPage::OnSaveArgsClick(IInspectable const&, RoutedEventArgs const&)
    {
        AppContext::Get().State().graphics.extraArgs = Trim(std::wstring(ArgsBox().Text()));
        AppContext::Get().Save();
        ArgsStatus().Text(L"已保存，追加到 play 命令末尾。");
    }

    winrt::fire_and_forget AdvancedPage::ClearShadersAsync()
    {
        auto lifetime = get_strong();
        ContentDialog dialog;
        dialog.XamlRoot(XamlRoot());
        dialog.Title(box_value(hstring(L"清除着色器缓存？")));
        dialog.Content(box_value(hstring(L"下次启动会重新翻译并构建全部着色器，可能需要数分钟。")));
        dialog.PrimaryButtonText(L"清除");
        dialog.CloseButtonText(L"取消");
        dialog.DefaultButton(ContentDialogButton::Primary);
        ContentDialogResult result = co_await dialog.ShowAsync();
        if (result != ContentDialogResult::Primary)
        {
            co_return;
        }
        std::wstring error;
        if (AppContext::Get().RunTool(L"clear-shaders", error))
        {
            MaintenanceStatus().Text(L"已启动 clear-shaders，请在控制台窗口查看进度。");
        }
        else
        {
            MaintenanceStatus().Text(hstring(L"失败：" + error));
        }
    }

    void AdvancedPage::OnClearShadersClick(IInspectable const&, RoutedEventArgs const&)
    {
        ClearShadersAsync();
    }

    void AdvancedPage::OnResetGraphicsClick(IInspectable const&, RoutedEventArgs const&)
    {
        auto& context = AppContext::Get();
        context.State().graphics = GraphicsConfig{};
        context.Save();
        Reload();
        UpdateLeftPanel();
        MaintenanceStatus().Text(L"画面设置已恢复为默认。");
    }

    void AdvancedPage::OnOpenHomeClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring home = DefaultVictoryHome();
        EnsureDirectory(home);
        OpenFolder(home);
    }
}
