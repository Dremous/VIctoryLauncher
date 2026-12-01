#include "pch.h"
#include "Pages/AdvancedPage.xaml.h"
#if __has_include("AdvancedPage.g.cpp")
#include "AdvancedPage.g.cpp"
#endif

namespace winrt::VictoryLauncher::implementation
{
    AdvancedPage::AdvancedPage()
    {
        InitializeComponent();
    }
}
