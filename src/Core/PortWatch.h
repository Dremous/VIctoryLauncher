#pragma once
#include "pch.h"
#include "Core/PortScore.h"
#include "Core/PortAdapters.h"

namespace VictoryLauncher::Core
{
    struct PortProject
    {
        std::wstring id;
        std::wstring name;
        std::wstring repo;
        std::wstring summary;
        std::wstring approach;
        std::wstring target;
        std::wstring tier;
        std::wstring status;
        std::wstring statusDetail;
        std::wstring proofLabel;
        std::wstring proofUrl;
        std::wstring assessedAt;
        std::wstring verification;
        std::vector<std::wstring> gpu;
        std::vector<std::wstring> highlights;
        std::vector<std::wstring> blockers;
        std::vector<std::wstring> basedOn;
        bool nuked = false;
        bool archived = false;
        bool missing = false;
        bool hasPublicRepo = false;
        int stars = 0;
        int missingStatus = 0;
        double fps = 0.0;
        double story = 0.0;
        double render = 0.0;
        double stability = 0.0;
        PortScoreResult score;
        PortAdapterInfo adapter;
    };

    struct PortWatchCatalog
    {
        bool ok = false;
        bool fromCache = false;
        bool fromSnapshot = false;
        std::wstring updated;
        std::wstring source;
        std::wstring error;
        std::vector<PortProject> projects;
    };

    PortWatchCatalog ParsePortWatchCatalog(std::wstring_view json, std::wstring_view source);
    PortWatchCatalog LoadBundledPortWatchCatalog();
    PortWatchCatalog LoadCachedPortWatchCatalog();
    PortWatchCatalog FetchPortWatchCatalog();
    bool SavePortWatchCache(std::wstring_view json);

    const PortProject* FindPortProject(const PortWatchCatalog& catalog, std::wstring_view id);
    std::wstring PortProjectStatusSummary(const PortProject& project);
    std::wstring PortMetricText(const PortProject& project);
}
