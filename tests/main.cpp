#include "Core/Checks.h"
#include "Core/F1Settings.h"
#include "Core/Hash.h"
#include "Core/Paths.h"
#include "Core/PortAdapters.h"
#include "Core/PortScore.h"
#include "Core/Util.h"
#include "Core/Version.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <psapi.h>
#include <thread>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace ::VictoryLauncher::Core;

namespace
{
    int g_checks = 0;
    int g_failures = 0;

    void Check(bool condition, const std::wstring& label)
    {
        ++g_checks;
        if (!condition)
        {
            ++g_failures;
            std::wcerr << L"[FAIL] " << label << L"\n";
        }
    }

    void Section(const wchar_t* name)
    {
        std::wcout << L"\n[" << name << L"]\n";
    }

    bool HasIssue(const std::vector<CheckItem>& issues, CheckLevel level, const std::wstring& titlePart)
    {
        std::wstring needle = ToLower(titlePart);
        for (const CheckItem& item : issues)
        {
            if (item.level == level && ToLower(item.title).find(needle) != std::wstring::npos)
            {
                return true;
            }
        }
        return false;
    }

    int CountLevel(const std::vector<CheckItem>& issues, CheckLevel level)
    {
        int count = 0;
        for (const CheckItem& item : issues)
        {
            if (item.level == level)
            {
                ++count;
            }
        }
        return count;
    }

    SystemInfo MakeSystem(const std::wstring& gpuName, uint64_t vramBytes, bool nvidia = true)
    {
        SystemInfo system;
        system.osName = L"Windows 11";
        system.build = 22631;
        system.ramBytes = 32ull << 30;
        system.cpuName = L"Test CPU";
        system.screenWidth = 1920;
        system.screenHeight = 1080;
        system.refreshHz = 60;
        system.hasNvidia = nvidia;
        GpuInfo gpu;
        gpu.name = gpuName;
        gpu.vramBytes = vramBytes;
        gpu.vendorId = nvidia ? 0x10DE : 0x8086;
        gpu.software = false;
        system.gpus.push_back(gpu);
        return system;
    }

