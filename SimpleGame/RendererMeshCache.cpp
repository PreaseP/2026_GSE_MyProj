#include "stdafx.h"
#include "Renderer.h"
#include "CpuScopeTimer.h"
#include <Windows.h>
#include <fstream>
#include <cmath>
#include <cstring>
#include <algorithm>

namespace
{
    // Bump when the binary layout or any persisted model recipe changes.
    const std::uint32_t CacheVersion = 2;
    const std::uint32_t MaxInstances = 65536;

    bool ValidName(const std::string& name)
    {
        return !name.empty() && name.size() <= 96 && name.find("..") == std::string::npos &&
               std::all_of(name.begin(), name.end(),
                           [](char c)
                           {
                               return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                      (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
                           });
    }

    std::uint64_t Checksum(std::uint64_t hash, const void* data, size_t bytes)
    {
        const auto* source = static_cast<const unsigned char*>(data);
        for (size_t i = 0; i < bytes; ++i)
        {
            hash = (hash ^ source[i]) * 1099511628211ull;
        }
        return hash;
    }

    template <class T> bool Read(std::ifstream& file, T& value)
    {
        return static_cast<bool>(file.read(reinterpret_cast<char*>(&value), sizeof(value)));
    }

    template <class T> void Write(std::ofstream& file, const T& value)
    {
        file.write(reinterpret_cast<const char*>(&value), sizeof(value));
    }
} // namespace

bool Renderer::LoadModel(const std::string& asset, CachedMesh& mesh)
{
    CpuScopeTimer timer(metrics.diskReadMs);
    static_assert(sizeof(Instance) == 88, "Update cache schema when changing instance layout");
    if (cacheDirectory.empty() || !ValidName(asset))
    {
        ++metrics.diskErrors;
        metrics.events.push_back({asset, "cache_unavailable"});
        return false;
    }
    const auto path = cacheDirectory + std::wstring(asset.begin(), asset.end()) + L".mesh";
    std::ifstream file(path.c_str(), std::ios::binary);
    if (!file)
    {
        const DWORD attributes = GetFileAttributesW(path.c_str());
        const DWORD error = GetLastError();
        if (attributes == INVALID_FILE_ATTRIBUTES &&
            (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND))
        {
            ++metrics.diskMisses;
            metrics.events.push_back({asset, "disk_miss"});
        }
        else
        {
            ++metrics.diskErrors;
            metrics.events.push_back({asset, "disk_read_error"});
        }
        return false;
    }
    const auto invalid = [&]()
    {
        ++metrics.diskInvalid;
        metrics.events.push_back({asset, "disk_invalid"});
        mesh.data[0].clear();
        mesh.data[1].clear();
        return false;
    };
    char magic[8] = {};
    std::uint32_t version = 0, stride = 0, counts[2] = {};
    std::uint64_t expected = 0;
    file.read(magic, sizeof(magic));
    if (!file || std::memcmp(magic, "GSEMESH1", 8) != 0 || !Read(file, version) || version != CacheVersion ||
        !Read(file, stride) || stride != sizeof(Instance) || !Read(file, counts[0]) ||
        !Read(file, counts[1]) || counts[0] > MaxInstances || counts[1] > MaxInstances ||
        !Read(file, expected))
    {
        return invalid();
    }
    std::uint64_t hash = 14695981039346656037ull;
    for (int type = 0; type < 2; ++type)
    {
        auto& data = mesh.data[type];
        data.resize(counts[type]);
        const auto bytes = data.size() * sizeof(Instance);
        if (bytes && !file.read(reinterpret_cast<char*>(data.data()), bytes))
        {
            return invalid();
        }
        hash = Checksum(hash, data.data(), bytes);
        for (const auto& instance : data)
        {
            const auto valid = [](const float* begin, size_t count)
            {
                for (size_t i = 0; i < count; ++i)
                {
                    if (!std::isfinite(begin[i]) || std::abs(begin[i]) > 1000000.0f)
                    {
                        return false;
                    }
                }
                return true;
            };
            if (!valid(instance.origin, 3) || !valid(instance.b, 3) || !valid(instance.c, 3) ||
                !valid(instance.d, 3) || !valid(instance.color, 4) || !valid(instance.occluderMinimum, 3) ||
                !valid(instance.occluderMaximum, 3))
            {
                return invalid();
            }
        }
    }
    if (hash != expected || file.peek() != std::ifstream::traits_type::eof())
    {
        return invalid();
    }
    ++metrics.diskHits;
    metrics.events.push_back({asset, "disk_hit"});
    return true;
}

void Renderer::SaveModel(const std::string& asset, const CachedMesh& mesh)
{
    CpuScopeTimer timer(metrics.diskWriteMs);
    if (cacheDirectory.empty() || !ValidName(asset))
    {
        return;
    }
    const auto path = cacheDirectory + std::wstring(asset.begin(), asset.end()) + L".mesh";
    const auto temporary = path + L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    bool ok = false;
    {
        std::ofstream file(temporary.c_str(), std::ios::binary | std::ios::trunc);
        if (file && mesh.data[0].size() <= MaxInstances && mesh.data[1].size() <= MaxInstances)
        {
            file.write("GSEMESH1", 8);
            Write(file, CacheVersion);
            const auto stride = static_cast<std::uint32_t>(sizeof(Instance));
            Write(file, stride);
            for (const auto& data : mesh.data)
            {
                const auto count = static_cast<std::uint32_t>(data.size());
                Write(file, count);
            }
            std::uint64_t hash = 14695981039346656037ull;
            for (const auto& data : mesh.data)
            {
                hash = Checksum(hash, data.data(), data.size() * sizeof(Instance));
            }
            Write(file, hash);
            for (const auto& data : mesh.data)
            {
                if (!data.empty())
                {
                    file.write(reinterpret_cast<const char*>(data.data()), data.size() * sizeof(Instance));
                }
            }
            file.flush();
            ok = static_cast<bool>(file);
            file.close();
            ok = ok && !file.fail();
        }
    }
    if (ok)
    {
        ok = MoveFileExW(temporary.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    }
    if (ok)
    {
        ++metrics.diskWrites;
        metrics.events.push_back({asset, "disk_write"});
    }
    else
    {
        DeleteFileW(temporary.c_str());
        ++metrics.diskErrors;
        metrics.events.push_back({asset, "disk_write_error"});
    }
}
