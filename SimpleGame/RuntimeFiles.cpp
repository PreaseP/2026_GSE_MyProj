#include "stdafx.h"
#include "RuntimeFiles.h"
#include <Windows.h>
#include <vector>

namespace RuntimeFiles
{
    std::wstring Directory(const wchar_t* name)
    {
        std::vector<wchar_t> path(32768);
        const DWORD length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!length || length >= path.size())
        {
            return {};
        }
        std::wstring result(path.data(), length);
        const auto slash = result.find_last_of(L"\\/");
        if (slash == std::wstring::npos)
        {
            return {};
        }
        result.resize(slash + 1);
        result += name;
        if (!CreateDirectoryW(result.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        {
            return {};
        }
        const auto attributes = GetFileAttributesW(result.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            return {};
        }
        return result + L"\\";
    }

    std::string Utf8(const std::wstring& text)
    {
        if (text.empty())
        {
            return {};
        }
        const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr,
                                             0, nullptr, nullptr);
        std::string result(size, 0);
        if (size)
        {
            WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), &result[0], size,
                                nullptr, nullptr);
        }
        return result;
    }
} // namespace RuntimeFiles
