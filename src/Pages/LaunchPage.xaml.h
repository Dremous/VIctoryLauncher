#pragma once
#include "Pages/LaunchPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct LaunchPage : LaunchPageT<LaunchPage>
    {
        LaunchPage();
        void Reload();

    private:
        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPresetRecommended(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPresetPerformance(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPresetCompatibility(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void ApplyPreset(int preset);
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct LaunchPage : LaunchPageT<LaunchPage, implementation::LaunchPage>
    {
    };
}
