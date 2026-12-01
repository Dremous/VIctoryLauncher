#include "pch.h"
#include "Pages/LogsPage.xaml.h"
#if __has_include("LogsPage.g.cpp")
#include "LogsPage.g.cpp"
#endif

namespace winrt::VictoryLauncher::implementation
{
    LogsPage::LogsPage()
    {
        InitializeComponent();
    }
}
