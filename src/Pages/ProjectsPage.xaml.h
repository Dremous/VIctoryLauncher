#pragma once
#include "ProjectsPage.g.h"
#include "pch.h"
#include "Core/PortWatch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct ProjectsPage : ProjectsPageT<ProjectsPage>
    {
        ProjectsPage();
        void Reload();
        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnFilterChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);
        void OnSearchChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Controls::TextChangedEventArgs const& args);
        void OnProjectSelect(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenLink(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

    private:
        void ApplyCatalog(const ::VictoryLauncher::Core::PortWatchCatalog& catalog);
        void FetchCatalogAsync();
        bool Matches(const ::VictoryLauncher::Core::PortProject& project);
        winrt::Microsoft::UI::Xaml::Controls::Border BuildProjectCard(const ::VictoryLauncher::Core::PortProject& project);
        std::wstring selectedFilter_ = L"all";
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct ProjectsPage : ProjectsPageT<ProjectsPage, implementation::ProjectsPage>
    {
    };
}
