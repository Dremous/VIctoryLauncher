#include "pch.h"
#include "Core/PortWatch.h"
#include "Core/Log.h"
#include "Core/Paths.h"
#include "Core/Util.h"

using namespace winrt::Windows::Data::Json;

namespace VictoryLauncher::Core
{
    extern const char* kBundledPortWatchJson;

    namespace
    {
        std::wstring GetString(const JsonObject& object, const wchar_t* key, std::wstring fallback = {})
        {
            if (object == nullptr || !object.HasKey(key))
            {
                return fallback;
            }
            try
            {
                return std::wstring(object.GetNamedString(key, winrt::hstring(fallback)));
            }
            catch (...)
            {
                return fallback;
            }
        }

        bool GetBool(const JsonObject& object, const wchar_t* key, bool fallback = false)
        {
            if (object == nullptr || !object.HasKey(key))
            {
                return fallback;
            }
            try
            {
                return object.GetNamedBoolean(key, fallback);
            }
            catch (...)
            {
                return fallback;
            }
        }

        double GetNumber(const JsonObject& object, const wchar_t* key, double fallback = 0.0)
        {
            if (object == nullptr || !object.HasKey(key))
            {
                return fallback;
            }
            try
            {
                return object.GetNamedNumber(key, fallback);
            }
            catch (...)
            {
                return fallback;
            }
        }

        double GetBoolOrNumber(const JsonObject& object, const wchar_t* key, double fallback = 0.0)
        {
            if (object == nullptr || !object.HasKey(key))
            {
                return fallback;
            }
            try
            {
                return object.GetNamedBoolean(key, fallback != 0.0) ? 1.0 : 0.0;
            }
            catch (...)
            {
            }
            return GetNumber(object, key, fallback);
        }

        JsonObject GetObject(const JsonObject& object, const wchar_t* key)
        {
            if (object == nullptr || !object.HasKey(key))
            {
                return JsonObject{ nullptr };
            }
            try
            {
                return object.GetNamedObject(key);
            }
            catch (...)
            {
                return JsonObject{ nullptr };
            }
        }

        std::vector<std::wstring> GetStringArray(const JsonObject& object, const wchar_t* key)
        {
            std::vector<std::wstring> values;
            if (object == nullptr || !object.HasKey(key))
            {
                return values;
            }
            try
            {
                JsonArray array = object.GetNamedArray(key);
                for (const auto& value : array)
                {
                    try
                    {
                        values.push_back(std::wstring(value.GetString()));
                    }
                    catch (...)
                    {
                    }
                }
            }
            catch (...)
            {
            }
            return values;
        }

        double StabilityValue(const JsonObject& gta)
        {
            if (gta == nullptr || !gta.HasKey(L"stability"))
            {
                return 0.0;
            }
            try
            {
                return (std::min)(1.0, (std::max)(0.0, gta.GetNamedNumber(L"stability", 0.0)));
            }
            catch (...)
            {
            }
            std::wstring label = GetString(gta, L"stability");
            if (label == L"stable") return 1.0;
            if (label == L"rarely") return 0.8;
            if (label == L"sometimes") return 0.55;
            if (label == L"often") return 0.25;
            return 0.0;
        }

        std::wstring StatusFor(const JsonObject& nuked, const JsonObject& stats,
                               const std::wstring& repo, std::wstring& detail)
        {
            if (nuked != nullptr)
            {
                detail = GetString(nuked, L"note");
                const int missingStatus = static_cast<int>(GetNumber(stats, L"missingStatus", 0.0));
                if (detail.empty())
                {
                    detail = missingStatus == 451 ? L"仓库因 DMCA 被 GitHub 下架（HTTP 451）。"
                           : missingStatus == 404 ? L"仓库或账号已被删除（HTTP 404）。"
                           : L"项目已停止公开。";
                }
                return L"已下架";
            }
            if (repo.empty())
            {
                detail = L"没有公开代码仓库，只能在作者发布的地方获取。";
                return L"无公开仓库";
            }
            if (GetBool(stats, L"missing"))
            {
                const int missingStatus = static_cast<int>(GetNumber(stats, L"missingStatus", 0.0));
                detail = missingStatus == 451 ? L"GitHub 返回 HTTP 451，仓库因法律要求不可用。"
                       : missingStatus == 404 ? L"GitHub 返回 HTTP 404，仓库或账号不存在。"
                       : L"GitHub 仓库当前不可访问。";
                return L"仓库不可用";
            }
            if (GetBool(stats, L"archived"))
            {
                detail = L"仓库已归档，仍可阅读代码。";
                return L"已归档";
            }
            detail = L"公开仓库可用。";
            return L"公开";
        }

