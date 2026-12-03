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
        void OnCheckLauncherClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnUpdateLauncherClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenReleasesClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenLauncherRepoClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        winrt::fire_and_forget LauncherUpdateAsync();
        void ApplyLauncherReleases(::VictoryLauncher::Core::ReleaseQuery const& query);
        int FindLauncherAsset(const ::VictoryLauncher::Core::ReleaseInfo& release) const;
        std::wstring MetaLine(const ::VictoryLauncher::Core::ReleaseInfo& release) const;

        std::vector<::VictoryLauncher::Core::ReleaseInfo> launcherReleases_;
        int launcherAsset_ = -1;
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
