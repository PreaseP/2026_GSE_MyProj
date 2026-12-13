#include "stdafx.h"
#include "StartMenu.h"
#include "KoreanText.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
    const float MenuX = 110, MenuY = 330, MenuWidth = 400, RowHeight = 56, RowStep = 70;

    struct Layout
    {
        float scale, left, top;

        Layout(int width, int height)
        {
            scale = (std::min)(width / 1280.0f, height / 800.0f);
            scale = (std::max)(.001f, scale);
            left = (width - 1280 * scale) * .5f;
            top = (height - 800 * scale) * .5f;
        }
    };

    void Rect(float x, float y, float width, float height, Color color, float alpha = 1)
    {
        glColor4f(color.r, color.g, color.b, alpha);
        glBegin(GL_QUADS);
        glVertex2f(x, y);
        glVertex2f(x + width, y);
        glVertex2f(x + width, y + height);
        glVertex2f(x, y + height);
        glEnd();
    }

    void Line(float x1, float y1, float x2, float y2, Color color, float alpha = 1)
    {
        glColor4f(color.r, color.g, color.b, alpha);
        glBegin(GL_LINES);
        glVertex2f(x1, y1);
        glVertex2f(x2, y2);
        glEnd();
    }

    void Tower(float x, float y, float width, float height, int pattern, Color accent)
    {
        Rect(x + 12, y + 12, width, height, Color(.012f, .026f, .048f));
        Rect(x, y, width, height, Color(.024f, .049f, .075f));
        Rect(x + width - 9, y, 9, height, Color(.015f, .032f, .056f));
        Line(x, y, x + width, y, accent, .65f);
        Line(x + width - 9, y, x + width - 9, y + height, accent, .25f);
        for (int row = 0; row < static_cast<int>(height / 20); ++row)
        {
            for (int col = 0; col < static_cast<int>((width - 16) / 15); ++col)
            {
                if ((row * 7 + col * 11 + pattern) % 5 < 2)
                {
                    Rect(x + 8 + col * 15, y + 11 + row * 20, 4, 8, accent, .25f);
                }
            }
        }
    }

    void Drone(float x, float y, float bob)
    {
        const Color cyan(.13f, .86f, .94f);
        y += bob;
        for (int side : {-1, 1})
        {
            Line(x + side * 38, y, x + side * 92, y - 8, cyan, .8f);
            Rect(x + side * 92 - 22, y - 14, 44, 14, Color(.08f, .16f, .22f));
            Rect(x + side * 92 - 27, y - 16, 54, 2, cyan, .8f);
            Line(x + side * 92, y + 2, x + side * 92, y + 26, cyan, .12f);
        }
        Rect(x - 40, y - 22, 80, 45, Color(.09f, .17f, .23f));
        Rect(x - 32, y - 27, 64, 8, Color(.2f, .31f, .37f));
        Rect(x - 29, y + 3, 58, 8, Color(.015f, .032f, .05f));
        Rect(x - 18, y + 5, 36, 3, cyan);
        Line(x - 40, y + 23, x + 40, y + 23, cyan, .6f);
        Line(x - 17, y + 25, x - 25, y + 42, cyan, .5f);
        Line(x + 17, y + 25, x + 25, y + 42, cyan, .5f);
    }
} // namespace

int StartMenu::RowCount(Page page)
{
    return page == Page::Confirm ? 2 : page == Page::Pause ? 5 : 4;
}

float StartMenu::RowTop(Page page, int row)
{
    if (page == Page::NewSlots || page == Page::LoadSlots)
    {
        return 310 + row * 84.0f;
    }
    return MenuY + row * (page == Page::Pause ? 60.f : RowStep);
}

bool StartMenu::Enabled(int index) const
{
    if (blocked)
    {
        return false;
    }
    if (page == Page::Title && (index == 1 || index == 2))
    {
        return std::any_of(slots.begin(), slots.end(),
                           [](const SaveGame::Slot& slot)
                           {
                               return slot.valid;
                           });
    }
    if (page == Page::LoadSlots && index < SaveGame::SlotCount)
    {
        return slots[index].valid;
    }
    if (page == Page::Pause && (index == 1 || index == 2))
    {
        return !saving;
    }
    return true;
}

void StartMenu::ShowTitle()
{
    page = Page::Title;
    selected = 0;
    gameContext = blocked = false;
    notice.clear();
}

void StartMenu::ShowPause()
{
    page = Page::Pause;
    selected = 0;
    gameContext = true;
    notice.clear();
}

void StartMenu::SetSlots(const std::array<SaveGame::Slot, SaveGame::SlotCount>& values)
{
    slots = values;
}

