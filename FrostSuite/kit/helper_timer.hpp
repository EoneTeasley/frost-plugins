#pragma once
// FROST SUITE: a plugin's chore off the audio thread, run every N ms on its own thread (building a reverb room once
// its knobs hold still, freeing what the audio thread is done with, telling the host a delay changed).
//   frost::HelperTimer helper;
//   helper.start(50, [this] { tick(); });     // in Initialize()
//   helper.stop();                            // in Cleanup(): returns only once a chore in flight has finished,
//                                             // so what the chore touches may be freed right after
// Never call start/stop from the audio thread. Added 2026-11-25 by the Frost Vocals session (the FrostSuite session
// was not listed); first user FrostVocals/au/VocalsAU.cpp. FrostBoothFX/au/BoothAU.cpp has its own dispatch timer
// from before this file: the legacy copy, to move here at its next build.
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace frost {

class HelperTimer {
public:
    HelperTimer() = default;
    HelperTimer(const HelperTimer &) = delete;
    HelperTimer &operator=(const HelperTimer &) = delete;
    ~HelperTimer() { stop(); }
    bool running() const { return worker.joinable(); }
    void start(int everyMs, std::function<void()> chore) {
        stop(); quit = false;
        worker = std::thread([this, everyMs, chore = std::move(chore)] {
            std::unique_lock<std::mutex> lock(m);
            while (!wake.wait_for(lock, std::chrono::milliseconds(everyMs), [this] { return quit; })) { lock.unlock(); chore(); lock.lock(); }
        });
    }
    void stop() {
        if (!worker.joinable()) return;
        { std::lock_guard<std::mutex> g(m); quit = true; }
        wake.notify_one(); worker.join();
    }

private:
    std::thread worker; std::mutex m; std::condition_variable wake; bool quit = false;
};

}  // namespace frost
