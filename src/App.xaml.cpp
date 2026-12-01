#include "pch.h"
#include "App.xaml.h"
#include "MainWindow.xaml.h"
#include "Core/Paths.h"
#include "Core/Util.h"

using namespace winrt::Microsoft::UI::Xaml;

namespace winrt::VictoryLauncher::implementation
{
    App::App()
    {
        InitializeComponent();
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
                std::wstring path = ::VictoryLauncher::Core::JoinPath(::VictoryLauncher::Core::StateDirectory(), L"crash.log");
                ::VictoryLauncher::Core::WriteTextFile(path, std::wstring(args.Message()));
            }
            catch (...)
            {
            }
        });
    }

    void App::OnLaunched(LaunchActivatedEventArgs const&)
    {
        auto window = winrt::make<MainWindow>();
        window.Activate();
    }
}