    std::wstring MakeTempRoot()
    {
        wchar_t tempPath[MAX_PATH]{};
        GetTempPathW(static_cast<DWORD>(sizeof(tempPath) / sizeof(tempPath[0])), tempPath);
        std::wstring root = JoinPath(tempPath, L"victory-launcher-tests-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
        EnsureDirectory(root);
        return root;
    }

    void TestChecks()
    {
        Section(L"Settings validation");
        SystemInfo rtx3060 = MakeSystem(L"NVIDIA GeForce RTX 3060", 8ull << 30);
        GraphicsConfig graphics;
        graphics.seriesS = true;
        graphics.dlss = L"dlaa";
        auto issues = ValidateGraphics(graphics, rtx3060);
        Check(CountLevel(issues, CheckLevel::Error) >= 1, L"Series S + DLAA is an error");
        Check(HasIssue(issues, CheckLevel::Error, L"DLAA"), L"Series S + DLAA is named in the report");

        graphics = GraphicsConfig{};
        graphics.seriesS = true;
        graphics.seriesSResolution = L"540";
        graphics.dlss = L"off";
        issues = ValidateGraphics(graphics, rtx3060);
        Check(HasIssue(issues, CheckLevel::Warning, L"小尺寸需要 DLSS"), L"Series S non-720p without DLSS is warned");

        graphics = GraphicsConfig{};
        graphics.hardwareRayTracing = true;
        issues = ValidateGraphics(graphics, MakeSystem(L"Intel UHD Graphics 630", 8ull << 30, false));
        Check(HasIssue(issues, CheckLevel::Error, L"硬件光追"), L"Hardware ray tracing on non-DXR GPU is an error");

        graphics = GraphicsConfig{};
        graphics.frameGeneration = 2;
        graphics.dlss = L"off";
        issues = ValidateGraphics(graphics, rtx3060);
        Check(HasIssue(issues, CheckLevel::Warning, L"帧生成"), L"Frame generation without DLSS is warned");

        graphics = GraphicsConfig{};
        graphics.frameGeneration = 3;
        issues = ValidateGraphics(graphics, rtx3060);
        Check(HasIssue(issues, CheckLevel::Warning, L"3×"), L"3x frame generation on RTX 30 is warned");

        graphics = GraphicsConfig{};
        graphics.fullscreenMode = L"stretch";
        graphics.forceBorderless = true;
        issues = ValidateGraphics(graphics, rtx3060);
        Check(HasIssue(issues, CheckLevel::Warning, L"拉伸全屏"), L"Stretch + forced borderless is warned");
    }

    void TestSafeMode()
    {
        Section(L"Safe mode");
        GraphicsConfig graphics;
        graphics.seriesS = false;
        graphics.dlss = L"dlaa";
        graphics.frameGeneration = 3;
        graphics.fullscreenMode = L"1";
        graphics.forceBorderless = true;
        graphics.rayTracing = true;
        graphics.hardwareRayTracing = true;
        graphics.textureRoomPercent = 100;
        graphics.pipelineWorkers = 0;
        graphics.preloadShaders = true;
        graphics.statsPanel = true;
        graphics.fpsLine = false;
        graphics.movieGate = true;
        graphics.mfgUnlocker = true;
        graphics.forceMfg = true;
        graphics.switches[L"VICTORY_ADAPTER"] = L"Test GPU";
        graphics.switches[L"VICTORY_PRELOAD_JOBS"] = L"16";
        graphics.extraArgs = L"--res 3840x2160";
        graphics.extraEnv = L"VICTORY_TEST=1";
        graphics.nativeSize = L"3840x2160";
        ApplySafeMode(graphics);
        Check(graphics.seriesS, L"Safe mode selects Series S");
        Check(graphics.seriesSResolution == L"720", L"Safe mode selects 720p scene");
        Check(graphics.dlss == L"off", L"Safe mode turns DLSS off");
        Check(graphics.frameGeneration == 0, L"Safe mode turns frame generation off");
        Check(graphics.fpsCap == 60, L"Safe mode caps at 60 FPS");
        Check(graphics.fullscreenMode.empty() && !graphics.fullscreen, L"Safe mode selects windowed");
        Check(!graphics.forceBorderless, L"Safe mode disables forced borderless");
        Check(!graphics.rayTracing && !graphics.hardwareRayTracing, L"Safe mode disables ray tracing");
        Check(graphics.textureRoomPercent == 70, L"Safe mode uses a 70% texture budget");
        Check(graphics.pipelineWorkers == 4, L"Safe mode uses four pipeline workers");
        Check(!graphics.preloadShaders && !graphics.statsPanel, L"Safe mode disables preload and stats panel");
        Check(!graphics.movieGate && !graphics.mfgUnlocker && !graphics.forceMfg, L"Safe mode disables frame-generation extras");
        Check(graphics.switches.empty(), L"Safe mode clears F1 overrides");
        Check(graphics.extraArgs.empty() && graphics.extraEnv.empty() && graphics.nativeSize.empty(), L"Safe mode clears extra launch overrides");

        auto issues = ValidateGraphics(graphics, MakeSystem(L"NVIDIA GeForce RTX 3060", 8ull << 30));
        Check(CountLevel(issues, CheckLevel::Error) == 0, L"Safe mode has no validation errors on 8 GB RTX 3060");
    }

    void TestCacheAndZip(const std::wstring& root)
    {
        Section(L"Shader cache and support bundle");
        AppState state;
        state.victoryHome = JoinPath(root, L"victory-home");
        GraphicsConfig graphics;
        Check(ShaderCacheDirectory(state, graphics) == JoinPath(state.victoryHome, L"cache"), L"Default shader cache path is VICTORY_HOME/cache");
        graphics.switches[L"VICTORY_CACHE_DIR"] = JoinPath(root, L"custom-cache");
        Check(ShaderCacheDirectory(state, graphics) == JoinPath(root, L"custom-cache"), L"VICTORY_CACHE_DIR overrides the cache path");

        std::wstring cache = JoinPath(root, L"cache");
        EnsureDirectory(cache);
        WriteTextFile(JoinPath(cache, L"one.bin"), L"12345");
        WriteTextFile(JoinPath(cache, L"nested\\two.bin"), L"678901");
        ShaderCacheInfo info = InspectShaderCache(cache);
        Check(info.exists && info.files == 2, L"Shader cache scanner counts files");
        Check(info.bytes == 11, L"Shader cache scanner sums file sizes");

        std::wstring bundle = JoinPath(root, L"bundle");
        EnsureDirectory(bundle);
        WriteTextFile(JoinPath(bundle, L"system-info.txt"), L"report");
        WriteTextFile(JoinPath(bundle, L"logs\\launcher.log"), L"log line");
        std::wstring zip = JoinPath(root, L"bundle.zip");
        std::wstring error;
        bool zipped = CreateZipFromDirectory(bundle, zip, error);
        Check(zipped, L"Support bundle zip is created: " + error);
        Check(FileExists(zip) && FileSize(zip) > 0, L"Support bundle zip is non-empty");
        if (FileExists(zip))
        {
            std::ifstream stream(std::filesystem::path(zip), std::ios::binary);
            char signature[2]{};
            stream.read(signature, 2);
            Check(stream.gcount() == 2 && signature[0] == 'P' && signature[1] == 'K', L"Support bundle has a zip header");
        }
    }

    void TestF1Settings(const std::wstring& root)
    {
        Section(L"F1 settings file");
        std::wstring path = JoinPath(root, L"victory-settings.txt");
        WriteTextFile(path, L"UNKNOWN=keep\r\nVICTORY_FOO=old\r\nVICTORY_DUP=first\r\nVICTORY_DUP=second\r\n");
        auto parsed = ReadF1Settings(path);
        Check(parsed.size() == 2, L"F1 reader ignores non-VICTORY keys");
        Check(parsed[L"VICTORY_FOO"] == L"old", L"F1 reader reads a VICTORY key");
        Check(parsed[L"VICTORY_DUP"] == L"second", L"F1 reader keeps the last duplicate value");

        std::map<std::wstring, std::wstring> updates{
            {L"VICTORY_FOO", L"new"},
            {L"VICTORY_NEW", L"added"},
        };
        std::wstring error;
        Check(WriteF1Settings(path, updates, error), L"F1 writer saves updates: " + error);
        auto after = ReadF1Settings(path);
        Check(after[L"VICTORY_FOO"] == L"new", L"F1 writer updates an existing key");
        Check(after[L"VICTORY_NEW"] == L"added", L"F1 writer appends a new key");
        Check(FileExists(path + L".bak"), L"F1 writer creates a backup before changing an existing file");
        std::wstring text = ReadTextFile(path);
        Check(text.find(L"UNKNOWN=keep") != std::wstring::npos, L"F1 writer preserves unknown lines");
    }

    void TestUtilities()
    {
        Section(L"Utilities and versions");
        Check(QuoteArgument(L"plain") == L"plain", L"QuoteArgument leaves simple arguments alone");
        Check(QuoteArgument(L"C:\\Program Files\\victory.exe") == L"\"C:\\Program Files\\victory.exe\"", L"QuoteArgument quotes paths with spaces");
        Check(Trim(L"  value\r\n") == L"value", L"Trim removes surrounding whitespace");
        auto lines = SplitLines(L"a\r\nb\nc");
        Check(lines.size() == 3 && lines[0] == L"a" && lines[1] == L"b" && lines[2] == L"c", L"SplitLines handles CRLF and LF");

        Check(CompareVersionTags(L"v0.5.11", L"0.5.10") > 0, L"Version comparison recognizes a newer tag");
        Check(IsVersionNewer(L"v0.5.11", L"0.5.10"), L"IsVersionNewer accepts a newer tag");
        Check(!IsVersionNewer(L"v0.5.10", L"0.5.11"), L"IsVersionNewer rejects an older tag");
        Check(Sha256Text(L"abc") == L"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", L"Sha256Text matches the known SHA-256 of abc");
    }


    void TestPortWatchScoring()
    {
        Section(L"PortWatch scoring");
        PortScoreInput input;
        PortScoreResult result = ScorePort(input);
        Check(result.score == 0.0 && !result.playable, L"Empty project scores 0");

        input.groundwork = {1.0, 1.0, 1.0, 1.0};
        result = ScorePort(input);
        Check(result.score == 10.0 && result.reachedKey == L"groundwork", L"Groundwork alone is 10 points");

        input.progress.loads = 1.0;
        Check(ScorePort(input).score == 10.0, L"Loads tick is 10 points");
        input.progress.boots = 1.0;
        Check(ScorePort(input).score == 20.0, L"Boots tick is 20 points");
        input.progress.menu = 1.0;
        Check(ScorePort(input).score == 30.0, L"Menu tick is 30 points");
        input.progress.world = 1.0;
        Check(ScorePort(input).score == 40.0, L"World tick is 40 points");
        input.progress.playable = 1.0;
        result = ScorePort(input);
        Check(result.score == 50.0 && result.playable && result.reachedKey == L"playable", L"Playable threshold is 50 points");

        input.progress.story = 1.0;
        input.progress.render = 1.0;
        input.progress.fps = 30.0;
        input.progress.stability = 1.0;
        result = ScorePort(input);
        Check(result.score == 100.0 && result.reachedKey == L"complete", L"Complete quality reaches 100 points");

        input.manualScore = 12.5;
        Check(ScorePort(input).score == 12.5, L"Manual score overrides computed score");
    }

    void TestPortAdapters()
    {
        Section(L"PortWatch adapters");
        PortAdapterInfo kelvaroq = AdapterForProject(L"kelvaroq", {});
        Check(kelvaroq.known && kelvaroq.id == L"kelvaroq", L"Kelvaroq has a built-in adapter");
        Check(ExpandPortArguments(kelvaroq.argumentsTemplate, L"C:\\Games\\GTA VI", L"C:\\Games\\GTA VI\\game.exe", L"kelvaroq", L"Kelvaroq")
              == L"play \"C:\\Games\\GTA VI\"", L"Kelvaroq expands gameDir with quotes");

        PortAdapterInfo xcl = AdapterForProject(L"xcl", {});
        Check(xcl.known && xcl.argumentsTemplate == L"run \"{gameDir}\"", L"XCL adapter uses run");

        PortAdapterInfo percy = AdapterForProject(L"percyscarlett", {});
        Check(percy.known && percy.argumentsTemplate == L"launch \"{gameExe}\"", L"PercyScarlett adapter uses launch");

        PortAdapterInfo victory = AdapterForProject(L"some-fork", {L"marvis"});
        Check(victory.known && victory.id == L"victory", L"VIctory-family fork gets the generic play adapter");
        Check(!victory.argumentsTemplate.empty() && victory.argumentsTemplate.find(L"--series") == std::wstring::npos,
              L"Victory adapter does not inject NVIDIA-only flags");

        PortAdapterInfo custom = AdapterForProject(L"tuxbox", {});
        Check(!custom.known && custom.id == L"custom" && custom.argumentsTemplate.empty(), L"Unknown project uses custom adapter");

        std::wstring expanded = ExpandPortArguments(L"run \"{projectId}\" \"{projectName}\"", L"C:\\Games", L"C:\\Games\\game.exe", L"demo", L"Demo Project");
        Check(expanded == L"run \"demo\" \"Demo Project\"", L"Project placeholders expand");
    }

    void TestStability(const std::wstring& root)
    {
        Section(L"Stability loop");
        PROCESS_MEMORY_COUNTERS_EX memoryBefore{};
        const bool memoryMeasured = GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memoryBefore), sizeof(memoryBefore)) != FALSE;
        DWORD handlesBefore = 0;
        GetProcessHandleCount(GetCurrentProcess(), &handlesBefore);

