#pragma once
#include <string>

namespace RuntimeFiles
{
    // Runtime artifacts live beside the executable, independent of the working directory.
    std::wstring Directory(const wchar_t* name);
    std::string Utf8(const std::wstring& text);
} // namespace RuntimeFiles
