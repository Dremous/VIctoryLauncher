#pragma once
#include "Pages/GraphicsPage.g.h"
#include "pch.h"

namespace winrt::VictoryLauncher::implementation
{
    struct GraphicsPage : GraphicsPageT<GraphicsPage>
    {
        GraphicsPage();
    };
}

namespace winrt::VictoryLauncher::factory_implementation
{
    struct GraphicsPage : GraphicsPageT<GraphicsPage, implementation::GraphicsPage>
    {
    };
}
