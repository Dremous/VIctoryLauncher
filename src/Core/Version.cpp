#include "pch.h"
#include "Core/Version.h"
#include "Core/Util.h"

#include <tlhelp32.h>

namespace VictoryLauncher::Core
{
    int CompareVersionTags(std::wstring_view left, std::wstring_view right)
    {
        auto parse = [](std::wstring_view value)
        {
            std::vector<int> numbers;
            std::wstring text(value);
            size_t position = 0;
            while (position < text.size())
            {
                while (position < text.size() && (text[position] < L'0' || text[position] > L'9'))
                {
                    ++position;
                }
                int number = 0;
                bool found = false;
                while (position < text.size() && text[position] >= L'0' && text[position] <= L'9')
                {
                    number = number * 10 + (text[position] - L'0');
                    found = true;
                    ++position;
                }
                if (found)
                {
                    numbers.push_back(number);
                }
            }
            return numbers;
        };

        std::vector<int> a = parse(left);
        std::vector<int> b = parse(right);
        size_t count = std::max(a.size(), b.size());
        for (size_t i = 0; i < count; ++i)
        {
            int av = i < a.size() ? a[i] : 0;
            int bv = i < b.size() ? b[i] : 0;
            if (av < bv)
            {
                return -1;
            }
            if (av > bv)
            {
                return 1;
            }
        }
        return 0;
    }

    bool IsVersionNewer(std::wstring_view candidate, std::wstring_view current)
    {
        if (current.empty() || current == L"本地构建")
        {
            return true;
        }
        return CompareVersionTags(candidate, current) > 0;
    }

    std::wstring ShortHash(std::wstring_view hash)
    {
        if (hash.size() <= 16)
        {
            return std::wstring(hash);
        }
        return std::wstring(hash.substr(0, 16)) + L"…";
    }

    bool IsProcessRunning(std::wstring_view exeName)
    {
        PROCESSENTRY32W entry{};
        entry.dwSize = sizeof(entry);
        HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snapshot == INVALID_HANDLE_VALUE)
        {
            return false;
        }
        bool found = false;
        if (Process32FirstW(snapshot, &entry))
        {
            do
            {
                if (entry.szExeFile && _wcsicmp(entry.szExeFile, std::wstring(exeName).c_str()) == 0)
                {
                    found = true;
                    break;
                }
            } while (Process32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
        return found;
    }
}
