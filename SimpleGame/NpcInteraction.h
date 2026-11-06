#pragma once
#include "WorldSociety.h"

namespace NpcInteraction
{
    enum class Action
    {
        Talk,
        Trade,
        Repair,
        Inspect
    };

    struct Definition
    {
        Action action;
        const wchar_t* label;
        double range;
        bool requiresTown;
    };

    std::vector<Definition> Actions(const WorldSociety& society, std::uint64_t id);
    bool Allowed(const WorldSociety& society, std::uint64_t id, std::uint64_t incarnation, Action action);
    Definition Describe(Action action);
    const wchar_t* Topic(int topic);
    std::wstring Reply(const WorldSociety& society, std::uint64_t id, int topic);
} // namespace NpcInteraction
