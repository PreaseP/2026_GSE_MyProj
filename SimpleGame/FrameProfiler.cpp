#include "stdafx.h"
#include "FrameProfiler.h"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>

void FrameProfiler::Reset()
{
    started = Clock::now();
    frames = totalDrawCalls = minDrawCalls = maxDrawCalls = 0;
}

void FrameProfiler::EndFrame(std::uint64_t drawCalls)
{
    minDrawCalls = frames == 0 ? drawCalls : (std::min)(minDrawCalls, drawCalls);
    maxDrawCalls = (std::max)(maxDrawCalls, drawCalls);
    totalDrawCalls += drawCalls;
    ++frames;

    const auto now = Clock::now();
    const double elapsed = std::chrono::duration<double>(now - started).count();
    if (elapsed < 1.0)
    {
        return;
    }

    // Sample every frame, but write only once per second to limit console overhead.
    std::ostringstream line;
    line << std::fixed << std::setprecision(1) << u8"[성능] FPS: " << frames / elapsed
         << u8" | 평균 프레임 간격: " << elapsed * 1000.0 / frames << u8" ms" << u8" | DrawCall/프레임: "
         << drawCalls << u8" (최근) / " << static_cast<double>(totalDrawCalls) / frames << u8" (평균) / "
         << minDrawCalls << u8" (최소) / " << maxDrawCalls << u8" (최대)\n";
    std::cout << line.str() << std::flush;

    // Keep console output time in the next interval rather than hiding its cost.
    started = now;
    frames = totalDrawCalls = minDrawCalls = maxDrawCalls = 0;
}
