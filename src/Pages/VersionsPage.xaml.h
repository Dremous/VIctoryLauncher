#pragma once
#include "VersionsPage.g.h"
#include "pch.h"
#include "Core/GitHubClient.h"

namespace winrt::VictoryLauncher::implementation
{
    struct VersionsPage : VersionsPageT<VersionsPage>
    {
        VersionsPage();

    public:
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
        void OnCheckLauncherClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnUpdateLauncherClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        winrt::fire_and_forget PickRuntimeAsync();
        winrt::fire_and_forget UpdateToAsync(int releaseIndex, int assetIndex);
        winrt::fire_and_forget LauncherUpdateAsync();

        void RefreshLocal();
        void CheckUpdates();
        void ApplyReleases(::VictoryLauncher::Core::ReleaseQuery const& query);
        void ApplyLauncherReleases(::VictoryLauncher::Core::ReleaseQuery const& query);
        void PopulateOlderRows();
        int FindExeAsset(const ::VictoryLauncher::Core::ReleaseInfo& release) const;
        int FindLauncherAsset(const ::VictoryLauncher::Core::ReleaseInfo& release) const;
        std::wstring MetaLine(const ::VictoryLauncher::Core::ReleaseInfo& release) const;
        void UpdateLeftPanel();

        std::vector<::VictoryLauncher::Core::ReleaseInfo> releases_;
        std::vector<::VictoryLauncher::Core::ReleaseInfo> launcherReleases_;
        int latestAsset_ = -1;
        int launcherAsset_ = -1;
        std::atomic<bool> cancel_{false};
        bool checked_ = false;
        bool launcherUpdated_ = false;
        std::wstring launcherPendingTag_;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct VersionsPage : VersionsPageT<VersionsPage, implementation::VersionsPage>
    {
    };
}
