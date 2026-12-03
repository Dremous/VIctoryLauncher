#pragma once
#include "LaunchPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct LaunchPage : LaunchPageT<LaunchPage>
    {
        LaunchPage();
        void Reload();

    public:
        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenProjects(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnSaveArguments(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnResetArguments(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnWorkingDirChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);

    private:
        bool updating_ = false;
        std::wstring loadedProjectId_;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct LaunchPage : LaunchPageT<LaunchPage, implementation::LaunchPage>
    {
    };
}
