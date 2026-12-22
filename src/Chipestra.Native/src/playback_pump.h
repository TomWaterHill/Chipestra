// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

// What the pump knows about exceptions thrown by its render callback.
struct PlaybackFaultInfo {
    bool Faulted = false;                // the pump gave up rendering (kFaultThreshold exceptions in a row)
    std::uint64_t ExceptionCount = 0;    // exceptions since Start()
    std::uint32_t ConsecutiveCount = 0;  // exceptions since the last block that rendered
    std::string LastMessage;             // what() of the latest exception (at most 255 bytes)
};

// PlaybackPump - the one thread that touches a Machine's mutable state and an
// IAudioOutput once playback has started. Runs a loop of "render one Mixer
// block, submit it" via the caller-supplied `RenderBlockFn`, so the pump itself
// knows nothing about Machine/Mixer/IAudioOutput and only handles
// running/pausing/stopping the loop.
//
// This is the only extra thread added for audio: WasapiSharedOutput drains its
// queue synchronously inside SubmitStereo(), called from this same thread.
class PlaybackPump {
public:
    using RenderBlockFn = std::function<void()>;
    // Receives one line of text for the log (called from the pump thread, never under the pump's lock).
    using FaultLogFn = std::function<void(const std::string&)>;

    // Consecutive exceptions after which the pump stops rendering and reports a fault.
    static constexpr std::uint32_t kFaultThreshold = 3;

    // `lead`: how far ahead of real time the pump keeps its output. The first blocks are rendered at once and the
    // schedule then runs `lead` early, so a stall of up to about `lead` (plus the catch-up allowance) does not empty the
    // audio endpoint. It adds the same amount of latency. Zero keeps the pump exactly in step with real time.
    explicit PlaybackPump(RenderBlockFn renderBlock, FaultLogFn faultLog = {},
                          std::chrono::milliseconds lead = std::chrono::milliseconds(0));
    ~PlaybackPump();

    PlaybackPump(const PlaybackPump&) = delete;
    PlaybackPump& operator=(const PlaybackPump&) = delete;

    // Starts the worker thread, which immediately begins looping
    // (calling renderBlock() repeatedly, pacing itself to roughly one
    // Mixer block's wall-clock duration per iteration) until Pause()/Stop().
    // No-op if already running.
    void Start();

    // Pauses the loop: the worker thread stays alive but stops calling
    // renderBlock() until Resume(). No-op if not running or already paused.
    // Waits for a block that is being rendered, so on return the worker is idle and the
    // caller may touch what renderBlock() uses (until Resume()).
    void Pause();

    // Resumes a paused loop. No-op if not running or not paused.
    void Resume();

    // Stops the loop and joins the worker thread. Safe to call from any
    // state, including before Start() or after an earlier Stop() (no-op
    // both times).
    void Stop();

    bool IsRunning() const;
    bool IsPaused() const;

    // The exception record. Safe to call from any thread.
    PlaybackFaultInfo Fault() const;

    // Blocks of audio the pump gave up because it fell more than the catch-up allowance behind real time (each is an
    // audible gap), and the number of such events. Safe to call from any thread.
    std::uint64_t DroppedBlockCount() const { return dropped_blocks_.load(std::memory_order_relaxed); }
    std::uint64_t DropEventCount() const { return drop_events_.load(std::memory_order_relaxed); }

private:
    void Run();
    void OnRenderException(const char* what);

    RenderBlockFn render_block_;
    FaultLogFn fault_log_;
    std::chrono::nanoseconds lead_{0};
    PlaybackFaultInfo fault_;                                   // guarded by mutex_
    bool logged_any_ = false;                                   // pump thread only
    std::chrono::steady_clock::time_point last_log_{};          // pump thread only
    std::thread thread_;
    std::atomic<std::uint64_t> dropped_blocks_{0};
    std::atomic<std::uint64_t> drop_events_{0};

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool running_ = false;
    bool paused_ = false;
    bool stop_requested_ = false;
    bool rendering_ = false;  // a block is being rendered (set by the worker, under mutex_)
};
