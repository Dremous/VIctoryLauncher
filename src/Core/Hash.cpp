#include "pch.h"
#include "Core/Hash.h"
#include "Core/Util.h"

namespace VictoryLauncher::Core
{
    namespace
    {
        std::wstring Hex(const std::vector<BYTE>& bytes)
        {
            std::wstring result;
            result.reserve(bytes.size() * 2);
            for (BYTE value : bytes)
            {
                BYTE high = static_cast<BYTE>(value >> 4);
                BYTE low = static_cast<BYTE>(value & 0x0F);
                result.push_back(high < 10 ? static_cast<wchar_t>(L'0' + high) : static_cast<wchar_t>(L'a' + high - 10));
                result.push_back(low < 10 ? static_cast<wchar_t>(L'0' + low) : static_cast<wchar_t>(L'a' + low - 10));
            }
            return result;
        }

        std::wstring Finish(BCRYPT_HASH_HANDLE hash)
        {
            std::vector<BYTE> digest(32);
            NTSTATUS status = BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0);
            BCryptDestroyHash(hash);
            if (!BCRYPT_SUCCESS(status))
            {
                return {};
            }
            return Hex(digest);
        }
    }

    std::wstring Sha256File(std::wstring_view path)
    {
        std::ifstream stream{std::filesystem::path(path), std::ios::binary};
        if (!stream)
        {
            return {};
        }
        BCRYPT_ALG_HANDLE algorithm = nullptr;
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0)))
        {
            return {};
        }
        BCRYPT_HASH_HANDLE hash = nullptr;
        NTSTATUS status = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0);
        if (!BCRYPT_SUCCESS(status))
        {
            BCryptCloseAlgorithmProvider(algorithm, 0);
            return {};
        }
        std::vector<BYTE> buffer(1 << 20);
        while (stream)
        {
            stream.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
            std::streamsize read = stream.gcount();
            if (read <= 0)
            {
                break;
            }
            status = BCryptHashData(hash, buffer.data(), static_cast<ULONG>(read), 0);
            if (!BCRYPT_SUCCESS(status))
            {
                BCryptDestroyHash(hash);
                BCryptCloseAlgorithmProvider(algorithm, 0);
                return {};
            }
        }
        std::wstring result = Finish(hash);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return result;
    }

    std::wstring Sha256Text(std::wstring_view text)
    {
        BCRYPT_ALG_HANDLE algorithm = nullptr;
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0)))
        {
            return {};
        }
        BCRYPT_HASH_HANDLE hash = nullptr;
        NTSTATUS status = BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0);
        if (!BCRYPT_SUCCESS(status))
        {
            BCryptCloseAlgorithmProvider(algorithm, 0);
            return {};
        }
        std::string bytes = Utf8FromWide(text);
        status = BCryptHashData(hash, reinterpret_cast<PUCHAR>(bytes.data()), static_cast<ULONG>(bytes.size()), 0);
        if (!BCRYPT_SUCCESS(status))
        {
            BCryptDestroyHash(hash);
            BCryptCloseAlgorithmProvider(algorithm, 0);
            return {};
        }
        std::wstring result = Finish(hash);
        BCryptCloseAlgorithmProvider(algorithm, 0);
        return result;
    }
}
