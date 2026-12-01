#pragma once
#include "LogsPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct LogsPage : LogsPageT<LogsPage>
    {
        LogsPage();
        void Reload();

    public:
        void OnLoaded(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnRefreshClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenFolderClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenLauncherFolderClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnLogSelectionChanged(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Controls::SelectionChangedEventArgs const& args);
        void OnCopyPathClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);
        void OnOpenFileClick(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::RoutedEventArgs const& args);

        void LoadLog(int index);

        std::vector<std::wstring> paths_;
        std::wstring currentPath_;
        bool loading_ = false;
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct LogsPage : LogsPageT<LogsPage, implementation::LogsPage>
    {
    };
}
