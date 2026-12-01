#include "pch.h"
#include "Core/SystemProbe.h"
#include "Core/Util.h"

namespace VictoryLauncher::Core
{
    namespace
    {
        std::wstring CpuName()
        {
            HKEY key = nullptr;
            std::wstring value;
            if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &key) == ERROR_SUCCESS)
            {
                wchar_t buffer[256]{};
                DWORD type = 0;
                DWORD size = static_cast<DWORD>(sizeof(buffer));
                if (RegQueryValueExW(key, L"ProcessorNameString", nullptr, &type, reinterpret_cast<LPBYTE>(buffer), &size) == ERROR_SUCCESS)
                {
                    value = Trim(buffer);
                }
                RegCloseKey(key);
            }
            return value;
        }

        std::vector<GpuInfo> EnumerateGpus()
        {
            std::vector<GpuInfo> result;
            Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
            if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
            {
                return result;
            }
            for (UINT index = 0;; ++index)
            {
                Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
                if (factory->EnumAdapters1(index, &adapter) == DXGI_ERROR_NOT_FOUND)
                {
                    break;
                }
                DXGI_ADAPTER_DESC1 description{};
                if (FAILED(adapter->GetDesc1(&description)))
                {
                    continue;
                }
                GpuInfo info;
                info.name = description.Description;
                info.vramBytes = description.DedicatedVideoMemory;
                info.vendorId = description.VendorId;
                info.software = (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
                if (!info.software && !info.name.empty())
                {
                    result.push_back(info);
                }
            }
            return result;
        }
    }

    SystemInfo ProbeSystem()
    {
        SystemInfo info;
        RTL_OSVERSIONINFOW version{};
        version.dwOSVersionInfoSize = sizeof(version);
        using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
        auto rtlGetVersion = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
        if (rtlGetVersion && rtlGetVersion(&version) == 0)
        {
            info.build = version.dwBuildNumber;
            info.osName = version.dwBuildNumber >= 22000 ? L"Windows 11" : L"Windows 10";
        }
        else
        {
            info.osName = L"Windows";
        }

        MEMORYSTATUSEX memory{};
        memory.dwLength = sizeof(memory);
        if (GlobalMemoryStatusEx(&memory))
        {
            info.ramBytes = memory.ullTotalPhys;
        }
        info.cpuName = CpuName();
        info.gpus = EnumerateGpus();
        for (const auto& gpu : info.gpus)
        {
            if (gpu.vendorId == 0x10DE)
            {
                info.hasNvidia = true;
            }
        }

        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode))
        {
            info.screenWidth = mode.dmPelsWidth;
            info.screenHeight = mode.dmPelsHeight;
            info.refreshHz = mode.dmDisplayFrequency;
        }
        return info;
    }

    std::wstring HumanBytes(uint64_t bytes)
    {
        const wchar_t* units[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
        double value = static_cast<double>(bytes);
        int unit = 0;
        while (value >= 1024.0 && unit < 4)
        {
            value /= 1024.0;
            ++unit;
        }
        return unit == 0 ? Fmt(L"%.0f %ls", value, units[unit]) : Fmt(L"%.1f %ls", value, units[unit]);
    }
}
