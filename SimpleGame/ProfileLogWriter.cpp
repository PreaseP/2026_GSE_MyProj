#include "stdafx.h"
#include "ProfileLogWriter.h"
#include <fstream>
#include <iostream>
#include <utility>

ProfileLogWriter::~ProfileLogWriter()
{
    Shutdown();
}

void ProfileLogWriter::Start(std::wstring prefix, std::string header)
{
    // A session can restart after returning to the main menu or retrying initialization.
    stopping = false;
    worker = std::thread(&ProfileLogWriter::Run, this, std::move(prefix), std::move(header));
}

void ProfileLogWriter::Enqueue(Packet packet)
{
    // Never wait behind a slow disk/console or let the backlog grow without bound.
    std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
    if (!lock.owns_lock() || stopping || pending.size() >= 256)
    {
        ++dropped;
        return;
    }
    pending.push_back(std::move(packet));
    lock.unlock();
    ready.notify_one();
}

void ProfileLogWriter::Shutdown()
{
    if (!worker.joinable())
    {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopping = true;
    }
    ready.notify_one();
    worker.join();
}

void ProfileLogWriter::Run(std::wstring prefix, std::string header)
{
    std::ofstream csv, events, summary;
    unsigned part = 0;
    std::uint64_t bytes = 0;
    bool files = !prefix.empty(), reported = false;
    const auto fail = [&]()
    {
        files = false;
        if (!reported)
        {
            std::cerr << u8"[성능] 파일 기록 실패. 콘솔 집계는 계속합니다.\n";
            reported = true;
        }
    };
    const auto openFrames = [&]()
    {
        if (csv.is_open())
        {
            csv.close();
        }
        csv.clear();
        csv.open((prefix + L"_frames_" + std::to_wstring(part++) + L".csv").c_str(), std::ios::binary);
        csv << header;
        bytes = header.size();
        if (!csv)
        {
            fail();
        }
    };
    if (files)
    {
        openFrames();
        events.open((prefix + L"_cache.csv").c_str(), std::ios::binary);
        summary.open((prefix + L"_summary.log").c_str(), std::ios::binary);
        events << "frame,session_s,asset,event\n";
        if (!events || !summary)
        {
            fail();
        }
    }
    for (;;)
    {
        std::deque<Packet> batch;
        {
            std::unique_lock<std::mutex> lock(mutex);
            ready.wait(lock,
                       [&]()
                       {
                           return stopping || !pending.empty();
                       });
            if (pending.empty() && stopping)
            {
                break;
            }
            batch.swap(pending);
        }
        for (const auto& packet : batch)
        {
            if (files)
            {
                if (bytes + packet.frame.size() > 64ull * 1024 * 1024)
                {
                    openFrames();
                }
                if (files)
                {
                    csv << packet.frame;
                    bytes += packet.frame.size();
                    events << packet.events;
                    summary << packet.summary;
                    if (packet.flush)
                    {
                        csv.flush();
                        events.flush();
                        summary.flush();
                    }
                    if (!csv || !events || !summary)
                    {
                        fail();
                    }
                }
            }
            // Console Quick Edit or output backpressure can block this worker, not rendering.
            if (!packet.summary.empty())
            {
                std::cout << packet.summary << std::flush;
            }
        }
    }
    if (files)
    {
        summary << "log_packets_dropped_total=" << dropped.load() << '\n';
        csv.flush();
        events.flush();
        summary.flush();
        if (!csv || !events || !summary)
        {
            fail();
        }
    }
}
