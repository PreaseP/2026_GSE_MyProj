#pragma once
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>

// Latest-only mailbox: network I/O never runs on the simulation thread.
class MonitoringPublisher
{
public:
    ~MonitoringPublisher();
    void Start();
    void Publish(std::string snapshot);
    void Stop();

private:
    void Run();
    std::mutex mutex;
    std::condition_variable ready;
    std::thread worker;
    std::string latest;
    bool stopping = false;
};
