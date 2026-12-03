#include "pch.h"
#include "MainWindow.xaml.h"
#include "MainWindow.g.cpp"

#include "Core/AppContext.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/Util.h"
#include "Pages/LaunchPage.xaml.h"
#include "Pages/ProjectsPage.xaml.h"
#include "Pages/VersionsPage.xaml.h"
#include "Pages/DiagnosticsPage.xaml.h"
#include "Pages/LogsPage.xaml.h"
#include "Pages/SettingsPage.xaml.h"

using namespace winrt;
using namespace winrt::Microsoft::UI;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media;
using winrt::Windows::UI::Color;
using namespace ::VictoryLauncher::Core;

namespace winrt::VictoryLauncher::implementation
{
    namespace
    {
        MainWindow* g_current = nullptr;

        Brush StatusBrush(bool ok)
        {
            if (ok)
            {
                return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0x2E, 0xA6, 0x6A));
            }
            return SolidColorBrush(ColorHelper::FromArgb(0xFF, 0xE5, 0x48, 0x4B));
        }
    }

    MainWindow::MainWindow()
    {
        LogInfo(L"MainWindow: InitializeComponent");
        InitializeComponent();
        g_current = this;

        LogInfo(L"MainWindow: initializing app context");
        AppContext::Get().Initialize();
        ApplyTheme();

        auto window = AppWindow();
        auto area = winrt::Microsoft::UI::Windowing::DisplayArea::GetFromWindowId(window.Id(), winrt::Microsoft::UI::Windowing::DisplayAreaFallback::Primary);
        auto work = area.WorkArea();

        // AppWindow.Resize takes physical pixels. Use the monitor DPI so the
        // window keeps the same logical size on 1080p, 1440p and 4K displays
        // instead of shrinking to a postage stamp at 150%/200% scaling.
        const double scale = static_cast<double>(GetDpiForWindow(WindowHandle())) / 96.0;
        LogInfo(Fmt(L"MainWindow: dpi scale %.2f, work area %dx%d", scale, work.Width, work.Height));
        int width = static_cast<int>(1360.0 * scale);
        int height = static_cast<int>(860.0 * scale);
        width = (std::max)(width, static_cast<int>(1000.0 * scale));
        height = (std::max)(height, static_cast<int>(660.0 * scale));
        width = (std::min)(width, work.Width - 32);
        height = (std::min)(height, work.Height - 32);
        window.Resize({width, height});
        window.Move({work.X + (work.Width - width) / 2, work.Y + (work.Height - height) / 2});
        LogInfo(Fmt(L"MainWindow: final window %dx%d physical pixels", width, height));

        ExtendsContentIntoTitleBar(true);
        SetTitleBar(TitleBarDragRegion());
        auto titleBar = window.TitleBar();
        titleBar.ButtonBackgroundColor(Colors::Transparent());
        titleBar.ButtonInactiveBackgroundColor(Colors::Transparent());
        titleBar.ButtonForegroundColor(Colors::White());
        titleBar.ButtonHoverBackgroundColor(ColorHelper::FromArgb(0x22, 0xFF, 0xFF, 0xFF));
        titleBar.ButtonPressedBackgroundColor(ColorHelper::FromArgb(0x33, 0xFF, 0xFF, 0xFF));
        titleBar.ButtonInactiveForegroundColor(ColorHelper::FromArgb(0xB4, 0xFF, 0xFF, 0xFF));

        // The UI exe carries the same V icon as the single-file stub. Setting
        // WM_SETICON explicitly keeps the taskbar/Alt-Tab icon correct even
        // when WinUI creates its window class before the shell queries it.
        HICON largeIcon = reinterpret_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
                                                             IMAGE_ICON, 32, 32, LR_SHARED));
        HICON smallIcon = reinterpret_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1),
                                                             IMAGE_ICON, 16, 16, LR_SHARED));
        if (largeIcon)
        {
            SendMessageW(WindowHandle(), WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(largeIcon));
        }
        if (smallIcon)
        {
            SendMessageW(WindowHandle(), WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon));
        }

        SelectPage(0);
    }

    MainWindow::~MainWindow()
    {
        if (g_current == this)
        {
            g_current = nullptr;
        }
    }

    MainWindow* MainWindow::Current()
    {
        return g_current;
    }

    HWND MainWindow::WindowHandle()
    {
        if (!hwnd_)
        {
            winrt::com_ptr<::IWindowNative> native;
            winrt::check_hresult(winrt::get_unknown(*this)->QueryInterface(winrt::guid_of<::IWindowNative>(), native.put_void()));
            native->get_WindowHandle(&hwnd_);
        }
        return hwnd_;
    }

    void MainWindow::ApplyTheme()
    {
        std::wstring theme = AppContext::Get().State().theme;
        ElementTheme value = ElementTheme::Default;
        if (theme == L"light")
        {
            value = ElementTheme::Light;
        }
        else if (theme == L"dark")
        {
            value = ElementTheme::Dark;
        }
        RootGrid().RequestedTheme(value);
    }

    void MainWindow::SelectPage(int index)
    {
        LogInfo(Fmt(L"Navigate: page index %d", index));
        std::array<Button, 6> buttons{NavLaunch(), NavProjects(), NavVersions(), NavDiagnostics(), NavLogs(), NavSettings()};
        for (size_t i = 0; i < buttons.size(); ++i)
        {
            if (static_cast<int>(i) == index)
            {
                buttons[i].Background(SolidColorBrush(ColorHelper::FromArgb(0x38, 0xFF, 0xFF, 0xFF)));
            }
            else
            {
                buttons[i].Background(SolidColorBrush(Colors::Transparent()));
            }
        }

        switch (index)
        {
        case 0:
            ContentFrame().Navigate(xaml_typename<winrt::VictoryLauncher::LaunchPage>());
            break;
        case 1:
            ContentFrame().Navigate(xaml_typename<winrt::VictoryLauncher::ProjectsPage>());
            break;
        case 2:
            ContentFrame().Navigate(xaml_typename<winrt::VictoryLauncher::VersionsPage>());
            break;
        case 3:
            ContentFrame().Navigate(xaml_typename<winrt::VictoryLauncher::DiagnosticsPage>());
            break;
        case 4:
            ContentFrame().Navigate(xaml_typename<winrt::VictoryLauncher::LogsPage>());
            break;
        case 5:
            ContentFrame().Navigate(xaml_typename<winrt::VictoryLauncher::SettingsPage>());
            break;
        default:
            break;
        }
        UpdateLeftPanel();
    }

    void MainWindow::NavigateTo(int index)
    {
        SelectPage(index);
    }

    void MainWindow::UpdateLeftPanel()
    {
        auto& context = AppContext::Get();
        const PortProject* project = context.SelectedProject();
        ProjectNameText().Text(hstring(project ? project->name : L"未选择项目"));
        ProjectScoreText().Text(hstring(project ? Fmt(L"%.1f%%", project->score.score) : L"—"));
        ProjectStageText().Text(hstring(project ? project->score.reachedLabel : L"PortWatch 可游玩度"));
        ProjectAdapterText().Text(hstring(project ? project->adapter.label : L"选择一个项目开始"));
        ProjectDot().Fill(StatusBrush(project != nullptr));

        RuntimeVersionText().Text(hstring(context.RuntimeVersionLabel()));
        RuntimePathText().Text(hstring(context.Runtime().path.empty() ? L"选择项目对应的运行库 exe" : context.Runtime().path));
        RuntimeDot().Fill(StatusBrush(context.Runtime().found));

        std::wstring gameExe = context.GameExe();
        GameFolderText().Text(hstring(context.State().gameDir.empty() ? L"未选择游戏目录" : context.State().gameDir));
        GameExeText().Text(hstring(gameExe.empty() ? L"需要包含 game_scarlett_master.exe" : gameExe));
        GameDot().Fill(StatusBrush(!gameExe.empty()));

        bool running = context.IsGameRunning();
        LaunchButton().IsEnabled(context.CanLaunch() && !running);
        if (running)
        {
            LaunchButtonSub().Text(L"游戏运行中…");
        }
        else if (!project)
        {
            LaunchButtonSub().Text(L"请先选择一个 PortWatch 项目");
        }
        else if (!context.Runtime().found)
        {
            LaunchButtonSub().Text(L"请选择这个项目对应的运行库");
        }
        else if (gameExe.empty())
        {
            LaunchButtonSub().Text(L"请选择包含游戏本体的目录");
        }
        else
        {
            LaunchButtonSub().Text(hstring(project->adapter.label + L" · " + project->score.reachedLabel));
        }
        ProfileSummaryText().Text(hstring(context.ProfileSummary()));
        TitleStatusText().Text(hstring(running ? L"游戏运行中" : (context.CanLaunch() ? L"就绪" : L"待配置")));
    }

    void MainWindow::StartGame(bool preload)
    {
        auto& context = AppContext::Get();
        LogInfo(Fmt(L"Launch requested: preload=%d", preload ? 1 : 0));
        if (!context.CanLaunch())
        {
            LogWarn(L"Launch rejected: project, runtime or game directory is not configured");
            ShowMessage(L"还不能启动", L"请先在项目库里选择项目，再选择对应的运行库和包含 game_scarlett_master.exe 的游戏目录。");
            return;
        }
        if (context.IsGameRunning())
        {
            LogWarn(L"Launch rejected: game already running");
            ShowMessage(L"游戏已在运行", L"请先关闭当前的游戏窗口。");
            return;
        }

        std::wstring error;
        if (!context.Launch(preload, error))
        {
            LogError(L"Launch failed: " + error);
            ShowMessage(L"启动失败", error);
            UpdateLeftPanel();
            return;
        }

        LaunchButton().IsEnabled(false);
        LaunchButtonSub().Text(L"游戏运行中…");
        TitleStatusText().Text(L"游戏运行中");

        DWORD pid = context.LastProcessId();
        LogInfo(L"Launch succeeded, game pid " + std::to_wstring(pid));
        auto queue = DispatcherQueue();
        std::thread([this, pid, queue]()
        {
            HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, pid);
            if (process)
            {
                WaitForSingleObject(process, INFINITE);
                CloseHandle(process);
            }
            LogInfo(L"Game process exited");
            queue.TryEnqueue([this]()
            {
                OnGameExited();
            });
        }).detach();
    }

    void MainWindow::OnGameExited()
    {
        UpdateLeftPanel();
        auto current = ContentFrame().Content();
        if (current)
        {
            auto page = current.try_as<winrt::VictoryLauncher::LaunchPage>();
            if (page)
            {
                auto implementation = winrt::get_self<winrt::VictoryLauncher::implementation::LaunchPage>(page);
                implementation->Reload();
            }
        }
    }

    void MainWindow::OnLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        UpdateLeftPanel();
    }

    void MainWindow::OnNavClick(IInspectable const& sender, RoutedEventArgs const&)
    {
        auto button = sender.try_as<Button>();
        if (!button)
        {
            return;
        }
        auto tag = unbox_value<hstring>(button.Tag());
        SelectPage(_wtoi(tag.c_str()));
    }

    void MainWindow::OnLaunchClick(IInspectable const&, RoutedEventArgs const&)
    {
        StartGame(false);
    }

    void MainWindow::OnPreloadClick(IInspectable const&, RoutedEventArgs const&)
    {
        StartGame(true);
    }

    void MainWindow::OnOpenLogsClick(IInspectable const&, RoutedEventArgs const&)
    {
        ::VictoryLauncher::Core::OpenFolder(LauncherLogDirectory());
    }

    void MainWindow::OnOpenProjectsClick(IInspectable const&, RoutedEventArgs const&)
    {
        NavigateTo(1);
    }

    void MainWindow::OnPickRuntimeClick(IInspectable const&, RoutedEventArgs const&)
    {
        PickRuntimeAsync();
    }

    void MainWindow::OnPickGameClick(IInspectable const&, RoutedEventArgs const&)
    {
        PickGameAsync();
    }

    winrt::fire_and_forget MainWindow::PickRuntimeAsync()
    {
        winrt::Windows::Storage::Pickers::FileOpenPicker picker;
        picker.SuggestedStartLocation(winrt::Windows::Storage::Pickers::PickerLocationId::ComputerFolder);
        picker.FileTypeFilter().Append(L".exe");
        picker.as<IInitializeWithWindow>()->Initialize(WindowHandle());
        auto file = co_await picker.PickSingleFileAsync();
        if (!file)
        {
            co_return;
        }
        auto& context = AppContext::Get();
        context.SetRuntimePath(std::wstring(file.Path()));
        UpdateLeftPanel();
        if (!context.CanLaunch())
        {
            ShowMessage(L"已选择运行库", L"还没有找到游戏本体。请选择包含 game_scarlett_master.exe 的目录。");
        }
    }

    winrt::fire_and_forget MainWindow::PickGameAsync()
    {
        winrt::Windows::Storage::Pickers::FolderPicker picker;
        picker.SuggestedStartLocation(winrt::Windows::Storage::Pickers::PickerLocationId::ComputerFolder);
        picker.FileTypeFilter().Append(L"*");
        picker.as<IInitializeWithWindow>()->Initialize(WindowHandle());
        auto folder = co_await picker.PickSingleFolderAsync();
        if (!folder)
        {
            co_return;
        }
        auto& context = AppContext::Get();
        context.SetGameDirectory(std::wstring(folder.Path()));
        UpdateLeftPanel();
        if (context.GameExe().empty())
        {
            ShowMessage(L"目录里没有游戏本体", L"这个目录里没有 game_scarlett_master.exe。请选择包含游戏本体的目录。");
        }
    }

    winrt::fire_and_forget MainWindow::ShowMessage(std::wstring title, std::wstring text)
    {
        LogWarn(L"Dialog: " + title + L" - " + text);
        ContentDialog dialog;
        dialog.Title(box_value(hstring(title)));
        dialog.Content(box_value(hstring(text)));
        dialog.CloseButtonText(L"确定");
        if (auto root = Content().XamlRoot())
        {
            dialog.XamlRoot(root);
        }
        try
        {
            co_await dialog.ShowAsync();
        }
        catch (winrt::hresult_error const& error)
        {
            LogException(L"ContentDialog.ShowAsync failed", error);
        }
        catch (...)
        {
            LogError(L"ContentDialog.ShowAsync failed with unknown exception");
        }
    }
}