void StartMenu::SetSaving(bool value, bool waiting)
{
    saving = value;
    blocked = waiting;
}

int StartMenu::ChosenSlot() const
{
    return chosenSlot;
}

void StartMenu::Update(float dt)
{
    time += dt;
}

void StartMenu::Move(int direction)
{
    if (!blocked)
    {
        const int count = RowCount(page);
        selected = (selected + (direction < 0 ? count - 1 : 1)) % count;
    }
}

int StartMenu::Hit(int x, int y, int width, int height) const
{
    const Layout layout(width, height);
    const float px = (x - layout.left) / layout.scale, py = (y - layout.top) / layout.scale;
    if (page == Page::Confirm)
    {
        for (int i = 0; i < 2; ++i)
        {
            if (px >= 370 + i * 300 && px <= 590 + i * 300 && py >= 456 && py <= 512)
            {
                return i;
            }
        }
        return -1;
    }
    if (px < MenuX || px > MenuX + MenuWidth)
    {
        return -1;
    }
    for (int row = 0; row < RowCount(page); ++row)
    {
        const bool slotPage = page == Page::NewSlots || page == Page::LoadSlots;
        const float top = RowTop(page, row);
        if (py >= top && py <= top + (slotPage && row < 3 ? 74 : RowHeight))
        {
            return row;
        }
    }
    return -1;
}

void StartMenu::Hover(int x, int y, int width, int height)
{
    const int hit = Hit(x, y, width, height);
    if (!blocked && hit >= 0 && hit != selected)
    {
        selected = hit;
    }
}

StartMenu::Action StartMenu::Click(int x, int y, int width, int height)
{
    const int hit = Hit(x, y, width, height);
    if (hit < 0)
    {
        return Action::None;
    }
    selected = hit;
    return Activate();
}

StartMenu::Action StartMenu::Activate()
{
    if (!Enabled(selected))
    {
        notice = blocked  ? L"저장 후 메인 메뉴로 이동 중입니다."
                 : saving ? L"저장이 진행 중입니다. 완료 후 다시 선택해 주세요."
                          : L"불러올 수 있는 저장 데이터가 없습니다.";
        return Action::None;
    }
    if (page == Page::Confirm)
    {
        const bool accepted = selected == 1;
        page = returnPage;
        selected = returnSelected;
        return accepted ? pending : Action::None;
    }
    notice.clear();
    if (page == Page::Title)
    {
        if (selected == 3)
        {
            return Action::Quit;
        }
        if (selected == 1)
        {
            chosenSlot = -1;
            for (int i = 0; i < SaveGame::SlotCount; ++i)
            {
                if (slots[i].valid && (chosenSlot < 0 || slots[i].timestamp > slots[chosenSlot].timestamp))
                {
                    chosenSlot = i;
                }
            }
            return Action::Load;
        }
        page = selected == 0 ? Page::NewSlots : Page::LoadSlots;
        selected = 0;
        return Action::None;
    }
    if (page == Page::NewSlots || page == Page::LoadSlots)
    {
        if (selected == 3)
        {
            return Back();
        }
        chosenSlot = selected;
        if (page == Page::LoadSlots)
        {
            return Action::Load;
        }
        return slots[chosenSlot].exists ? Confirm(Action::NewGame) : Action::NewGame;
    }
    if (selected == 0)
    {
        return Action::Resume;
    }
    if (selected == 3)
    {
        ToggleDebugHud();
        return Action::None;
    }
    return Confirm(selected == 1 ? Action::Save : selected == 2 ? Action::MainMenu : Action::Quit);
}

StartMenu::Action StartMenu::Confirm(Action action)
{
    pending = action;
    returnPage = page;
    returnSelected = selected;
    page = Page::Confirm;
    selected = 0; // Cancel is always the initial selection.
    return Action::None;
}

StartMenu::Action StartMenu::Back()
{
    if (blocked)
    {
        return Action::None;
    }
    notice.clear();
    if (page == Page::Confirm)
    {
        page = returnPage;
        selected = returnSelected;
        return Action::None;
    }
    if (page == Page::NewSlots || page == Page::LoadSlots)
    {
        ShowTitle();
        return Action::None;
    }
    return gameContext ? Action::Resume : Action::Quit;
}

void StartMenu::Notice(std::wstring text)
{
    notice = std::move(text);
}

