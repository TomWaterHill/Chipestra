// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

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

    explicit PlaybackPump(RenderBlockFn renderBlock, FaultLogFn faultLog = {});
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

private:
    void Run();
    void OnRenderException(const char* what);

    RenderBlockFn render_block_;
    FaultLogFn fault_log_;
    PlaybackFaultInfo fault_;                                   // guarded by mutex_
    bool logged_any_ = false;                                   // pump thread only
    std::chrono::steady_clock::time_point last_log_{};          // pump thread only
    std::thread thread_;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool running_ = false;
    bool paused_ = false;
    bool stop_requested_ = false;
};
