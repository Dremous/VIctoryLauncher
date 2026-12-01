#include "pch.h"
#include "Core/GitHubClient.h"
#include "Core/Hash.h"
#include "Core/Log.h"
#include "Core/Util.h"

using namespace winrt::Windows::Data::Json;

namespace VictoryLauncher::Core
{
    namespace
    {
        constexpr wchar_t kUpstreamRepoApiPath[] = L"/repos/trustno1-coder/VIctory-NVIDIA/releases?per_page=30";
        constexpr wchar_t kLauncherRepoApiPath[] = L"/repos/Dremous/VIctoryLauncher/releases?per_page=20";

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

        std::wstring HeaderValue(const JsonObject& object, const wchar_t* key)
        {
            if (!object.HasKey(key))
            {
                return {};
            }
            try
            {
                return std::wstring(object.GetNamedString(key));
            }
            catch (...)
            {
                return {};
            }
        }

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

        std::wstring ReadResponse(HINTERNET request, std::wstring& error)
        {
            std::string body;
            for (;;)
            {
                DWORD available = 0;
                if (!WinHttpQueryDataAvailable(request, &available))
                {
                    error = Fmt(L"读取响应失败（%lu）", GetLastError());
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
                    error = Fmt(L"读取响应失败（%lu）", GetLastError());
                    return {};
                }
                body.append(buffer.data(), read);
            }
            return WideFromUtf8(body);
        }

        int QueryStatus(HINTERNET request)
        {
            DWORD status = 0;
            DWORD size = sizeof(status);
            WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
            return static_cast<int>(status);
        }
    }

