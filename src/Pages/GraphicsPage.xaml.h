#pragma once
#include "Pages/GraphicsPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct GraphicsPage : GraphicsPageT<GraphicsPage>
    {
        GraphicsPage();
        void Reload();

    private:
        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnComboChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);
        void OnToggleChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnSliderChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Controls::Primitives::RangeBaseValueChangedEventArgs const& args);
        void OnSeriesXClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnSeriesSClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnSyncNowClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenMenuClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnCopyCommandClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void ApplySeriesVisuals();
        void UpdatePreview();
        void UpdateLeftPanel();
        void SaveAndRefresh();
        std::wstring SelectedTag(winrt::Microsoft::UI::Xaml::Controls::ComboBox const& combo);
        void SelectTag(winrt::Microsoft::UI::Xaml::Controls::ComboBox const& combo, std::wstring_view tag);

        bool loading_ = true;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct GraphicsPage : GraphicsPageT<GraphicsPage, implementation::GraphicsPage>
    {
    };
}