        PortProject ParseProject(const JsonObject& object)
        {
            PortProject project;
            project.id = GetString(object, L"id");
            project.name = GetString(object, L"name", project.id);
            project.repo = GetString(object, L"repo");
            project.summary = GetString(object, L"summary");
            project.approach = GetString(object, L"approach");
            project.target = GetString(object, L"target");
            project.tier = GetString(object, L"tier");
            project.assessedAt = GetString(object, L"assessedAt");
            project.verification = GetString(object, L"verification");
            project.gpu = GetStringArray(object, L"gpu");
            project.highlights = GetStringArray(object, L"highlights");
            project.blockers = GetStringArray(object, L"blockers");
            project.basedOn = GetStringArray(object, L"basedOn");
            project.hasPublicRepo = !project.repo.empty();

            JsonObject proof = GetObject(object, L"proof");
            project.proofLabel = GetString(proof, L"label");
            project.proofUrl = GetString(proof, L"url");

            JsonObject stats = GetObject(object, L"stats");
            project.stars = static_cast<int>(GetNumber(stats, L"stars", 0.0));
            project.archived = GetBool(stats, L"archived");
            project.missing = GetBool(stats, L"missing");
            project.missingStatus = static_cast<int>(GetNumber(stats, L"missingStatus", 0.0));

            JsonObject nuked = GetObject(object, L"nuked");
            project.nuked = nuked != nullptr;
            project.status = StatusFor(nuked, stats, project.repo, project.statusDetail);

            JsonObject gta = GetObject(object, L"gta");
            project.fps = GetNumber(gta, L"fps", 0.0);
            project.story = (std::min)(1.0, (std::max)(0.0, GetNumber(gta, L"story", 0.0)));
            project.render = (std::min)(1.0, (std::max)(0.0, GetNumber(gta, L"render", 0.0)));
            project.stability = StabilityValue(gta);

            PortScoreInput input;
            JsonObject groundwork = GetObject(object, L"groundwork");
            input.groundwork.loader = GetNumber(groundwork, L"loader", 0.0);
            input.groundwork.shaders = GetNumber(groundwork, L"shaders", 0.0);
            input.groundwork.graphics = GetNumber(groundwork, L"graphics", 0.0);
            input.groundwork.proven = GetNumber(groundwork, L"proven", 0.0);
            input.progress.loads = GetBoolOrNumber(gta, L"loads", 0.0);
            input.progress.boots = GetBoolOrNumber(gta, L"boots", 0.0);
            input.progress.menu = GetBoolOrNumber(gta, L"menu", 0.0);
            input.progress.world = GetBoolOrNumber(gta, L"world", 0.0);
            input.progress.playable = GetBoolOrNumber(gta, L"playable", 0.0);
            input.progress.story = project.story;
            input.progress.render = project.render;
            input.progress.fps = project.fps;
            input.progress.stability = project.stability;
            input.manualScore = object.HasKey(L"manualScore") ? GetNumber(object, L"manualScore", -1.0) : -1.0;
            project.score = ScorePort(input);

            project.adapter = AdapterForProject(project.id, project.basedOn);
            return project;
        }

        struct HttpHandle
        {
            HINTERNET handle = nullptr;
            ~HttpHandle()
            {
                if (handle)
                {
                    WinHttpCloseHandle(handle);
                }
            }
        };

