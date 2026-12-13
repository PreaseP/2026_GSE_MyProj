#pragma once
#include <string>
#include "SaveGame.h"

class KoreanText;

class StartMenu
{
public:
    enum class Action
    {
        None,
        NewGame,
        Load,
        Resume,
        Save,
        MainMenu,
        Quit
    };
    void Update(float dt);
    void Move(int direction);
    void Hover(int x, int y, int width, int height);
    Action Click(int x, int y, int width, int height);
    Action Activate();
    Action Back();
    void ShowTitle();
    void ShowPause();

    bool DebugHud() const
    {
        return debugHud;
    }

    void ToggleDebugHud()
    {
        debugHud = !debugHud;
    }
    void SetSlots(const std::array<SaveGame::Slot, SaveGame::SlotCount>& slots);
    void SetSaving(bool saving, bool blocked = false);
    int ChosenSlot() const;
    void Notice(std::wstring text);
    void Draw(int width, int height, KoreanText& text, KoreanText& largeText) const;

private:
    enum class Page
    {
        Title,
        NewSlots,
        LoadSlots,
        Pause,
        Confirm
    };
    static int RowCount(Page page);
    static float RowTop(Page page, int row);
    bool debugHud = false;
    bool Enabled(int index) const;
    int Hit(int x, int y, int width, int height) const;
    Action Confirm(Action action);
    Page page = Page::Title, returnPage = Page::Title;
    Action pending = Action::None;
    std::array<SaveGame::Slot, SaveGame::SlotCount> slots;
    int chosenSlot = -1, returnSelected = 0;
    bool gameContext = false, saving = false, blocked = false;
    int selected = 0;
    float time = 0;
    std::wstring notice;
};
