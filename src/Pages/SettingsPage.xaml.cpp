#include "pch.h"
#include "Pages/SettingsPage.xaml.h"
#include "SettingsPage.g.cpp"

#include "Core/AppContext.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/Util.h"
#include "MainWindow.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    SettingsPage::SettingsPage()
    {
        InitializeComponent();
    }

    void SettingsPage::Reload()
    {
        loading_ = true;
        auto& state = AppContext::Get().State();
        RuntimePathText().Text(hstring(state.runtimePath.empty() ? L"未选择" : state.runtimePath));
        GamePathText().Text(hstring(state.gameDir.empty() ? L"未选择" : state.gameDir));
        HomePathText().Text(hstring(state.victoryHome.empty() ? Fmt(L"默认：%ls", DefaultVictoryHome().c_str()) : state.victoryHome));
        StatePathText().Text(hstring(StateDirectory()));
        LogPathText().Text(hstring(LauncherLogDirectory()));
        AutoCheckToggle().IsOn(state.autoUpdateCheck);
        PrereleaseToggle().IsOn(state.includePrereleases);
        if (state.theme == L"dark")
        {
            ThemeCombo().SelectedIndex(1);
        }
        else if (state.theme == L"system")
        {
            ThemeCombo().SelectedIndex(2);
        }
        else
        {
            ThemeCombo().SelectedIndex(0);
        }
        loading_ = false;
    }

    void SettingsPage::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        Reload();
    }

    void SettingsPage::UpdateLeftPanel()
    {
        auto window = MainWindow::Current();
        if (window)
        {
            window->UpdateLeftPanel();
        }
    }

    void SettingsPage::OnPickRuntimeClick(IInspectable const&, RoutedEventArgs const&)
    {
        PickRuntimeAsync();
    }

    void SettingsPage::OnPickGameClick(IInspectable const&, RoutedEventArgs const&)
    {
        PickGameAsync();
    }

    void SettingsPage::OnPickHomeClick(IInspectable const&, RoutedEventArgs const&)
    {
        PickHomeAsync();
    }

    void SettingsPage::OnResetHomeClick(IInspectable const&, RoutedEventArgs const&)
    {
        AppContext::Get().State().victoryHome.clear();
        AppContext::Get().Save();
        Reload();
    }

    void SettingsPage::OnOpenRuntimeFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring path = AppContext::Get().Runtime().path.empty()
                                ? RuntimeInstallDirectory()
                                : ParentDirectory(AppContext::Get().Runtime().path);
        EnsureDirectory(path);
        OpenFolder(path);
    }

    void SettingsPage::OnOpenGameFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::wstring path = AppContext::Get().State().gameDir;
        if (path.empty())
        {
            MainWindow::Current()->ShowMessage(L"还没有游戏目录", L"请先选择包含 game_scarlett_master.exe 的目录。");
            return;
        }
        OpenFolder(path);
    }

    void SettingsPage::OnOpenStateFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        EnsureDirectory(StateDirectory());
        OpenFolder(StateDirectory());
    }

    void SettingsPage::OnOpenLogFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        EnsureDirectory(LauncherLogDirectory());
        OpenFolder(LauncherLogDirectory());
    }

    void SettingsPage::OnAutoCheckToggled(IInspectable const&, RoutedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        AppContext::Get().State().autoUpdateCheck = AutoCheckToggle().IsOn();
        AppContext::Get().Save();
    }

    void SettingsPage::OnPrereleaseToggled(IInspectable const&, RoutedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        AppContext::Get().State().includePrereleases = PrereleaseToggle().IsOn();
        AppContext::Get().Save();
    }

    void SettingsPage::OnThemeChanged(IInspectable const&, SelectionChangedEventArgs const&)
    {
        if (loading_)
        {
            return;
        }
        int index = ThemeCombo().SelectedIndex();
        std::wstring theme = index == 1 ? L"dark" : (index == 2 ? L"system" : L"light");
        AppContext::Get().State().theme = theme;
        AppContext::Get().Save();
        auto window = MainWindow::Current();
        if (window)
        {
            window->ApplyTheme();
        }
    }

    void SettingsPage::OnGoVersionsClick(IInspectable const&, RoutedEventArgs const&)
    {
        auto window = MainWindow::Current();
        if (window)
        {
            window->NavigateTo(1);
        }
    }

    void SettingsPage::OnOpenTokenHelpClick(IInspectable const&, RoutedEventArgs const&)
    {
        OpenUrl(L"https://docs.github.com/en/rest/using-the-rest-api/rate-limits-for-the-rest-api");
    }

    void SettingsPage::OnOpenUpstreamClick(IInspectable const&, RoutedEventArgs const&)
    {
        OpenUrl(L"https://github.com/trustno1-coder/VIctory-NVIDIA");
    }

    void SettingsPage::OnOpenReleasesClick(IInspectable const&, RoutedEventArgs const&)
    {
        OpenUrl(L"https://github.com/trustno1-coder/VIctory-NVIDIA/releases");
    }

    void SettingsPage::OnOpenLauncherRepoClick(IInspectable const&, RoutedEventArgs const&)
    {
        OpenUrl(L"https://github.com/Dremous/VIctoryLauncher");
    }

    void SettingsPage::OnOpenPclClick(IInspectable const&, RoutedEventArgs const&)
    {
        OpenUrl(L"https://github.com/Meloong-Git/PCL");
    }

    winrt::fire_and_forget SettingsPage::PickRuntimeAsync()
    {
        auto lifetime = get_strong();
        winrt::Windows::Storage::Pickers::FileOpenPicker picker;
        picker.SuggestedStartLocation(winrt::Windows::Storage::Pickers::PickerLocationId::ComputerFolder);
        picker.FileTypeFilter().Append(L".exe");
        picker.as<IInitializeWithWindow>()->Initialize(MainWindow::Current()->Handle());
        auto file = co_await picker.PickSingleFileAsync();
        if (!file)
        {
            co_return;
        }
        AppContext::Get().SetRuntimePath(std::wstring(file.Path()));
        Reload();
        UpdateLeftPanel();
    }

    winrt::fire_and_forget SettingsPage::PickGameAsync()
    {
        auto lifetime = get_strong();
        winrt::Windows::Storage::Pickers::FolderPicker picker;
        picker.SuggestedStartLocation(winrt::Windows::Storage::Pickers::PickerLocationId::ComputerFolder);
        picker.FileTypeFilter().Append(L"*");
        picker.as<IInitializeWithWindow>()->Initialize(MainWindow::Current()->Handle());
        auto folder = co_await picker.PickSingleFolderAsync();
        if (!folder)
        {
            co_return;
        }
        AppContext::Get().SetGameDirectory(std::wstring(folder.Path()));
        Reload();
        UpdateLeftPanel();
    }

    winrt::fire_and_forget SettingsPage::PickHomeAsync()
    {
        auto lifetime = get_strong();
        winrt::Windows::Storage::Pickers::FolderPicker picker;
        picker.SuggestedStartLocation(winrt::Windows::Storage::Pickers::PickerLocationId::ComputerFolder);
        picker.FileTypeFilter().Append(L"*");
        picker.as<IInitializeWithWindow>()->Initialize(MainWindow::Current()->Handle());
        auto folder = co_await picker.PickSingleFolderAsync();
        if (!folder)
        {
            co_return;
        }
        AppContext::Get().State().victoryHome = std::wstring(folder.Path());
        AppContext::Get().Save();
        Reload();
    }
}