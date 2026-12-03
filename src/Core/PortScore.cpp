#include "pch.h"
#include "Core/PortScore.h"

#include <cmath>
#include <iterator>

namespace VictoryLauncher::Core
{
    namespace
    {
        double Clamp01(double value)
        {
            if (!(value == value))
            {
                return 0.0;
            }
            return (std::max)(0.0, (std::min)(1.0, value));
        }

        double Ladder(double value)
        {
            return Clamp01(value);
        }

        struct LadderStep
        {
            const wchar_t* key;
            const wchar_t* label;
            double tick;
        };

        const LadderStep kLadder[] = {
            {L"loads", L"可启动", 10.0},
            {L"boots", L"首帧", 20.0},
            {L"menu", L"主菜单", 30.0},
            {L"world", L"进入世界", 40.0},
            {L"playable", L"可游玩", 50.0},
        };
    }

    PortScoreResult ScorePort(const PortScoreInput& input)
    {
        const double groundwork =
            0.20 * Clamp01(input.groundwork.loader) +
            0.28 * Clamp01(input.groundwork.shaders) +
            0.32 * Clamp01(input.groundwork.graphics) +
            0.20 * Clamp01(input.groundwork.proven);

        double score = 10.0 * groundwork;
        std::wstring reachedKey = L"groundwork";
        std::wstring reachedLabel = L"打基础";
        double previousTick = score;

        const double values[] = {
            Ladder(input.progress.loads),
            Ladder(input.progress.boots),
            Ladder(input.progress.menu),
            Ladder(input.progress.world),
            Ladder(input.progress.playable),
        };

        for (size_t i = 0; i < std::size(kLadder); ++i)
        {
            const double value = values[i];
            if (value >= 1.0)
            {
                score = kLadder[i].tick;
                previousTick = score;
                reachedKey = kLadder[i].key;
                reachedLabel = kLadder[i].label;
                continue;
            }
            if (value > 0.0)
            {
                score = (std::max)(score, previousTick + value * (kLadder[i].tick - previousTick));
            }
            break;
        }

        const double story = Clamp01(input.progress.story);
        const double render = Clamp01(input.progress.render);
        const double perf = Clamp01(input.progress.fps / 30.0);
        const double stability = Clamp01(input.progress.stability);
        const double quality = 0.35 * story + 0.25 * render + 0.20 * perf + 0.20 * stability;
        if (reachedKey == L"playable")
        {
            score = 50.0 + quality * 50.0;
            if (quality >= 1.0)
            {
                reachedKey = L"complete";
                reachedLabel = L"完整通关";
            }
        }

        if (input.manualScore >= 0.0)
        {
            score = (std::min)(100.0, (std::max)(0.0, input.manualScore));
        }

        PortScoreResult result;
        result.score = std::round(score * 10.0) / 10.0;
        result.reachedKey = reachedKey;
        result.reachedLabel = reachedLabel;
        result.playable = reachedKey == L"playable" || reachedKey == L"complete";
        return result;
    }

    std::wstring PortScoreBand(double score)
    {
        if (score >= 50.0)
        {
            return L"可游玩";
        }
        if (score >= 40.0)
        {
            return L"进入世界";
        }
        if (score >= 30.0)
        {
            return L"主菜单";
        }
        if (score >= 20.0)
        {
            return L"首帧";
        }
        if (score >= 10.0)
        {
            return L"可启动";
        }
        return L"打基础";
    }
}