        const int loops = 100;
        const auto started = std::chrono::steady_clock::now();
        for (int i = 0; i < loops; ++i)
        {
            GraphicsConfig graphics;
            graphics.seriesS = (i % 2) == 0;
            graphics.dlss = (i % 3 == 0) ? L"dlaa" : L"quality";
            graphics.frameGeneration = (i % 4 == 0) ? 3 : 0;
            graphics.hardwareRayTracing = (i % 5 == 0);
            graphics.switches[L"VICTORY_TEST"] = L"1";
            auto issues = ValidateGraphics(graphics, MakeSystem(L"NVIDIA GeForce RTX 3060", 8ull << 30));
            if (i % 4 == 0)
            {
                Check(!issues.empty(), L"Validation loop reports frame-generation risk");
            }

            ApplySafeMode(graphics);
            auto safeIssues = ValidateGraphics(graphics, MakeSystem(L"NVIDIA GeForce RTX 3060", 8ull << 30));
            Check(CountLevel(safeIssues, CheckLevel::Error) == 0, L"Safe mode remains valid in stability loop");

            std::wstring f1 = JoinPath(root, L"stress-" + std::to_wstring(i) + L".txt");
            WriteTextFile(f1, L"VICTORY_A=1\r\nVICTORY_B=2\r\nUNKNOWN=3\r\n");
            std::map<std::wstring, std::wstring> updates{{L"VICTORY_A", L"9"}, {L"VICTORY_C", std::to_wstring(i)}};
            std::wstring error;
            Check(WriteF1Settings(f1, updates, error), L"F1 write in stability loop");
            auto read = ReadF1Settings(f1);
            Check(read[L"VICTORY_A"] == L"9" && read[L"VICTORY_C"] == std::to_wstring(i), L"F1 round-trip in stability loop");
        }