        bool HttpsUrl(std::wstring_view url, std::wstring& host, std::wstring& path, INTERNET_PORT& port)
        {
            if (!StartsWithInsensitive(url, L"https://"))
            {
                return false;
            }
            std::wstring_view rest = url.substr(8);
            size_t slash = rest.find(L'/');
            host = std::wstring(rest.substr(0, slash == std::wstring::npos ? rest.size() : slash));
            path = slash == std::wstring::npos ? L"/" : std::wstring(rest.substr(slash));
            port = INTERNET_DEFAULT_HTTPS_PORT;
            size_t colon = host.find(L':');
            if (colon != std::wstring::npos)
            {
                port = static_cast<INTERNET_PORT>(_wtoi(host.substr(colon + 1).c_str()));
                host = host.substr(0, colon);
            }
            return !host.empty();
        }

        int QueryStatus(HINTERNET request)
        {
            DWORD status = 0;
            DWORD size = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
            return static_cast<int>(status);
        }

        std::string ReadResponse(HINTERNET request, std::wstring& error)
        {
            std::string body;
            for (;;)
            {
                DWORD available = 0;
                if (!WinHttpQueryDataAvailable(request, &available))
                {
                    error = Fmt(L"读取 PortWatch 响应失败（%lu）", GetLastError());
                    return {};
                }
                if (available == 0)
                {
                    break;
                }
                std::vector<char> buffer(available);
                DWORD read = 0;
                if (!WinHttpReadData(request, buffer.data(), available, &read))
                {
                    error = Fmt(L"读取 PortWatch 响应失败（%lu）", GetLastError());
                    return {};
                }
                body.append(buffer.data(), read);
            }
            return body;
        }