void StartMenu::Draw(int width, int height, KoreanText& text, KoreanText& largeText) const
{
    const Layout layout(width, height);
    const Color cyan(.17f, .86f, .93f), pink(.86f, .23f, .48f), white(.85f, .91f, .95f),
        muted(.37f, .47f, .55f);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glUseProgram(0);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0);
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_LINE_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!gameContext)
    {
        glClearColor(.008f, .014f, .026f, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    }
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, width, height, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glTranslatef(layout.left, layout.top, 0);
    glScalef(layout.scale, layout.scale, 1);
    glLineWidth(1);

    if (!gameContext)
    {
        // Standalone title art: the gameplay world is not created or simulated behind the menu.
        Rect(0, 0, 1280, 800, Color(.01f, .019f, .034f));
        for (int i = 0; i < 28; ++i)
        {
            Line(650 + i * 34.0f, 0, 650 + i * 34.0f, 800, cyan, .025f);
        }
        for (int i = 0; i < 12; ++i)
        {
            Line(540, 440 + i * 30.0f, 1280, 440 + i * 30.0f, cyan, .035f);
        }
        for (int i = 0; i < 12; ++i)
        {
            Line(940, 430, 300 + i * 120.0f, 800, cyan, .06f);
        }
        Tower(608, 225, 92, 355, 2, cyan);
        Tower(724, 120, 112, 460, 7, cyan);
        Tower(866, 256, 92, 324, 4, pink);
        Tower(996, 168, 144, 412, 1, cyan);
        Tower(1166, 285, 105, 295, 3, pink);
        Line(600, 582, 1280, 582, cyan, .35f);
        Rect(970, 272, 18, 112, pink, .55f);
        Rect(705, 188, 5, 183, cyan, .6f);
        const float scan = 100 + std::fmod(time * 18, 520.0f);
        Line(600, scan, 1270, scan, cyan, .14f);
        Drone(969, 478, std::sin(time * 1.2f) * 6);
    }
    else
    {
        Rect(-layout.left / layout.scale, -layout.top / layout.scale, width / layout.scale,
             height / layout.scale, Color(0, .008f, .02f), .72f);
    }
    Rect(74, 80, 486, 640, Color(.008f, .017f, .029f), .96f);
    Line(74, 80, 208, 80, cyan, .8f);
    Line(74, 80, 74, 116, cyan, .8f);
    Line(426, 720, 560, 720, cyan, .35f);
    Line(560, 684, 560, 720, cyan, .35f);
    Rect(110, 139, 45, 3, cyan);

    glColor3f(white.r, white.g, white.b);
    glLineWidth(2);
    // Title strokes in the menu's existing virtual canvas, submitted as one batch.
    constexpr float title[][4] = {
        {40, 0, 0, 0},     {0, 0, 0, 64},      {0, 64, 40, 64},    {0, 32, 33, 32},                       // E
        {58, 0, 100, 0},   {100, 0, 100, 64},  {100, 64, 58, 64},  {58, 64, 58, 0},    {82, 46, 106, 69}, // Q
        {120, 0, 120, 57}, {120, 57, 127, 64}, {127, 64, 155, 64}, {155, 64, 162, 57}, {162, 57, 162, 0}, // U
        {178, 64, 201, 0}, {201, 0, 224, 64},  {187, 39, 215, 39},                                        // A
        {241, 0, 241, 64}, {241, 64, 282, 64}};                                                           // L
    glBegin(GL_LINES);
    for (const auto& stroke : title)
    {
        glVertex2f(110 + stroke[0] * 1.05f, 178 + stroke[1]);
        glVertex2f(110 + stroke[2] * 1.05f, 178 + stroke[3]);
    }
    glEnd();
    glLineWidth(1);

    const Page shown = page == Page::Confirm ? returnPage : page;
    const int focused = page == Page::Confirm ? returnSelected : selected;
    const bool slotPage = shown == Page::NewSlots || shown == Page::LoadSlots;
    const wchar_t* titleLabels[] = {L"새 게임", L"이어하기", L"불러오기", L"게임 종료"};
    const wchar_t* pauseLabels[] = {L"게임 재개", L"저장", L"메인 메뉴 이동",
                                    debugHud ? L"디버그 UI   켜짐  [F3]" : L"디버그 UI   꺼짐  [F3]",
                                    L"게임 종료"};
    for (int row = 0; row < RowCount(shown); ++row)
    {
        const float y = RowTop(shown, row);
        const float rowHeight = slotPage && row < 3 ? 74 : RowHeight;
        const bool focus = row == focused, enabled = page == Page::Confirm || Enabled(row);
        const Color accent = row == RowCount(shown) - 1 ? pink : cyan;
        Rect(MenuX, y, MenuWidth, rowHeight, focus ? Color(.035f, .10f, .14f) : Color(.017f, .034f, .052f),
             enabled ? .95f : .55f);
        if (focus)
        {
            Rect(MenuX, y, 3, rowHeight, enabled ? accent : muted);
            Line(MenuX, y, MenuX + MenuWidth, y, enabled ? accent : muted, .35f);
            Line(MenuX, y + rowHeight, MenuX + MenuWidth, y + rowHeight, enabled ? accent : muted, .35f);
        }
    }

    const auto Label = [&](float x, float baseline, const std::wstring& value, Color color, bool big = false)
    {
        auto& font = big && layout.scale >= .85f ? largeText : text;
        font.Draw(static_cast<int>(layout.left + x * layout.scale),
                  static_cast<int>(layout.top + baseline * layout.scale), height, value, color);
    };
    if (layout.scale >= .7f)
    {
        Label(110, 117, L"OPEN WORLD RPG", muted);
        Label(110, 289,
              shown == Page::Pause       ? L"일시 정지"
              : shown == Page::NewSlots  ? L"새 게임 · 슬롯 선택"
              : shown == Page::LoadSlots ? L"불러오기 · 슬롯 선택"
                                         : L"전승의 도시",
              cyan);
        Label(110, 751, L"↑ ↓ / W S  이동    Enter  선택    마우스 클릭", muted);
        if (!gameContext)
        {
            Label(894, 646, L"하나의 죽음, 하나의 생명.", muted);
        }
    }
    for (int row = 0; row < RowCount(shown); ++row)
    {
        const bool enabled = page == Page::Confirm || Enabled(row);
        const float y = RowTop(shown, row);
        if (slotPage && row < 3)
        {
            const auto& slot = slots[row];
            Label(MenuX + 16, y + 27,
                  L"슬롯 " + std::to_wstring(row + 1) + L"   " +
                      (slot.valid    ? slot.town
                       : slot.exists ? L"불러올 수 없는 데이터"
                                     : L"빈 슬롯"),
                  enabled ? white : muted);
            if (slot.valid)
            {
                Label(MenuX + 16, y + 56, slot.savedAt, muted);
                if (slot.endingComplete)
                {
                    Label(MenuX + MenuWidth - 115, y + 56, L"엔딩 완료", cyan);
                }
            }
        }
        else
        {
            Label(MenuX + 22, y + 36,
                  slotPage               ? L"뒤로"
                  : shown == Page::Pause ? pauseLabels[row]
                                         : titleLabels[row],
                  enabled ? white : muted, true);
        }
    }
    const std::wstring hint = !notice.empty()        ? notice
                              : saving               ? L"저장 중..."
                              : slotPage             ? L"사용할 세이브 슬롯을 선택해 주세요."
                              : shown == Page::Pause ? L"Esc로 게임을 재개할 수 있습니다."
                                                     : L"새 게임 또는 저장된 게임을 선택해 주세요.";
    Label(110, 650, hint, notice.empty() ? muted : cyan);
    if (layout.scale >= .7f)
    {
        Label(110, 684, L"세이브 슬롯 3개 · Esc 정지 메뉴에서 저장", muted);
    }
    if (page == Page::Confirm)
    {
        Rect(-layout.left / layout.scale, -layout.top / layout.scale, width / layout.scale,
             height / layout.scale, Color(0, 0, 0), .7f);
        Rect(240, 260, 800, 290, Color(.018f, .04f, .064f));
        Line(240, 260, 1040, 260, cyan);
        std::wstring message = pending == Action::NewGame ? L"이미 저장된 데이터가 있습니다."
                               : pending == Action::Quit  ? L"저장되지 않은 내용은 사라집니다."
                                                          : L"지금까지의 진행 내역이 저장됩니다.";
        Label(280, 316, L"확인", cyan, true);
        Label(280, 352, message, white);
        Label(280, 384, L"계속하시겠습니까?", white);
        if (pending == Action::NewGame && layout.scale >= .7f)
        {
            Label(280, 420, L"선택한 슬롯의 기존 진행 내역을 새 게임으로 덮어씁니다.", muted);
        }
        else if (pending == Action::MainMenu && layout.scale >= .7f)
        {
            Label(280, 420, L"저장이 완료되면 메인 메뉴로 이동합니다.", muted);
        }
        for (int i = 0; i < 2; ++i)
        {
            Rect(370 + i * 300.0f, 456, 220, 56,
                 selected == i ? Color(.05f, .20f, .25f) : Color(.03f, .07f, .1f));
            Label(448 + i * 300.0f, 491, i == 0 ? L"취소" : L"확인", selected == i ? cyan : white, true);
        }
    }

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
}