        std::atomic<int> workerFailures{0};
        std::vector<std::thread> workers;
        for (int worker = 0; worker < 4; ++worker)
        {
            workers.emplace_back([&, worker]()
            {
                try
                {
                    for (int i = 0; i < 50; ++i)
                    {
                        GraphicsConfig graphics;
                        graphics.seriesS = (i % 2) == 0;
                        graphics.dlss = (i % 3 == 0) ? L"dlaa" : L"quality";
                        graphics.hardwareRayTracing = (i % 5 == 0);
                        ApplySafeMode(graphics);
                        auto issues = ValidateGraphics(graphics, MakeSystem(L"NVIDIA GeForce RTX 3060", 8ull << 30));
                        if (CountLevel(issues, CheckLevel::Error) != 0)
                        {
                            ++workerFailures;
                        }
                        std::wstring f1 = JoinPath(root, L"thread-" + std::to_wstring(worker) + L"-" + std::to_wstring(i) + L".txt");
                        WriteTextFile(f1, L"VICTORY_A=1\r\nVICTORY_B=2\r\n");
                        std::map<std::wstring, std::wstring> updates{{L"VICTORY_A", L"9"}, {L"VICTORY_C", std::to_wstring(worker)}};
                        std::wstring error;
                        if (!WriteF1Settings(f1, updates, error))
                        {
                            ++workerFailures;
                        }
                    }
                }
                catch (...)
                {
                    ++workerFailures;
                }
            });
        }
        for (std::thread& worker : workers)
        {
            worker.join();
        }
        Check(workerFailures.load() == 0, L"Concurrent validation and F1 writes stay stable");

