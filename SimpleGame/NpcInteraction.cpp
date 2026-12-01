#include "stdafx.h"
#include "NpcInteraction.h"
#include <algorithm>
#include <cmath>

namespace NpcInteraction
{
    Definition Describe(Action action)
    {
        if (action == Action::Repair)
        {
            return {action, L"수리", 72, false};
        }
        if (action == Action::Inspect)
        {
            return {action, L"조사", 72, false};
        }
        return action == Action::Trade ? Definition{action, L"거래", WorldSociety::TradeRange, true}
                                       : Definition{action, L"대화", 72, false};
    }

    std::vector<Definition> Actions(const WorldSociety& society, std::uint64_t id)
    {
        if (!society.CanTalk(id))
        {
            return {};
        }
        std::vector<Definition> actions{Describe(Action::Talk)};
        if (society.FindPerson(id)->job == WorldSociety::Job::Merchant)
        {
            actions.push_back(Describe(Action::Trade));
        }
        return actions;
    }

    bool Allowed(const WorldSociety& society, std::uint64_t id, std::uint64_t incarnation, Action action)
    {
        const auto person = society.FindPerson(id);
        if (!person || person->incarnation != incarnation)
        {
            return false;
        }
        for (const auto& available : Actions(society, id))
        {
            if (available.action == action)
            {
                return true;
            }
        }
        return false;
    }

    const wchar_t* Topic(int topic)
    {
        switch (topic)
        {
            case 0:
                return L"당신에 대해";
            case 1:
                return L"이곳 소식";
            case 2:
                return L"하는 일";
            default:
                return L"";
        }
    }

    std::wstring Reply(const WorldSociety& society, std::uint64_t id, int topic)
    {
        if (!society.CanTalk(id))
        {
            return L"지금은 이야기를 나눌 수 없습니다.";
        }
        const auto& person = *society.FindPerson(id);
        const auto& home = society.Towns()[person.home];
        if (topic == 0)
        {
            if (society.ProjectEnded() && person.id > WorldSociety::StartingPopulation)
            {
                return L"난 " + person.name + L". 도시 밖에서 왔어. 이제 " + home.name +
                       L"에 집이 생겼으니 이곳에서 살아 보려고 해.";
            }
            return L"난 " + person.name + L". " + home.name + L"에 살고 있어. 지금은 " +
                   WorldSociety::ActivityName(person.activity) + L" 중이야.";
        }
        if (topic == 1)
        {
            const int here = society.TownAt(person.position);
            if (society.ProjectEnded() && here == 2)
            {
                return L"시장이 재산을 전부 도시 발전에 기부했대. 요즘은 광장 남쪽 집 앞의 작은 묘비에서 "
                       L"그를 볼 수 있어.";
            }
            const WorldSociety::News* report = nullptr;
            for (const auto& known : person.news)
            {
                if (known.town == here && (!report || known.observedAt > report->observedAt))
                {
                    report = &known;
                }
            }
            if (!report)
            {
                return L"이 근처에서 직접 확인한 소식은 아직 없어. 다른 마을 이야기는 편지나 다녀온 사람에게 "
                       L"들어야 해.";
            }
            const auto seconds = static_cast<long long>((std::max)(0.0, society.Time() - report->observedAt));
            return L"내가 들은 " + society.Towns()[report->town].name + L" 소식으로는 부품 가격이 " +
                   std::to_wstring(report->price) + L" Cr였어. " + std::to_wstring(seconds) +
                   L"초 전 소식이라 지금은 달라졌을 수도 있어.";
        }
        if (topic == 2)
        {
            switch (person.job)
            {
                case WorldSociety::Job::Hunter:
                    return L"사냥터에서 고장 난 기계를 정리하고 부품을 모아. 돌아오면 마을에서 거래하지.";
                case WorldSociety::Job::Merchant:
                    return L"마을 시장에서 부품을 거래해. 거래할 생각이면 시장 안에서 이야기하자.";
                case WorldSociety::Job::Raider:
                    return L"밖에서 쓸 만한 물건을 찾고 있어. 여기서는 잠깐 쉬려는 거야.";
                case WorldSociety::Job::Seeker:
                    return L"조용한 곳에서 생각을 정리하고 있어. 당장 필요한 것만 챙기며 지내지.";
                case WorldSociety::Job::Courier:
                    return L"마을 사이를 오가며 편지를 전해. 내가 직접 전하거나 들은 소식만 이야기할 수 "
                           L"있어.";
                default:
                    break;
            }
        }
        return L"다른 이야기를 골라 줘.";
    }
} // namespace NpcInteraction
