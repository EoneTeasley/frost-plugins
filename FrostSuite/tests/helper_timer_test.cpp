// kit/helper_timer.hpp: the chore runs about every N ms, stop() waits for a chore in flight, and nothing runs after it.
//   clang++ -std=c++17 -O2 tests/helper_timer_test.cpp -o /tmp/helper_timer_test && /tmp/helper_timer_test
#include "../kit/helper_timer.hpp"
#include <atomic>
#include <cstdio>
int main() {
    int bad = 0; auto check = [&](bool ok, const char *what, long v) { std::printf("  %s  %s (%ld)\n", ok ? "ok  " : "FAIL", what, v); bad += !ok; };
    { frost::HelperTimer t; std::atomic<int> n{0}; t.start(20, [&] { n++; }); std::this_thread::sleep_for(std::chrono::milliseconds(500)); t.stop(); int at = n;
      check(at >= 12 && at <= 26, "about 25 runs in half a second at 20 ms", at);
      std::this_thread::sleep_for(std::chrono::milliseconds(120)); check(n == at, "nothing runs after stop()", n - at); }
    { frost::HelperTimer t; std::atomic<bool> inside{false}, finished{false}; t.start(5, [&] { inside = true; std::this_thread::sleep_for(std::chrono::milliseconds(150)); finished = true; });
      while (!inside) std::this_thread::yield(); t.stop(); check(finished, "stop() waits for the chore in flight", finished); }
    { frost::HelperTimer t; std::atomic<int> n{0}; t.start(1000, [&] { n++; }); auto t0 = std::chrono::steady_clock::now(); t.stop();
      long ms = (long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); check(ms < 200 && n == 0, "stop() does not wait out the interval", ms); }
    { frost::HelperTimer t; t.stop(); check(!t.running(), "stop() before start() is harmless", 0); }
    std::printf("%s\n", bad ? "FAILED" : "all ok"); return bad;
}