    ReleaseQuery FetchReleasesFrom(std::wstring_view apiPath, std::wstring_view source,
                                   bool includePrerelease, int maxCount)
    {
        std::wstring requestPath(apiPath);
        ReleaseQuery result;
        LogInfo(L"FetchReleasesFrom[" + std::wstring(source) + L"]: request api.github.com" + requestPath +
                L", includePrerelease=" + std::to_wstring(includePrerelease ? 1 : 0) +
                L", GITHUB_TOKEN=" + std::to_wstring(GetEnv(L"GITHUB_TOKEN").empty() ? 0 : 1));
        HttpHandle session;
        session.handle = WinHttpOpen(L"VictoryLauncher/1.0 (+https://github.com/Dremous/VIctoryLauncher)",
                                     WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session.handle)
        {
            result.error = Fmt(L"WinHTTP 初始化失败（%lu）", GetLastError());
            LogError(L"FetchReleasesFrom: " + result.error);
            return result;
        }
        WinHttpSetTimeouts(session.handle, 15000, 15000, 30000, 60000);

        HttpHandle connect;
        connect.handle = WinHttpConnect(session.handle, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!connect.handle)
        {
            result.error = Fmt(L"无法连接 api.github.com（%lu）", GetLastError());
            LogError(L"FetchReleasesFrom: " + result.error);
            return result;
        }
        HttpHandle request;
        request.handle = WinHttpOpenRequest(connect.handle, L"GET", requestPath.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (!request.handle)
        {
            result.error = Fmt(L"创建请求失败（%lu）", GetLastError());
            LogError(L"FetchReleasesFrom: " + result.error);
            return result;
        }

        std::wstring headers = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
        std::wstring token = GetEnv(L"GITHUB_TOKEN");
        if (!token.empty())
        {
            headers += L"Authorization: Bearer " + token + L"\r\n";
        }
        WinHttpAddRequestHeaders(request.handle, headers.c_str(), static_cast<DWORD>(headers.size()),
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);

        if (!WinHttpSendRequest(request.handle, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.handle, nullptr))
        {
            result.error = Fmt(L"请求 GitHub 失败（%lu）", GetLastError());
            LogError(L"FetchReleasesFrom: " + result.error);
            return result;
        }
        result.status = QueryStatus(request.handle);
        LogInfo(L"FetchReleasesFrom: HTTP status " + std::to_wstring(result.status));
        std::wstring body = ReadResponse(request.handle, result.error);
        if (!result.error.empty())
        {
            return result;
        }
        if (result.status != 200)
        {
            result.error = Fmt(L"GitHub 返回 HTTP %d。%ls", result.status,
                               result.status == 403 || result.status == 429 ? L"API 速率受限，可设置 GITHUB_TOKEN 环境变量后重试。" : L"");
            LogError(L"FetchReleasesFrom: " + result.error);
            return result;
        }

        try
        {
            JsonArray array = JsonArray::Parse(winrt::hstring(body));
            for (const auto& value : array)
            {
                JsonObject object = value.GetObject();
                ReleaseInfo release;
                release.tag = HeaderValue(object, L"tag_name");
                release.name = HeaderValue(object, L"name");
                release.body = HeaderValue(object, L"body");
                release.publishedAt = HeaderValue(object, L"published_at");
                release.prerelease = object.GetNamedBoolean(L"prerelease", false);
                release.draft = object.GetNamedBoolean(L"draft", false);
                if (release.draft || (!includePrerelease && release.prerelease))
                {
                    continue;
                }
                if (object.HasKey(L"assets"))
                {
                    try
                    {
                        JsonArray assets = object.GetNamedArray(L"assets");
                        for (const auto& assetValue : assets)
                        {
                            JsonObject assetObject = assetValue.GetObject();
                            ReleaseAsset asset;
                            asset.name = HeaderValue(assetObject, L"name");
                            asset.downloadUrl = HeaderValue(assetObject, L"browser_download_url");
                            asset.digest = HeaderValue(assetObject, L"digest");
                            asset.size = static_cast<uint64_t>(assetObject.GetNamedNumber(L"size", 0));
                            if (!asset.name.empty() && !asset.downloadUrl.empty())
                            {
                                release.assets.push_back(asset);
                            }
                        }
                    }
                    catch (...)
                    {
                    }
                }
                result.releases.push_back(release);
                if (static_cast<int>(result.releases.size()) >= maxCount)
                {
                    break;
                }
            }
            result.ok = true;
            LogInfo(L"FetchReleasesFrom: parsed " + std::to_wstring(result.releases.size()) + L" release(s)");
        }
        catch (winrt::hresult_error const& exception)
        {
            LogException(L"Parse GitHub releases failed", exception);
            result.error = L"GitHub 返回内容无法解析为 release 列表。";
        }
        return result;
    }

    ReleaseQuery FetchReleases(bool includePrerelease, int maxCount)
    {
        return FetchReleasesFrom(kUpstreamRepoApiPath, L"upstream", includePrerelease, maxCount);
    }

    ReleaseQuery FetchLauncherReleases(bool includePrerelease, int maxCount)
    {
        return FetchReleasesFrom(kLauncherRepoApiPath, L"launcher", includePrerelease, maxCount);
    }

    bool DownloadReleaseAsset(const ReleaseAsset& asset, std::wstring_view destination,
                              DownloadProgress progress, const std::atomic<bool>& cancelled,
                              std::wstring& error, std::wstring& sha256)
    {
        error.clear();
        sha256.clear();
        std::wstring host;
        std::wstring path;
        INTERNET_PORT port = 0;
        if (!HttpsUrl(asset.downloadUrl, host, path, port))
        {
            error = L"不支持或不完整的下载地址。";
            return false;
        }

        HttpHandle session;
        session.handle = WinHttpOpen(L"VictoryLauncher/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session.handle)
        {
            error = Fmt(L"WinHTTP 初始化失败（%lu）", GetLastError());
            return false;
        }
        WinHttpSetTimeouts(session.handle, 20000, 20000, 60000, 120000);

        HttpHandle connect;
        connect.handle = WinHttpConnect(session.handle, host.c_str(), port, 0);
        if (!connect.handle)
        {
            error = Fmt(L"无法连接下载服务器（%lu）", GetLastError());
            return false;
        }
        HttpHandle request;
        request.handle = WinHttpOpenRequest(connect.handle, L"GET", path.c_str(), nullptr,
                                            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
        if (!request.handle)
        {
            error = Fmt(L"创建下载请求失败（%lu）", GetLastError());
            return false;
        }
        DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetOption(request.handle, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
        WinHttpAddRequestHeaders(request.handle, L"Accept: application/octet-stream\r\n", static_cast<DWORD>(-1),
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
        if (!WinHttpSendRequest(request.handle, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.handle, nullptr))
        {
            error = Fmt(L"下载请求失败（%lu）", GetLastError());
            return false;
        }
        int status = QueryStatus(request.handle);
        LogInfo(L"DownloadReleaseAsset: HTTP " + std::to_wstring(status) + L", url " + asset.downloadUrl);
        if (status != 200)
        {
            error = Fmt(L"下载返回 HTTP %d。", status);
            LogError(L"DownloadReleaseAsset: " + error);
            return false;
        }

        uint64_t total = asset.size;
        DWORD length = 0;
        DWORD lengthSize = sizeof(length);
        if (WinHttpQueryHeaders(request.handle, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &length, &lengthSize, WINHTTP_NO_HEADER_INDEX))
        {
            total = length;
        }

        EnsureDirectory(ParentDirectory(destination));
        std::ofstream stream{std::filesystem::path(destination), std::ios::binary | std::ios::trunc};
        if (!stream)
        {
            error = L"无法写入下载文件，请检查磁盘空间与权限。";
            return false;
        }

        uint64_t received = 0;
        for (;;)
        {
            if (cancelled.load())
            {
                error = L"已取消下载。";
                stream.close();
                DeleteFileW(std::wstring(destination).c_str());
                return false;
            }
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request.handle, &available))
            {
                error = Fmt(L"读取下载数据失败（%lu）", GetLastError());
                stream.close();
                DeleteFileW(std::wstring(destination).c_str());
                return false;
            }
            if (available == 0)
            {
                break;
            }
            std::vector<char> buffer(available);
            DWORD read = 0;
            if (!WinHttpReadData(request.handle, buffer.data(), available, &read))
            {
                error = Fmt(L"读取下载数据失败（%lu）", GetLastError());
                stream.close();
                DeleteFileW(std::wstring(destination).c_str());
                return false;
            }
            stream.write(buffer.data(), read);
            received += read;
            if (progress)
            {
                int percent = total ? static_cast<int>(received * 100 / total) : 0;
                progress(percent, received, total);
            }
        }
        stream.close();
        if (!stream.good())
        {
            error = L"下载文件写入失败。";
            DeleteFileW(std::wstring(destination).c_str());
            return false;
        }
        if (asset.size && received != asset.size)
        {
            error = Fmt(L"下载大小不符：收到 %llu 字节，期望 %llu 字节。", received, asset.size);
            DeleteFileW(std::wstring(destination).c_str());
            return false;
        }

        sha256 = Sha256File(destination);
        if (sha256.empty())
        {
            error = L"无法计算下载文件的 SHA-256。";
            return false;
        }
        std::wstring expected = asset.digest;
        if (!expected.empty())
        {
            size_t colon = expected.find(L':');
            if (colon != std::wstring::npos)
            {
                expected = expected.substr(colon + 1);
            }
            expected = ToLower(expected);
            // Release digests are published by GitHub for the asset bytes. A mismatch must stop the install.
            // GitHub's digest may be absent for older releases, in which case the computed hash is reported instead.
            if (!expected.empty() && ToLower(sha256) != expected)
            {
                error = L"SHA-256 校验失败，下载文件与 GitHub 公布的摘要不一致。";
                DeleteFileW(std::wstring(destination).c_str());
                return false;
            }
        }
        return true;
    }
}
