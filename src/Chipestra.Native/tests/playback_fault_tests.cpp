// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#include "playback_fault_tests.h"

#include "playback_pump.h"
#include "test_machine.h"
#include "test_support.h"
#include "chipestra_abi.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <fstream>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {

template <typename Predicate>
bool WaitUntil(Predicate predicate, int timeoutMs) {
    for (int waited = 0; waited <= timeoutMs; waited += 2) {
        if (predicate()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

std::uint64_t SubmittedFrames(ChipestraHandle handle) {
    ChipestraAudioOutputDiagnostics diagnostics{};
    return chipestra_get_audio_output_diagnostics(handle, &diagnostics) == CHIPESTRA_OK ? diagnostics.submitted_frame_count : 0;
}

}  // namespace

void PlaybackPumpStopsRenderingAfterThreeExceptionsInARow() {
    std::printf("PlaybackPumpStopsRenderingAfterThreeExceptionsInARow\n");

    // Always throws: faulted after exactly three attempts, and nothing more is rendered.
    {
        std::atomic<int> renders{0};
        std::mutex logMutex;
        std::vector<std::string> log;
        PlaybackPump pump(
            [&] {
                ++renders;
                throw std::runtime_error("boom");
            },
            [&](const std::string& line) {
                std::lock_guard<std::mutex> lock(logMutex);
                log.push_back(line);
            });
        pump.Start();
        Check(WaitUntil([&] { return pump.Fault().Faulted; }, 2000), "an always-throwing render becomes a fault");
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const PlaybackFaultInfo info = pump.Fault();
        Check(renders.load() == 3, "the pump rendered exactly three times, then stopped");
        Check(info.ExceptionCount == 3 && info.ConsecutiveCount == 3, "the record counts three exceptions in a row");
        Check(info.LastMessage == "boom", "the record keeps the message of the exception");
        Check(pump.IsRunning(), "the thread is still there (waiting to be stopped)");
        pump.Stop();
        std::lock_guard<std::mutex> lock(logMutex);
        Check(log.size() == 2, "the log has the first exception and the fault, nothing else");
        Check(log.size() == 2 && log[0].find("boom") != std::string::npos && log[1].find("stopped") != std::string::npos,
              "the log lines say what happened");
    }

    // Two exceptions, then a block that renders: never a fault, the pump keeps going.
    {
        std::atomic<int> renders{0};
        PlaybackPump pump([&] {
            const int n = ++renders;
            if (n % 3 != 0) throw std::runtime_error("sometimes");
        });
        pump.Start();
        Check(WaitUntil([&] { return renders.load() >= 60; }, 4000), "a pump with an exception every block but each third keeps rendering");
        const PlaybackFaultInfo info = pump.Fault();
        Check(!info.Faulted, "two exceptions in a row are not a fault");
        Check(info.ExceptionCount >= 30, "the exceptions are still counted");
        pump.Stop();
    }

    // A long run of exceptions logs at most one line per second after the first (here it faults at once, so two lines).
    {
        std::mutex logMutex;
        std::vector<std::string> log;
        PlaybackPump pump([] { throw std::runtime_error("x"); }, [&](const std::string& line) {
            std::lock_guard<std::mutex> lock(logMutex);
            log.push_back(line);
        });
        pump.Start();
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        pump.Stop();
        std::lock_guard<std::mutex> lock(logMutex);
        Check(log.size() <= 2, "no flood of log lines");
    }
}

void PlaybackFaultIsReportedThroughTheCAbi() {
    std::printf("PlaybackFaultIsReportedThroughTheCAbi\n");

    const std::filesystem::path logDir = std::filesystem::temp_directory_path() / "chipestra_playback_fault_test";
    std::error_code ec;
    std::filesystem::create_directories(logDir, ec);
    const std::filesystem::path logFile = logDir / "native.log";
    // a leftover file of an earlier run is moved aside, not deleted
    if (std::filesystem::exists(logFile, ec)) {
        std::filesystem::rename(logFile, logDir / ("native-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".log"), ec);
    }
#if defined(_MSC_VER)
    _putenv_s("CHIPESTRA_LOG_DIR", logDir.string().c_str());
#endif

    ChipestraHandle handle = nullptr;
    chipestra_create_instance(&handle);
    Check(chipestra_load_machine(handle, "TEST_MACHINE", "STANDARD", nullptr, 0) == CHIPESTRA_OK, "the test machine loads");
    chipestra_select_null_output(handle);
    chipestra_start_audio_output(handle);

    ChipestraPlaybackFault fault{};
    Check(chipestra_get_playback_fault(handle, &fault) == CHIPESTRA_OK && fault.faulted == 0 && fault.exception_count == 0,
          "before playback: no thread, an empty record");
    Check(chipestra_get_playback_fault(nullptr, &fault) == CHIPESTRA_E_INVALID_ARGUMENT, "a null handle is refused");
    Check(chipestra_get_playback_fault(handle, nullptr) == CHIPESTRA_E_INVALID_ARGUMENT, "a null output is refused");

    TestMachine::SetRenderFailureAfterBlocksForTest(40);
    chipestra_start_playback(handle);
    const bool faulted = WaitUntil(
        [&] { return chipestra_get_playback_fault(handle, &fault) == CHIPESTRA_OK && fault.faulted == 1; }, 3000);
    Check(faulted, "the fault is reported within three seconds");
    Check(fault.consecutive_count >= 3 && fault.exception_count >= 3, "the counts are in the record");
    Check(std::string(fault.last_message) == "synthetic render failure", "the message of the exception is in the record");

    const std::uint64_t frames = SubmittedFrames(handle);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    Check(SubmittedFrames(handle) == frames, "no audio is submitted after the fault");

    {
        std::ifstream in(logFile);
        std::stringstream text;
        text << in.rdbuf();
        const std::string content = text.str();
        Check(content.find("synthetic render failure") != std::string::npos && content.find("playback stopped") != std::string::npos,
              "the log file has the exception and the fault");
    }

    chipestra_stop_playback(handle);
    Check(chipestra_get_playback_fault(handle, &fault) == CHIPESTRA_OK && fault.faulted == 0 && fault.exception_count == 0,
          "stopping clears the record");

    TestMachine::SetRenderFailureAfterBlocksForTest(-1);
    chipestra_start_playback(handle);
    const std::uint64_t before = SubmittedFrames(handle);
    Check(WaitUntil([&] { return SubmittedFrames(handle) > before + 2560; }, 3000), "after the cause is gone, playback starts again and submits audio");
    Check(chipestra_get_playback_fault(handle, &fault) == CHIPESTRA_OK && fault.faulted == 0, "and there is no fault");
    chipestra_stop_playback(handle);
    chipestra_stop_audio_output(handle);
    chipestra_unload_machine(handle);
    chipestra_destroy_instance(handle);
#if defined(_MSC_VER)
    _putenv_s("CHIPESTRA_LOG_DIR", "");
#endif
}

void PlaybackPumpWithALeadRendersAheadOfRealTime() {
    std::printf("PlaybackPumpWithALeadRendersAheadOfRealTime\n");

    // A block is 1.333 ms of audio: after 12 ms an in-step pump has made about 9 blocks, a pump with a 40 ms lead 30 or more.
    auto blocksAfter = [](std::chrono::milliseconds lead) {
        std::atomic<int> renders{0};
        PlaybackPump pump([&] { ++renders; }, {}, lead);
        pump.Start();
        std::this_thread::sleep_for(std::chrono::milliseconds(12));
        const int made = renders.load();
        pump.Stop();
        return made;
    };
    const int inStep = blocksAfter(std::chrono::milliseconds(0));
    const int ahead = blocksAfter(std::chrono::milliseconds(40));
    Check(ahead >= 28, "a pump with a 40 ms lead has rendered the lead at once");
    Check(ahead > inStep + 15, "a pump without a lead renders in step with real time");
}

void PlaybackPumpPauseWaitsForTheBlockInProgress() {
    std::printf("PlaybackPumpPauseWaitsForTheBlockInProgress\n");

    std::promise<void> entered;
    std::promise<void> release;
    std::shared_future<void> releaseSignal = release.get_future().share();
    std::atomic<int> renders{0};
    std::atomic<bool> first{true};
    PlaybackPump pump([&] {
        ++renders;
        if (first.exchange(false)) {
            entered.set_value();
            releaseSignal.wait();   // the first block takes as long as the test wants
        }
    });
    pump.Start();
    entered.get_future().wait();

    std::promise<void> pauseReturned;
    std::future<void> pauseDone = pauseReturned.get_future();
    std::thread pauser([&] {
        pump.Pause();
        pauseReturned.set_value();
    });
    Check(pauseDone.wait_for(std::chrono::milliseconds(100)) == std::future_status::timeout,
          "Pause does not return while a block is being rendered");
    release.set_value();
    Check(pauseDone.wait_for(std::chrono::seconds(10)) == std::future_status::ready,
          "Pause returns once that block is finished");
    pauser.join();

    // Idle now: nothing renders until Resume, and Resume starts rendering again.
    const int atPause = renders.load();
    std::promise<void> never;
    never.get_future().wait_for(std::chrono::milliseconds(30));
    Check(renders.load() == atPause, "no block is rendered while the pump is paused");
    pump.Resume();
    bool resumed = false;
    for (int waited = 0; waited < 2000 && !resumed; waited += 2) {
        resumed = renders.load() > atPause;
        if (!resumed) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    Check(resumed, "the pump renders again after Resume");
    pump.Stop();
}
