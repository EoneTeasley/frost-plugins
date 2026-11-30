// THE PEDAL TESTS' SHARED HELPERS (FrostSuite/SUITE.md rule 1). Test tools only, never a plugin's audio path.
// Before 2026-11-22 every tool had its own LockIn (ce2, ds1, octavia, fuzzface, wah, ts) and two had their own csolve
// (ds1, ce2). New tools include this file; the old copies move onto it as each pedal's owner next touches its test.
#pragma once
#include <cmath>
#include <complex>
#include <utility>
#include <vector>

namespace testkit {

using cd = std::complex<double>;

// a lock-in amplifier: feed it v at phase ph of a test sine (optionally weighted by a window); val() is the response
// as a complex number (sin -> 1), so out.val() / in.val() is the transfer function with its phase. With every weight
// 1 it is exactly the old per-tool LockIn (w counts samples).
struct LockIn {
    double s = 0, co = 0, w = 0;
    void add(double v, double ph, double win = 1) { s += win * v * std::sin(ph); co += win * v * std::cos(ph); w += win; }
    cd val() const { return cd(2 * s / w, 2 * co / w); }
};

// solve A x = b (complex, dense, partial pivoting); for small nodal-analysis systems written by hand in a test
inline std::vector<cd> csolve(std::vector<std::vector<cd>> A, std::vector<cd> b) {
    int n = (int)b.size();
    for (int i = 0; i < n; i++) {
        int p = i; for (int r = i + 1; r < n; r++) if (std::abs(A[r][i]) > std::abs(A[p][i])) p = r;
        std::swap(A[i], A[p]); std::swap(b[i], b[p]);
        for (int r = i + 1; r < n; r++) { cd f = A[r][i] / A[i][i]; for (int c = i; c < n; c++) A[r][c] -= f * A[i][c]; b[r] -= f * b[i]; }
    }
    std::vector<cd> x(n);
    for (int i = n - 1; i >= 0; i--) { cd s = b[i]; for (int c = i + 1; c < n; c++) s -= A[i][c] * x[c]; x[i] = s / A[i][i]; }
    return x;
}

}  // namespace testkit
