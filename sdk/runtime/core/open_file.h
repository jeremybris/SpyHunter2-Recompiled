#pragma once
// fopen for a path: Windows' own fopen would read the name in the system's code page
#include <cstdio>
#include <filesystem>
#include <string>

inline std::FILE* OpenFile(const std::filesystem::path& path, const char* mode) {
#ifdef _WIN32
    return _wfopen(path.c_str(), std::wstring(mode, mode + std::char_traits<char>::length(mode)).c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}