        bool FetchText(std::wstring_view url, std::wstring& text, std::wstring& error)
        {
            std::wstring host;
            std::wstring path;
            INTERNET_PORT port = 0;
            if (!HttpsUrl(url, host, path, port))
            {
                error = L"PortWatch 地址无效。";
                return false;
            }

            HttpHandle session;
            session.handle = WinHttpOpen(L"VictoryLauncher/1.0 (+https://github.com/Dremous/VIctoryLauncher)",
                                        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
            if (!session.handle)
            {
                error = Fmt(L"WinHTTP 初始化失败（%lu）", GetLastError());
                return false;
            }
            WinHttpSetTimeouts(session.handle, 15000, 15000, 30000, 60000);

            HttpHandle connect;
            connect.handle = WinHttpConnect(session.handle, host.c_str(), port, 0);
            if (!connect.handle)
            {
                error = Fmt(L"无法连接 %ls（%lu）", host.c_str(), GetLastError());
                return false;
            }

            HttpHandle request;
            request.handle = WinHttpOpenRequest(connect.handle, L"GET", path.c_str(), nullptr,
                                                WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
            if (!request.handle)
            {
                error = Fmt(L"创建 PortWatch 请求失败（%lu）", GetLastError());
                return false;
            }
            DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
            WinHttpSetOption(request.handle, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
            std::wstring headers = L"Accept: application/json\r\nCache-Control: no-cache\r\n";
            WinHttpAddRequestHeaders(request.handle, headers.c_str(), static_cast<DWORD>(headers.size()),
                                     WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
            if (!WinHttpSendRequest(request.handle, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
                !WinHttpReceiveResponse(request.handle, nullptr))
            {
                error = Fmt(L"请求 PortWatch 失败（%lu）", GetLastError());
                return false;
            }
            const int status = QueryStatus(request.handle);
            if (status != 200)
            {
                error = Fmt(L"PortWatch 返回 HTTP %d", status);
                return false;
            }
            std::string body = ReadResponse(request.handle, error);
            if (!error.empty())
            {
                return false;
            }
            text = WideFromUtf8(body);
            return !text.empty();
        }
    }

    PortWatchCatalog ParsePortWatchCatalog(std::wstring_view json, std::wstring_view source)
    {
        PortWatchCatalog catalog;
        catalog.source = std::wstring(source);
        try
        {
            JsonObject root = JsonObject::Parse(winrt::hstring(std::wstring(json)));
            catalog.updated = GetString(root, L"updated");
            if (!root.HasKey(L"efforts"))
            {
                catalog.error = L"PortWatch 数据缺少 efforts 数组。";
                return catalog;
            }
            JsonArray efforts = root.GetNamedArray(L"efforts");
            for (const auto& value : efforts)
            {
                try
                {
                    JsonObject object = value.GetObject();
                    PortProject project = ParseProject(object);
                    if (!project.id.empty() && !project.name.empty())
                    {
                        catalog.projects.push_back(std::move(project));
                    }
                }
                catch (...)
                {
                }
            }
            catalog.ok = !catalog.projects.empty();
            if (!catalog.ok)
            {
                catalog.error = L"PortWatch 数据里没有可识别的项目。";
            }
        }
        catch (winrt::hresult_error const& error)
        {
            catalog.error = L"PortWatch JSON 解析失败：" + std::wstring(error.message());
        }
        catch (...)
        {
            catalog.error = L"PortWatch JSON 解析失败。";
        }
        return catalog;
    }

    PortWatchCatalog LoadBundledPortWatchCatalog()
    {
        PortWatchCatalog catalog = ParsePortWatchCatalog(WideFromUtf8(kBundledPortWatchJson), L"内置快照");
        catalog.fromSnapshot = catalog.ok;
        return catalog;
    }

    PortWatchCatalog LoadCachedPortWatchCatalog()
    {
        bool ok = false;
        std::wstring text = ReadTextFile(PortWatchCacheFile(), &ok);
        if (!ok || text.empty())
        {
            return {};
        }
        PortWatchCatalog catalog = ParsePortWatchCatalog(text, L"本地缓存");
        catalog.fromCache = catalog.ok;
        return catalog;
    }

    PortWatchCatalog FetchPortWatchCatalog()
    {
        static const wchar_t* kUrls[] = {
            L"https://cdn.jsdelivr.net/gh/4lwayz/portwatch-vi@main/data/tracker.json",
            L"https://raw.githubusercontent.com/4lwayz/portwatch-vi/main/data/tracker.json",
        };
        std::wstring lastError;
        for (const auto* url : kUrls)
        {
            std::wstring text;
            std::wstring error;
            LogInfo(L"PortWatch fetch: " + std::wstring(url));
            if (!FetchText(url, text, error))
            {
                lastError = error;
                LogWarn(L"PortWatch fetch failed: " + error);
                continue;
            }
            PortWatchCatalog catalog = ParsePortWatchCatalog(text, url);
            if (!catalog.ok)
            {
                lastError = catalog.error;
                LogWarn(L"PortWatch parse failed: " + catalog.error);
                continue;
            }
            SavePortWatchCache(text);
            LogInfo(L"PortWatch catalog loaded: " + std::to_wstring(catalog.projects.size()) + L" project(s)");
            return catalog;
        }
        PortWatchCatalog fallback = LoadCachedPortWatchCatalog();
        if (!fallback.ok)
        {
            fallback = LoadBundledPortWatchCatalog();
        }
        fallback.error = lastError.empty() ? L"无法获取 PortWatch 数据。" : lastError;
        return fallback;
    }

    bool SavePortWatchCache(std::wstring_view json)
    {
        return WriteTextFile(PortWatchCacheFile(), json);
    }

    const PortProject* FindPortProject(const PortWatchCatalog& catalog, std::wstring_view id)
    {
        for (const auto& project : catalog.projects)
        {
            if (project.id == id)
            {
                return &project;
            }
        }
        return nullptr;
    }

    std::wstring PortProjectStatusSummary(const PortProject& project)
    {
        std::wstring text = project.status;
        if (!project.statusDetail.empty())
        {
            text += L" · " + project.statusDetail;
        }
        return text;
    }

    std::wstring PortMetricText(const PortProject& project)
    {
        if (!project.score.playable)
        {
            return L"尚未达到可游玩阶段";
        }
        return Fmt(L"帧率 %.0f FPS · 剧情 %.0f%% · 画面 %.0f%% · 稳定性 %.0f%%",
                   project.fps, project.story * 100.0, project.render * 100.0, project.stability * 100.0);
    }
}
