#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/Util.h"
#include "Core/Version.h"

using namespace winrt::Microsoft::UI::Xaml;

namespace winrt::VictoryLauncher::implementation
{
    App::App()
    {
        ::VictoryLauncher::Core::InitializeLogging(::VictoryLauncher::Core::LauncherLogDirectory(), ::VictoryLauncher::Core::kLauncherVersion);
        ::VictoryLauncher::Core::InstallCrashHandlers();
        ::VictoryLauncher::Core::LogInfo(L"App constructor: logging initialized");
        try
        {
            InitializeComponent();
        }
        catch (winrt::hresult_error const& error)
        {
            ::VictoryLauncher::Core::LogException(L"App::InitializeComponent failed", error);
            throw;
        }
        catch (...)
        {
            ::VictoryLauncher::Core::LogError(L"App::InitializeComponent failed with unknown exception");
            throw;
        }
        UnhandledException([](IInspectable const&, UnhandledExceptionEventArgs const& args)
        {
#if defined _DEBUG && !defined DISABLE_XAML_GENERATED_BREAK_ON_UNHANDLED_EXCEPTION
            if (IsDebuggerPresent())
            {
                __debugbreak();
            }
#endif
            try
            {
                ::VictoryLauncher::Core::LogCrash(L"WinUI UnhandledException: " + std::wstring(args.Message()));
                std::wstring path = ::VictoryLauncher::Core::JoinPath(::VictoryLauncher::Core::LauncherLogDirectory(), L"crash.log");
                ::VictoryLauncher::Core::WriteTextFile(path, std::wstring(args.Message()));
            }
            catch (...)
            {
            }
        });
    }

    void App::OnLaunched(LaunchActivatedEventArgs const&)
    {
        ::VictoryLauncher::Core::LogInfo(L"OnLaunched: creating main window");
        auto window = winrt::make<MainWindow>();
        window.Activate();
    }
}
