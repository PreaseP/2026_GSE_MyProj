#include "stdafx.h"
#include "FrameProfiler.h"
#include "Renderer.h"
#include "PrototypeWorld.h"
#include "RuntimeFiles.h"
#include <Windows.h>
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <locale>
#include <fstream>
#include <utility>

void FrameProfiler::Initialize(const Renderer& renderer)
{
    sessionStart = Clock::now();
    frameId = 0;
    const auto directory = RuntimeFiles::Directory(L"PerformanceLogs");
    if (directory.empty())
    {
        std::cerr << u8"[성능] 로그 폴더를 만들 수 없어 콘솔 집계만 사용합니다.\n";
        writer.Start({}, {});
        Reset();
        return;
    }
    SYSTEMTIME time = {};
    GetLocalTime(&time);
    std::wostringstream name;
    name << std::setfill(L'0') << time.wYear << std::setw(2) << time.wMonth << std::setw(2) << time.wDay
         << L"_" << std::setw(2) << time.wHour << std::setw(2) << time.wMinute << std::setw(2) << time.wSecond
         << L"_" << std::setw(3) << time.wMilliseconds << L"_" << GetCurrentProcessId();
    prefix = directory + name.str();
    const std::string header =
        "frame,epoch,session_s,frame_ms,update_ms,collect_ms,flush_ms,post_ms,hud_ms,swap_ms,draw_total,draw_"
        "static,draw_dynamic,draw_post,hud_glCallList,static_instances,dynamic_instances,upload_bytes,upload_"
        "calls,static_batch_rebuilds,chunk_hits,chunk_builds,model_submissions,model_hits,model_builds,disk_"
        "hits,disk_misses,disk_invalid,disk_writes,disk_errors,primitive_submissions,cpu_cache_payload_bytes,"
        "actors,chunks,width,height,zoom,camera_x,camera_y,world_seed,paused,post,bloom,edge_blur,vignette,"
        "exposure,geometry_build_ms,disk_read_ms,disk_write_ms,static_batch_ms,nav_ms,nav_nodes,nav_started,"
        "nav_published,nav_pending,collision_index_ms,log_dropped_total\n";
    std::ofstream metadata((prefix + L"_session.txt").c_str(), std::ios::binary);
    const auto glText = [](GLenum value)
    {
        const auto result = glGetString(value);
        return result ? reinterpret_cast<const char*>(result) : "unknown";
    };
    metadata << "configuration="
#ifdef _DEBUG
             << "Debug"
#else
             << "Release"
#endif
             << "\narchitecture_bits=" << sizeof(void*) * 8 << "\n";
    metadata
        << "schema=3\nimplementation=timesliced-navigation-async-logs-v1\n"
        << "build=" << __DATE__ << " " << __TIME__ << "\ncompiler_msvc=" << _MSC_VER
        << "\nvendor=" << glText(GL_VENDOR) << "\nrenderer=" << glText(GL_RENDERER)
        << "\nopengl=" << glText(GL_VERSION) << "\ninitial_resolution=" << renderer.Width() << "x"
        << renderer.Height() << "\ncache_directory=" << RuntimeFiles::Utf8(renderer.CacheDirectory())
        << "\nwindow_backend=GLFW 3.4 Win32\ntimer_request_ms=16\nrequested_swap_interval=0"
        << "\ntiming=CPU wall-clock; GPU execution NOT measured; swap may include "
           "synchronization"
        << "\ndraw_definition=actual glDrawArrays and glDrawArraysInstanced calls; HUD glCallList separate"
        << "\nfile_policy=background writer; queue 256 packets; overflow drops logs; flush about once per "
           "second; CSV rotates at 64 MiB; no "
           "automatic deletion"
        << "\nunits=milliseconds, bytes, counts; CSV decimals use classic locale\n";
    metadata.flush();
    if (!metadata)
    {
        std::cerr << u8"[성능] 실행 환경 파일을 기록하지 못했습니다.\n";
    }
    writer.Start(prefix, header);
    std::cout << u8"[성능] 파일 경로: " << RuntimeFiles::Utf8(prefix)
              << u8"_* (프레임 CSV / 캐시 이벤트 / 요약 / 실행 환경)\n";
    sessionStart = Clock::now();
    Reset();
}

void FrameProfiler::Reset()
{
    started = previousFrame = Clock::now();
    frames = totalDrawCalls = minDrawCalls = maxDrawCalls = 0;
    updateMs = maxFrameMs = sumUpdateMs = sumRenderMs = sumSwapMs = 0;
    windowUploads = windowBuilds = windowDiskHits = windowDiskErrors = 0;
    ++epoch;
}

void FrameProfiler::AddUpdateTime(double milliseconds)
{
    updateMs += milliseconds;
}

void FrameProfiler::FlushFiles()
{
    ProfileLogWriter::Packet packet;
    packet.flush = true;
    writer.Enqueue(std::move(packet));
}

void FrameProfiler::Shutdown()
{
    writer.Shutdown();
}

