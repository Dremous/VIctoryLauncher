#include "pch.h"
#include "Pages/GraphicsPage.xaml.h"
#if __has_include("GraphicsPage.g.cpp")
#include "GraphicsPage.g.cpp"
#endif

namespace winrt::VictoryLauncher::implementation
{
    GraphicsPage::GraphicsPage()
    {
        InitializeComponent();
    }
}
