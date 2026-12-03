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
        void AddIssueCard(::VictoryLauncher::Core::CheckItem const& item);
        std::wstring BuildSystemReport() const;
        std::wstring BuildChecksReport() const;
        SupportBundleResult BuildSupportBundle(std::wstring const& report, std::wstring const& checksReport) const;

        std::vector<::VictoryLauncher::Core::CheckItem> issues_;
        std::wstring supportZip_;
        std::wstring supportFolder_;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct DiagnosticsPage : DiagnosticsPageT<DiagnosticsPage, implementation::DiagnosticsPage>
    {
    };
}
