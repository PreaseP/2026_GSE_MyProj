#include "stdafx.h"
#include "MonitoringPublisher.h"
#include <Windows.h>
#include <winhttp.h>
#include <utility>
#pragma comment(lib, "winhttp.lib")

MonitoringPublisher::~MonitoringPublisher()
{
    Stop();
}

void MonitoringPublisher::Start()
{
    if (!worker.joinable())
    {
        stopping = false;
        worker = std::thread(&MonitoringPublisher::Run, this);
    }
}

void MonitoringPublisher::Publish(std::string snapshot)
{
    std::unique_lock<std::mutex> lock(mutex, std::try_to_lock);
    if (!lock.owns_lock() || stopping)
    {
        return;
    }
    latest = std::move(snapshot);
    lock.unlock();
    ready.notify_one();
}

void MonitoringPublisher::Stop()
{
    if (!worker.joinable())
    {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex);
        stopping = true;
        latest.clear();
    }
    ready.notify_one();
    worker.join();
}

void MonitoringPublisher::Run()
{
    const auto session = WinHttpOpen(L"SimpleGameMonitor/1", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
    {
        return;
    }
    WinHttpSetTimeouts(session, 250, 250, 250, 250);
    const auto connection = WinHttpConnect(session, L"127.0.0.1", 8765, 0);
    for (;;)
    {
        std::string snapshot;
        {
            std::unique_lock<std::mutex> lock(mutex);
            ready.wait(lock,
                       [&]()
                       {
                           return stopping || !latest.empty();
                       });
            if (stopping)
            {
                break;
            }
            snapshot.swap(latest);
        }
        if (!connection)
        {
            continue;
        }
        const auto request = WinHttpOpenRequest(connection, L"POST", L"/api/snapshot", nullptr,
                                                WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0);
        if (request)
        {
            DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
            WinHttpSetOption(request, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
            const wchar_t* headers = L"Content-Type: application/json; charset=utf-8\r\n";
            if (WinHttpSendRequest(request, headers, static_cast<DWORD>(-1L), &snapshot[0],
                                   static_cast<DWORD>(snapshot.size()), static_cast<DWORD>(snapshot.size()),
                                   0))
            {
                WinHttpReceiveResponse(request, nullptr);
            }
            WinHttpCloseHandle(request);
        }
    }
    if (connection)
    {
        WinHttpCloseHandle(connection);
    }
    WinHttpCloseHandle(session);
}