        const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - started).count();
        PROCESS_MEMORY_COUNTERS_EX memoryAfter{};
        bool memoryAfterMeasured = GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memoryAfter), sizeof(memoryAfter)) != FALSE;
        if (memoryMeasured && memoryAfterMeasured)
        {
            const SIZE_T growth = memoryAfter.WorkingSetSize > memoryBefore.WorkingSetSize ? memoryAfter.WorkingSetSize - memoryBefore.WorkingSetSize : 0;
            Check(growth < 64ull * 1024 * 1024, L"Working set growth stays below 64 MB");
        }
        DWORD handlesAfter = 0;
        GetProcessHandleCount(GetCurrentProcess(), &handlesAfter);
        Check(handlesAfter <= handlesBefore + 32, L"Handle count does not grow unexpectedly");

        std::wcout << L"Stability loops: " << loops << L" sequential + 4x50 concurrent, elapsed: " << elapsed << L" s\n";
        Check(elapsed < 60, L"Stability loop completes within 60 seconds");
    }
}

int main(int argc, char** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    bool runFunctional = true;
    bool runStability = true;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--functional") == 0)
        {
            runStability = false;
        }
        else if (std::strcmp(argv[i], "--stability") == 0)
        {
            runFunctional = false;
        }
    }

    std::wstring root = MakeTempRoot();
    std::wcout << L"VIctory Launcher tests\nTemp root: " << root << L"\n";
    try
    {
        if (runFunctional)
        {
            TestChecks();
            TestSafeMode();
            TestCacheAndZip(root);
            TestF1Settings(root);
            TestUtilities();
            TestPortWatchScoring();
            TestPortAdapters();
        }
        if (runStability)
        {
            TestStability(root);
        }
    }
    catch (const std::exception& error)
    {
        ++g_failures;
        std::wcerr << L"[FAIL] unhandled exception: " << error.what() << L"\n";
    }
    catch (...)
    {
        ++g_failures;
        std::wcerr << L"[FAIL] unhandled unknown exception\n";
    }

    std::error_code cleanupError;
    std::filesystem::remove_all(std::filesystem::path(root), cleanupError);
    std::wcout << L"\nChecks: " << g_checks << L", failures: " << g_failures << L"\n";
    return g_failures == 0 ? 0 : 1;
}
