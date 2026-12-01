#pragma once
#include "F1Page.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct F1Page : F1PageT<F1Page>
    {
        F1Page();
        void Reload();

        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnSearchTextChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Controls::TextChangedEventArgs const& args);
        void OnSyncClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

    private:
        struct RowEntry
        {
            std::wstring search;
            winrt::Microsoft::UI::Xaml::FrameworkElement element{ nullptr };
        };

        std::wstring GetF1Value(std::wstring const& key);
        void SetF1Value(std::wstring const& key, std::wstring const& value, std::wstring const& defaultValue);
        void AddGroupHeader(std::wstring const& group);
        winrt::Microsoft::UI::Xaml::FrameworkElement CreateRow(std::wstring const& key);
        winrt::Microsoft::UI::Xaml::Controls::Control CreateControl(std::wstring const& key);
        void SaveAndRefresh();
        void ApplyFilter();

        bool loading_ = true;
        std::vector<RowEntry> rows_;
        std::wstring currentGroup_;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct F1Page : F1PageT<F1Page, implementation::F1Page>
    {
    };
}
