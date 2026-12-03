#pragma once
#include "pch.h"

namespace VictoryLauncher::Core
{
    // PortWatch's scoring model, mirrored from assets/js/scoring.js.
    // A project is scored on one ladder from groundwork (0) to a finished game (100).
    struct PortGroundwork
    {
        double loader = 0.0;
        double shaders = 0.0;
        double graphics = 0.0;
        double proven = 0.0;
    };

    struct PortProgress
    {
        double loads = 0.0;
        double boots = 0.0;
        double menu = 0.0;
        double world = 0.0;
        double playable = 0.0;
        double story = 0.0;
        double render = 0.0;
        double fps = 0.0;
        double stability = 0.0;
    };

    struct PortScoreInput
    {
        PortGroundwork groundwork;
        PortProgress progress;
        double manualScore = -1.0;
    };

    struct PortScoreResult
    {
        double score = 0.0;
        std::wstring reachedKey = L"groundwork";
        std::wstring reachedLabel = L"打基础";
        bool playable = false;
    };

    PortScoreResult ScorePort(const PortScoreInput& input);
    std::wstring PortScoreBand(double score);
}
