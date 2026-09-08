#pragma once
#include "Renderer.h"
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

class PrototypeWorld {
public:
    void Update(float dt, float horizontal, float vertical, bool running, int width, int height);
    void Draw(Renderer& renderer) const;
    void Reset();
    void Zoom(float delta);
    void ToggleChunks() { showChunks = !showChunks; }
    double CameraX() const { return cameraX; }
    double CameraY() const { return cameraY; }
    float Scale() const { return zoom; }
    std::int64_t ChunkX() const;
    std::int64_t ChunkY() const;
    size_t ActiveChunks() const { return chunks.size(); }
private:
    using Key = std::pair<std::int64_t, std::int64_t>;
    struct Building { double x,y,w,d,h; Color color; Color neon; };
    struct Chunk { std::vector<Building> buildings; bool plaza; };
    static const int ChunkSize = 384;
    static std::uint64_t Hash(std::int64_t x, std::int64_t y);
    Chunk Generate(Key key) const;
    void Stream(int width, int height);
    bool Blocked(double x, double y) const;
    void DrawBuilding(Renderer& renderer, const Building& building) const;
    std::map<Key, Chunk> chunks;
    double playerX=32,playerY=32,cameraX=32,cameraY=32,droneX=10,droneY=10;
    float zoom=1.15f,time=0;
    bool showChunks=false;
};
