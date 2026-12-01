#include "pch.h"
#include "Pages/SettingsPage.xaml.h"
#if __has_include("SettingsPage.g.cpp")
#include "SettingsPage.g.cpp"
#endif

namespace winrt::VictoryLauncher::implementation
{
    SettingsPage::SettingsPage()
    {
        InitializeComponent();
    }
}
