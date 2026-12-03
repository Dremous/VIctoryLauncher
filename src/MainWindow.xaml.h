#pragma once
#include "MainWindow.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();
        ~MainWindow();

        static MainWindow* Current();
        void UpdateLeftPanel();
        void NavigateTo(int index);
        void ApplyTheme();
        HWND Handle() { return WindowHandle(); }
        winrt::fire_and_forget ShowMessage(std::wstring title, std::wstring text);

    public:
        void SelectPage(int index);
        void StartGame(bool preload);
        void OnGameExited();
        HWND WindowHandle();

        winrt::fire_and_forget PickRuntimeAsync();
        winrt::fire_and_forget PickGameAsync();

        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnNavClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnLaunchClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPreloadClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenProjectsClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenLogsClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPickRuntimeClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPickGameClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        HWND hwnd_ = nullptr;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
