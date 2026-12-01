#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    struct ReleaseAsset
    {
        std::wstring name;
        std::wstring downloadUrl;
        std::wstring digest;
        uint64_t size = 0;
    };

    struct ReleaseInfo
    {
        std::wstring tag;
        std::wstring name;
        std::wstring body;
        std::wstring publishedAt;
        bool prerelease = false;
        bool draft = false;
        std::vector<ReleaseAsset> assets;
    };

    struct ReleaseQuery
    {
        bool ok = false;
        int status = 0;
        std::wstring error;
        std::vector<ReleaseInfo> releases;
    };

    ReleaseQuery FetchReleases(bool includePrerelease, int maxCount = 20);
    ReleaseQuery FetchLauncherReleases(bool includePrerelease, int maxCount = 10);

    using DownloadProgress = std::function<void(int percent, uint64_t received, uint64_t total)>;

    bool DownloadReleaseAsset(const ReleaseAsset& asset, std::wstring_view destination,
                              DownloadProgress progress, const std::atomic<bool>& cancelled,
                              std::wstring& error, std::wstring& sha256);
}
