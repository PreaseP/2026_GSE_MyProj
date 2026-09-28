#pragma once
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>
#include <functional>

// Session-owned simulation data. No Actor, OpenGL or loaded-chunk dependency.
class WorldSociety
{
public:
    struct Position
    {
        double x = 32, y = 32;
    };
    enum class Job
    {
        Hunter,
        Merchant,
        Raider,
        Seeker,
        Machine,
        Player
    };
    enum class Activity
    {
        Travel,
        Hunt,
        Raid,
        Trade,
        Rest,
        Reflect,
        Dead
    };

    struct Person
    {
        std::uint64_t id = 0;
        Job job = Job::Hunter;
        Activity activity = Activity::Travel;
        Position position, destination, shotEnd;
        int home = 0, market = 0, gold = 40, cargo = 0, insight = 0, kills = 0, weapon = 0;
        float health = 100, maxHealth = 100;
        float greed = .5f, violence = .1f, wisdom = .2f;
        float cooldown = 0, actionTime = 0, deadTime = 0, shotTime = 0, hostile = 0;
        bool alive = true;
    };

    struct Town
    {
        std::wstring name;
        Position position;
        int gold = 1500, stock = 20, price = 8;
    };

    void Reset(unsigned seed);
    void Update(float dt);
    bool Fire(double range, float damage, const std::function<bool(Position, Position)>& clearShot);
    void Interact(char action);
    void TogglePK();
    void SelectNext();
    int TownAt(Position position) const;
    const Person* Selected() const;
    const std::vector<Person>& People() const;
    const std::vector<Town>& Towns() const;
    const std::deque<std::wstring>& Events() const;
    Person& Player();
    const Person& Player() const;
    bool PK() const;
    double Time() const;
    int Trades() const;
    int Respawns() const;
    static const wchar_t* JobName(Job job);
    static const wchar_t* ActivityName(Activity activity);
    static double Distance(Position a, Position b);

private:
    void Step(float dt);
    void Decide(Person& person);
    void Move(Person& person, Position target, float dt);
    void Hit(Person& attacker, Person& target, float damage);
    void Die(Person& victim, Person& killer);
    void Revive(Person& person);
    void Log(const std::wstring& text);
    bool Sell(Person& person, Town& town);
    bool Buy(Person& person, Town& town);
    Position HuntingGround(int home) const;
    std::vector<Person> people;
    std::vector<Town> towns;
    std::deque<std::wstring> events;
    std::mt19937 random;
    std::uint64_t nextId = 1, selected = 0;
    float accumulator = 0, economyTimer = 0;
    double time = 0;
    int trades = 0, respawns = 0;
    bool pk = false;
};
