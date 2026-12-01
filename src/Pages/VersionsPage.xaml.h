#pragma once
#include "Pages/VersionsPage.g.h"
#include "pch.h"
#include "Core/GitHubClient.h"

namespace winrt::VictoryLauncher::implementation
{
    struct VersionsPage : VersionsPageT<VersionsPage>
    {
        VersionsPage();

    private:
        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshLocalClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnPickRuntimeClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenRuntimeFolderClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenReleasesClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnCheckClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnUpdateLatestClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOlder1Click(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOlder2Click(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOlder3Click(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        winrt::fire_and_forget PickRuntimeAsync();
        winrt::fire_and_forget UpdateToAsync(int releaseIndex, int assetIndex);

        void RefreshLocal();
        void CheckUpdates();
        void ApplyReleases(Core::ReleaseQuery const& query);
        void PopulateOlderRows();
        int FindExeAsset(const Core::ReleaseInfo& release) const;
        std::wstring MetaLine(const Core::ReleaseInfo& release) const;
        void UpdateLeftPanel();

        std::vector<Core::ReleaseInfo> releases_;
        int latestAsset_ = -1;
        std::atomic<bool> cancel_{false};
        bool checked_ = false;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct VersionsPage : VersionsPageT<VersionsPage, implementation::VersionsPage>
    {
    };
}
