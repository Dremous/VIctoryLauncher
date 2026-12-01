#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    struct GpuInfo
    {
        std::wstring name;
        uint64_t vramBytes = 0;
        uint32_t vendorId = 0;
        bool software = false;
    };

    struct SystemInfo
    {
        std::wstring osName;
        uint32_t build = 0;
        uint64_t ramBytes = 0;
        std::wstring cpuName;
        std::vector<GpuInfo> gpus;
        uint32_t screenWidth = 0;
        uint32_t screenHeight = 0;
        uint32_t refreshHz = 0;
        bool hasNvidia = false;
    };

    SystemInfo ProbeSystem();
    std::wstring HumanBytes(uint64_t bytes);
}
