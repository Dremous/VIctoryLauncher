#pragma once
#include "DiagnosticsPage.g.h"
#include "pch.h"

#include "Core/Checks.h"

namespace winrt::VictoryLauncher::implementation
{
    struct DiagnosticsPage : DiagnosticsPageT<DiagnosticsPage>
    {
        DiagnosticsPage();

        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshChecksClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnSafeModeClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshCacheClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenCacheClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPreloadClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnClearCacheClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnShaderToggleChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnShaderComboChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);
        void OnExportSupportClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenSupportClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenSupportFolderClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

    private:
        struct SupportBundleResult
        {
            bool ok = false;
            std::wstring zip;
            std::wstring folder;
            std::wstring error;
        };

        void RefreshAll();
        void RefreshChecks();
        void RefreshSystem();
        void RefreshCacheAsync();
        void LoadShaderSettings();
        void AddIssueCard(::VictoryLauncher::Core::CheckItem const& item);
        std::wstring BuildSystemReport() const;
        std::wstring BuildChecksReport() const;
        std::wstring GetSwitch(std::wstring const& key, std::wstring const& fallback = {}) const;
        void SetSwitch(std::wstring const& key, std::wstring const& value, std::wstring const& defaultValue);
        void SaveShaderChange(std::wstring const& message);
        SupportBundleResult BuildSupportBundle(std::wstring const& report, std::wstring const& checksReport, ::VictoryLauncher::Core::AppState const& state) const;
        winrt::fire_and_forget ConfirmSafeModeAsync();
        winrt::fire_and_forget ConfirmExportSupportAsync();
        winrt::fire_and_forget ConfirmClearCacheAsync();
        void StartSupportBundle(std::wstring const& report);

        std::vector<::VictoryLauncher::Core::CheckItem> issues_;
        std::wstring cachePath_;
        std::wstring supportZip_;
        std::wstring supportFolder_;
        bool loading_ = true;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct DiagnosticsPage : DiagnosticsPageT<DiagnosticsPage, implementation::DiagnosticsPage>
    {
    };
}
