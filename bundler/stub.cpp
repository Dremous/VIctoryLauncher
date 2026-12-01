// Single-file launcher stub.
// The WinUI 3 app and its self-contained Windows App SDK runtime live inside
// this executable as one RCDATA payload. The payload is unpacked once into a
// FIXED folder: <exe dir>\VictoryLauncher.runtime\app. A fingerprint marker
// makes a new exe replace that folder instead of creating a new versioned one.
// Logs from both this stub and the UI live in VictoryLauncher.runtime\log.

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
    constexpr int kPayloadResourceId = 256;
    constexpr wchar_t kAppVersion[] = L"0.5.11";
    constexpr const char* kAppVersionUtf8 = "0.5.11";

    std::wstring Join(const std::wstring& a, const std::wstring& b)
    {
        if (a.empty()) return b;
        if (b.empty()) return a;
        std::wstring out = a;
        if (out.back() != L'\\' && out.back() != L'/') out.push_back(L'\\');
        out += b;
        return out;
    }

    std::wstring Parent(const std::wstring& path)
    {
        auto pos = path.find_last_of(L"\\/");
        return pos == std::wstring::npos ? std::wstring{} : path.substr(0, pos);
    }

    bool FileExists(const std::wstring& path)
    {
        return !path.empty() && GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    }

    bool EnsureDirectory(const std::wstring& path)
    {
        if (path.empty()) return false;
        if (FileExists(path)) return true;
        std::wstring parent = Parent(path);
        if (!parent.empty() && !EnsureDirectory(parent)) return false;
        return CreateDirectoryW(path.c_str(), nullptr) != FALSE || GetLastError() == ERROR_ALREADY_EXISTS;
    }

    std::string Utf8FromWide(const std::wstring& text)
    {
        if (text.empty()) return {};
        int bytes = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                        nullptr, 0, nullptr, nullptr);
        std::string out(static_cast<size_t>(bytes), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                            out.data(), bytes, nullptr, nullptr);
        return out;
    }

    void AppendLog(const std::wstring& logDirectory, const wchar_t* level, const std::wstring& message)
    {
        EnsureDirectory(logDirectory);

        SYSTEMTIME time{};
        GetLocalTime(&time);
        wchar_t stamp[64]{};
        swprintf_s(stamp, L"%04u-%02u-%02u %02u:%02u:%02u.%03u",
                   time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute,
                   time.wSecond, time.wMilliseconds);

        std::wstring line = std::wstring(stamp) + L" [" + level + L"] [stub] " + message + L"\r\n";
        std::string utf8 = Utf8FromWide(line);

        const std::wstring path = Join(logDirectory, L"launcher.log");
        HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
        DWORD written = 0;
        WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
        CloseHandle(file);
    }

    std::string ReadResource(int id, DWORD& size)
    {
        HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (!resource) return {};
        HGLOBAL loaded = LoadResource(nullptr, resource);
        if (!loaded) return {};
        size = SizeofResource(nullptr, resource);
        const void* data = LockResource(loaded);
        if (!data || size == 0) return {};
        return std::string(static_cast<const char*>(data), size);
    }

    bool WriteFileBytes(const std::wstring& path, const std::string& bytes)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) != FALSE;
        CloseHandle(file);
        return ok && static_cast<size_t>(written) == bytes.size();
    }

    std::string ReadFileBytes(const std::wstring& path)
    {
        std::ifstream stream(std::filesystem::path(path), std::ios::binary);
        if (!stream) return {};
        return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }

    std::string Fingerprint(const std::string& payload)
    {
        uint64_t hash = 1469598103934665603ull;
        for (unsigned char byte : payload)
        {
            hash ^= byte;
            hash *= 1099511628211ull;
        }
        char buffer[64]{};
        sprintf_s(buffer, "%s|%zu|%016llX", kAppVersionUtf8, payload.size(),
                  static_cast<unsigned long long>(hash));
        return buffer;
    }

    bool RunProcess(std::wstring commandLine, const std::wstring& workingDirectory, DWORD& exitCode)
    {
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        std::wstring mutableCommand = commandLine;
        exitCode = 1;
        if (!CreateProcessW(nullptr, mutableCommand.data(), nullptr, nullptr, FALSE,
                            CREATE_NO_WINDOW, nullptr, workingDirectory.c_str(),
                            &startup, &process))
        {
            exitCode = GetLastError();
            return false;
        }
        WaitForSingleObject(process.hProcess, INFINITE);
        GetExitCodeProcess(process.hProcess, &exitCode);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return exitCode == 0;
    }


    bool LooksLikeLegacyVersionFolder(const std::wstring& name)
    {
        if (name.empty())
        {
            return false;
        }
        bool hasDigit = false;
        for (wchar_t ch : name)
        {
            if (ch >= L'0' && ch <= L'9')
            {
                hasDigit = true;
            }
            else if (ch != L'.')
            {
                return false;
            }
        }
        return hasDigit;
    }

    void CleanLegacyRuntimeFolders(const std::wstring& workDirectory, const std::wstring& logDirectory)
    {
        std::vector<std::filesystem::path> removable;
        std::error_code error;
        for (auto it = std::filesystem::directory_iterator(std::filesystem::path(workDirectory), error);
             !error && it != std::filesystem::directory_iterator(); it.increment(error))
        {
            const auto& entry = *it;
            const std::wstring name = entry.path().filename().wstring();
            if (entry.is_directory(error))
            {
                if (LooksLikeLegacyVersionFolder(name))
                {
                    removable.push_back(entry.path());
                }
            }
            else if (name.rfind(L"payload-", 0) == 0 && entry.path().extension() == L".zip")
            {
                removable.push_back(entry.path());
            }
        }
        for (const auto& path : removable)
        {
            std::filesystem::remove_all(path, error);
            AppendLog(logDirectory, L"INFO", L"removed legacy runtime entry " + path.wstring());
        }
    }

    bool ExtractPayload(const std::wstring& appDirectory, const std::wstring& workDirectory,
                        const std::wstring& logDirectory)
    {
        DWORD payloadSize = 0;
        std::string payload = ReadResource(kPayloadResourceId, payloadSize);
        if (payload.empty())
        {
            AppendLog(logDirectory, L"ERROR", L"RCDATA payload 256 is missing or empty");
            return false;
        }

        const std::string expected = Fingerprint(payload);
        const std::wstring marker = Join(appDirectory, L".payload");
        const bool appPresent = FileExists(Join(appDirectory, L"VictoryLauncher.exe"));
        if (appPresent && ReadFileBytes(marker) == expected)
        {
            AppendLog(logDirectory, L"INFO", L"runtime payload is current, reusing " + appDirectory);
            return true;
        }

        AppendLog(logDirectory, L"INFO",
                  L"runtime payload changed (or first run), preparing fixed app dir " + appDirectory);

        std::error_code removeError;
        std::filesystem::remove_all(std::filesystem::path(appDirectory), removeError);
        if (removeError || FileExists(appDirectory))
        {
            AppendLog(logDirectory, L"ERROR",
                      L"cannot clear old runtime; another launcher may still be running. error " +
                          std::to_wstring(removeError.value()));
            return false;
        }
        if (!EnsureDirectory(appDirectory) || !EnsureDirectory(workDirectory))
        {
            AppendLog(logDirectory, L"ERROR", L"cannot create runtime directories");
            return false;
        }
        CleanLegacyRuntimeFolders(workDirectory, logDirectory);

        const std::wstring zipPath = Join(workDirectory, L"payload.zip");
        const std::wstring tarPath = L"C:\\Windows\\System32\\tar.exe";
        const std::wstring powershell = L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe";

        bool ok = false;
        DWORD exitCode = 0;
        if (!WriteFileBytes(zipPath, payload))
        {
            AppendLog(logDirectory, L"ERROR", L"cannot write temporary payload.zip, error " +
                                                   std::to_wstring(GetLastError()));
        }
        else if (FileExists(tarPath))
        {
            AppendLog(logDirectory, L"INFO", L"extracting payload with tar.exe");
            ok = RunProcess(L"\"" + tarPath + L"\" -xf \"" + zipPath + L"\" -C \"" + appDirectory + L"\"",
                            workDirectory, exitCode);
            if (!ok)
            {
                AppendLog(logDirectory, L"ERROR", L"tar extraction failed, exit code " + std::to_wstring(exitCode));
            }
        }
        else if (FileExists(powershell))
        {
            AppendLog(logDirectory, L"INFO", L"extracting payload with Expand-Archive fallback");
            ok = RunProcess(L"\"" + powershell + L"\" -NoProfile -NonInteractive -Command \"Expand-Archive -LiteralPath '" +
                                zipPath + L"' -DestinationPath '" + appDirectory + L"' -Force\"",
                            workDirectory, exitCode);
            if (!ok)
            {
                AppendLog(logDirectory, L"ERROR", L"Expand-Archive failed, exit code " + std::to_wstring(exitCode));
            }
        }
        else
        {
            AppendLog(logDirectory, L"ERROR", L"neither tar.exe nor powershell.exe is available");
        }
        DeleteFileW(zipPath.c_str());

        const std::wstring appExe = Join(appDirectory, L"VictoryLauncher.exe");
        if (!ok || !FileExists(appExe))
        {
            AppendLog(logDirectory, L"ERROR", L"runtime extraction incomplete; missing " + appExe);
            return false;
        }

        if (!WriteFileBytes(marker, expected))
        {
            AppendLog(logDirectory, L"WARN", L"cannot write payload fingerprint marker; next launch will unpack again");
        }
        AppendLog(logDirectory, L"INFO", L"runtime unpacked successfully, fingerprint " + std::wstring(expected.begin(), expected.end()));
        return true;
    }
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    wchar_t modulePath[MAX_PATH * 2]{};
    GetModuleFileNameW(nullptr, modulePath, static_cast<DWORD>(std::size(modulePath)));
    const std::wstring launcherDirectory = Parent(modulePath);

    if (launcherDirectory.empty())
    {
        MessageBoxW(nullptr, L"无法确定启动器所在目录。", L"VIctory Launcher", MB_ICONERROR);
        return 1;
    }

    const std::wstring workDirectory = Join(launcherDirectory, L"VictoryLauncher.runtime");
    const std::wstring appDirectory = Join(workDirectory, L"app");
    const std::wstring logDirectory = Join(workDirectory, L"log");
    SetEnvironmentVariableW(L"VICTORY_LAUNCHER_LOG_DIR", logDirectory.c_str());

    AppendLog(logDirectory, L"INFO", L"stub starting, launcher dir " + launcherDirectory);

    if (!ExtractPayload(appDirectory, workDirectory, logDirectory))
    {
        AppendLog(logDirectory, L"ERROR", L"runtime preparation failed, launcher cannot start");
        MessageBoxW(nullptr,
                    L"无法解包启动器运行时。\r\n请确认启动器所在目录可写，且系统的 tar.exe 可用。\r\n"
                    L"如果启动器已经打开，请先关闭再试。\r\n\r\n诊断日志：VictoryLauncher.runtime\\log\\launcher.log",
                    L"VIctory Launcher", MB_ICONERROR);
        return 1;
    }

    SetEnvironmentVariableW(L"VICTORY_LAUNCHER_DIR", launcherDirectory.c_str());
    SetEnvironmentVariableW(L"VICTORY_LAUNCHER_APP_DIR", appDirectory.c_str());
    // Keep the exact outer exe path: the UI replaces this file for self-update,
    // and the user may have renamed the single-file launcher.
    SetEnvironmentVariableW(L"VICTORY_LAUNCHER_EXE", modulePath);
    SetCurrentDirectoryW(appDirectory.c_str());

    std::wstring commandLine = L"\"" + Join(appDirectory, L"VictoryLauncher.exe") + L"\"";
    int argumentCount = 0;
    if (LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount))
    {
        for (int i = 1; i < argumentCount; ++i)
        {
            commandLine += L" \"" + std::wstring(arguments[i]) + L"\"";
        }
        LocalFree(arguments);
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        appDirectory.c_str(), &startup, &process))
    {
        const DWORD error = GetLastError();
        AppendLog(logDirectory, L"ERROR", L"failed to start UI process, error " + std::to_wstring(error));
        MessageBoxW(nullptr,
                    L"无法启动 VIctory Launcher 界面进程。\r\n诊断日志：VictoryLauncher.runtime\\log\\launcher.log",
                    L"VIctory Launcher", MB_ICONERROR);
        return 1;
    }

    AppendLog(logDirectory, L"INFO", L"UI process started, pid " + std::to_wstring(process.dwProcessId));
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 0;
}
