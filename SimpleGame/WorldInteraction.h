#pragma once
#include "InteractionPath.h"
#include "NpcInteraction.h"
#include "QuestJournal.h"
#include <string>
#include <vector>

class PrototypeWorld;
class Renderer;
class KoreanText;

class WorldInteraction
{
public:
    void Reset();
    void Pointer(int x, int y, const PrototypeWorld& world, int width, int height);
    void Leave();
    void Click(bool right, int x, int y, PrototypeWorld& world, int width, int height);
    bool Key(unsigned char key, PrototypeWorld& world);
    void SelectOffer(int direction);
    void CancelMovement();
    void Suspend(WorldSociety& society);
    bool Steer(float dt, PrototypeWorld& world, float& horizontal, float& vertical);
    void UpdateBanner(float dt, const PrototypeWorld& world);
    void RefreshHover(const PrototypeWorld& world, int width, int height);
    void Draw(Renderer& renderer, KoreanText& text, const PrototypeWorld& world) const;
    bool Trading() const;
    bool Modal() const;
    bool StoryDialogue() const;
    bool PointerRay(const PrototypeWorld& world, int width, int height, double& x, double& y) const;

private:
    using Object = QuestJournal::Object;
    static constexpr int GrowthFirst = 2, MaterialOffer = 5, OfferCount = 6;

    struct Panel
    {
        int x, y, width, height;
    };

    struct Hit
    {
        std::uint64_t person = 0;
        Object object = Object::None;
        std::uint64_t material = 0;
    };

    Panel ContextPanel(int x, int y, int width, int height) const;
    static bool Contains(const Panel& panel, int x, int y);
    Hit Pick(const PrototypeWorld& world, int width, int height) const;
    const WorldSociety::Person* Target(const WorldSociety& society) const;
    bool Reachable(const PrototypeWorld& world) const;
    bool MaterialReachable(const PrototypeWorld& world, const WorldSociety::MaterialDrop& drop) const;
    void StartAction(PrototypeWorld& world);
    void ClosePanel(WorldSociety& society);
    void SelectTopic(int topic, const WorldSociety& society);
    void Exchange(PrototypeWorld& world);
    void QuestAction(PrototypeWorld& world);
    void ConfirmEncounter(PrototypeWorld& world);
    void AdvanceEncounter(PrototypeWorld& world);
    void DrawEncounter(KoreanText& font, const PrototypeWorld& world, int width, int height) const;
    size_t VisibleDialogueCharacters() const;
    void Notice(std::wstring text);
    enum class Banner
    {
        None,
        Zone,
        Accepted,
        Completed
    };
    Banner banner = Banner::None;
    float bannerAge = 0;
    int bannerTown = -2; // -2 uninitialized, -1 wilderness, otherwise a town index.
    void DrawBanner(KoreanText& font, int width, int height, const PrototypeWorld& world) const;
    InteractionPath route;
    size_t waypoint = 0;
    std::uint64_t hovered = 0, menuTarget = 0, target = 0, incarnation = 0;
    std::uint64_t menuIncarnation = 0;
    std::uint64_t hoveredMaterial = 0, targetMaterial = 0;
    int openingOffer = 0;
    int pointerX = 0, pointerY = 0, menuX = 0, menuY = 0, offer = 0;
    WorldSociety::MonsterKind materialGive = WorldSociety::MonsterKind::Winged;
    WorldSociety::MonsterKind materialReceive = WorldSociety::MonsterKind::Legged;
    int topic = 0;
    int topicCount = 3;
    Object hoveredObject = Object::None, menuObject = Object::None, targetObject = Object::None;
    bool questPresented = false;
    NpcInteraction::Action action = NpcInteraction::Action::Talk;
    std::vector<NpcInteraction::Definition> menuActions;
    std::wstring dialogueText;

    enum class Speaker
    {
        Player,
        Girl,
        Mayor
    };
    struct Speech
    {
        Speaker speaker;
        const wchar_t* text;
    };

    std::vector<Speech> encounterLines;
    size_t dialogueLine = 0;
    float dialogueTime = 0;
    bool inside = false, contextOpen = false, approaching = false, trading = false, talking = false;
    float replan = 0, approachTime = 0, noticeTime = 0;
    std::wstring notice;
};
