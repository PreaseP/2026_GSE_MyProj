#pragma once
#include <atomic>
#include <cstdint>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

// Worker owns output streams. Packets contain values only, never world/GL references.
class ProfileLogWriter
{
public:
    struct Packet
    {
        std::string frame, events, summary;
        bool flush = false;
    };

    ~ProfileLogWriter();
    void Start(std::wstring prefix, std::string header);
    void Enqueue(Packet packet);
    void Shutdown();

    std::uint64_t Dropped() const
    {
        return dropped.load();
    }

private:
    void Run(std::wstring prefix, std::string header);
    std::mutex mutex;
    std::condition_variable ready;
    std::deque<Packet> pending;
    std::thread worker;
    bool stopping = false;
    std::atomic<std::uint64_t> dropped{0};
};
