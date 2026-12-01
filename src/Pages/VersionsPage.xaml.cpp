#include "pch.h"
#include "Pages/VersionsPage.xaml.h"
#if __has_include("VersionsPage.g.cpp")
#include "VersionsPage.g.cpp"
#endif

namespace winrt::VictoryLauncher::implementation
{
    VersionsPage::VersionsPage()
    {
        InitializeComponent();
    }
}
