#pragma once
#include "Renderer.h"

enum class DropType
{
    Soul,
    Upgrade,
    Heal,
    Magnet
};
enum class GameEventType
{
    EnemyKilled,
    ItemCollected,
    PlayerHit,
    PlayerLeveledUp
};

struct GameEvent
{
    GameEventType type;
    Point position;
    DropType item = DropType::Soul;
};