void FrameProfiler::EndFrame(const Renderer& renderer, const FrameTiming& t, const PrototypeWorld& world,
                             std::uint64_t hudCalls, bool paused)
{
    const auto now = Clock::now();
    const double interval = std::chrono::duration<double, std::milli>(now - previousFrame).count();
    const double session = std::chrono::duration<double>(now - sessionStart).count();
    previousFrame = now;
    ++frameId;
    const auto& m = renderer.Metrics();
    const auto calls = renderer.DrawCallCount();
    minDrawCalls = frames == 0 ? calls : (std::min)(minDrawCalls, calls);
    maxDrawCalls = (std::max)(maxDrawCalls, calls);
    totalDrawCalls += calls;
    maxFrameMs = (std::max)(maxFrameMs, interval);
    sumUpdateMs += updateMs;
    sumRenderMs += t.collectMs + t.flushMs + t.postMs + t.hudMs;
    sumSwapMs += t.swapMs;
    windowUploads += m.uploadBytes;
    windowBuilds += m.modelBuilds + m.chunkBuilds;
    windowDiskHits += m.diskHits;
    windowDiskErrors += m.diskErrors + m.diskInvalid;
    ++frames;
    ProfileLogWriter::Packet packet;
    {
        std::ostringstream row;
        row.imbue(std::locale::classic());
        row << std::fixed << std::setprecision(4) << frameId << ',' << epoch << ',' << session << ','
            << interval << ',' << updateMs << ',' << t.collectMs << ',' << t.flushMs << ',' << t.postMs << ','
            << t.hudMs << ',' << t.swapMs << ',' << calls << ',' << m.staticDraws << ',' << m.dynamicDraws
            << ',' << m.postDraws << ',' << hudCalls << ',' << m.staticInstances << ',' << m.dynamicInstances
            << ',' << m.uploadBytes << ',' << m.uploadCalls << ',' << m.batchRebuilds << ',' << m.chunkHits
            << ',' << m.chunkBuilds << ',' << m.modelSubmissions << ',' << m.modelHits << ',' << m.modelBuilds
            << ',' << m.diskHits << ',' << m.diskMisses << ',' << m.diskInvalid << ',' << m.diskWrites << ','
            << m.diskErrors << ',' << m.primitiveSubmissions << ',' << m.cacheBytes << ','
            << world.Scene().Count() << ',' << world.ActiveChunks() << ',' << renderer.Width() << ','
            << renderer.Height() << ',' << world.Scale() << ',' << world.CameraX() << ',' << world.CameraY()
            << ',' << world.Seed() << ',' << paused << ',' << renderer.PostProcessingActive() << ','
            << renderer.BloomEnabled() << ',' << renderer.EdgeBlurEnabled() << ','
            << renderer.VignetteEnabled() << ',' << renderer.Exposure() << ',' << m.geometryBuildMs << ','
            << m.diskReadMs << ',' << m.diskWriteMs << ',' << m.staticBatchMs << ','
            << (updateMs > 0 ? world.Navigation().Metrics().milliseconds : 0) << ','
            << (updateMs > 0 ? world.Navigation().Metrics().nodes : 0) << ','
            << (updateMs > 0 && world.Navigation().Metrics().started) << ','
            << (updateMs > 0 && world.Navigation().Metrics().published) << ','
            << world.Navigation().Metrics().pending << ',' << (updateMs > 0 ? world.CollisionIndexMs() : 0)
            << ',' << writer.Dropped() << '\n';
        packet.frame = row.str();
        std::ostringstream eventRows;
        eventRows.imbue(std::locale::classic());
        for (const auto& event : m.events)
        {
            eventRows << frameId << ',' << std::fixed << std::setprecision(4) << session << ',' << event.asset
                      << ',' << event.action << '\n';
        }
        packet.events = eventRows.str();
    }
    updateMs = 0;
    const double elapsed = std::chrono::duration<double>(now - started).count();
    if (elapsed < 1.0)
    {
        writer.Enqueue(std::move(packet));
        return;
    }
    std::ostringstream line;
    line << std::fixed << std::setprecision(1) << u8"[성능] FPS: " << frames / elapsed
         << u8" | 프레임 평균/최대 ms: " << elapsed * 1000 / frames << '/' << maxFrameMs
         << u8" | Draw 최근/평균/최소/최대: " << calls << '/' << static_cast<double>(totalDrawCalls) / frames
         << '/' << minDrawCalls << '/' << maxDrawCalls << u8" [정적 " << m.staticDraws << u8" 동적 "
         << m.dynamicDraws << u8" 후처리 " << m.postDraws << ']'
         << u8" | CPU 갱신/렌더제출/화면교체 평균 ms: " << sumUpdateMs / frames << '/' << sumRenderMs / frames
         << '/' << sumSwapMs / frames << u8" | 구간 업로드 KiB: " << windowUploads / 1024.0
         << u8" | 캐시 생성/파일적중/오류: " << windowBuilds << '/' << windowDiskHits << '/'
         << windowDiskErrors << u8" | 로그 누락 누계: " << writer.Dropped() << '\n';
    packet.summary = line.str();
    packet.flush = true;
    writer.Enqueue(std::move(packet));
    started = now;
    frames = totalDrawCalls = minDrawCalls = maxDrawCalls = 0;
    maxFrameMs = sumUpdateMs = sumRenderMs = sumSwapMs = 0;
    windowUploads = windowBuilds = windowDiskHits = windowDiskErrors = 0;
}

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
