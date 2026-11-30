// The reverb's room as a zero-latency convolver: one signal in, a stereo room out, like the browser's ConvolverNode
// the booth uses (a mono input against a two-channel impulse). The first 256 taps are worked out directly, sample by
// sample (vDSP_conv), so nothing is late; the rest of the room in 256-tap pieces through FFTs (uniform partitioned
// overlap-save), each piece's output landing a block or more after the input that made it, so it is always ready in
// time. No allocation once made. Made on a helper thread, run on the audio thread.
#pragma once
#include <Accelerate/Accelerate.h>
#include <vector>
#include <cstring>
#include <cmath>

namespace boothfx {

class Convolver {
public:
    static constexpr int B = 256, LOG2N = 9, N = 2 * B;      // block, FFT size 2B

    // ir[ch] holds the room for each side, `len` taps each
    Convolver(const float *irL, const float *irR, size_t len) {
        fft = vDSP_create_fftsetup(LOG2N, FFT_RADIX2);
        P = std::max<size_t>(1, (len + B - 1) / B);
        head[0].assign(B, 0.0f); head[1].assign(B, 0.0f);
        const float *ir[2] = {irL, irR};
        for (int c = 0; c < 2; c++) for (size_t i = 0; i < (size_t)B && i < len; i++) head[c][i] = ir[c][i];
        // the pieces after the first, each as a spectrum (scaled so forward x forward x inverse is a plain convolution)
        size_t tail = P > 1 ? P - 1 : 0;
        for (int c = 0; c < 2; c++) { hRe[c].assign(tail * B, 0.0f); hIm[c].assign(tail * B, 0.0f); }
        std::vector<float> pad(N);
        const float scale = 1.0f / (4.0f * N);
        for (size_t k = 1; k < P; k++) for (int c = 0; c < 2; c++) {
            std::fill(pad.begin(), pad.end(), 0.0f);
            size_t from = k * B, n = std::min<size_t>(B, len - std::min(len, from));
            for (size_t i = 0; i < n; i++) pad[i] = ir[c][from + i] * scale;
            DSPSplitComplex s{&hRe[c][(k - 1) * B], &hIm[c][(k - 1) * B]};
            vDSP_ctoz(reinterpret_cast<const DSPComplex *>(pad.data()), 2, &s, 1, B);
            vDSP_fft_zrip(fft, &s, 1, LOG2N, FFT_FORWARD);
        }
        xRe.assign(std::max<size_t>(1, tail) * B, 0.0f); xIm.assign(std::max<size_t>(1, tail) * B, 0.0f);
        line.assign(2 * B - 1, 0.0f); prev.assign(B, 0.0f);
        for (int c = 0; c < 2; c++) { revHead[c].assign(B, 0.0f); for (int i = 0; i < B; i++) revHead[c][i] = head[c][B - 1 - i]; tailOut[c].assign(B, 0.0f); }
        accRe.assign(B, 0.0f); accIm.assign(B, 0.0f); win.assign(N, 0.0f); tmp.assign(N, 0.0f); dir.assign(B, 0.0f);
    }
    ~Convolver() { if (fft) vDSP_destroy_fftsetup(fft); }
    Convolver(const Convolver &) = delete;

    // n samples of one signal in, the room's two sides added into outL/outR scaled by gL/gR... (gain g)
    void process(const float *in, float *outL, float *outR, size_t n, float g) {
        size_t done = 0;
        while (done < n) {
            size_t c = std::min<size_t>(n - done, (size_t)(B - pos));
            std::memcpy(&line[B - 1 + pos], in + done, c * sizeof(float));
            for (int ch = 0; ch < 2; ch++) {
                // the first 256 taps, directly: out[p] = sum h[m] x[p-m] (vDSP_conv correlates, so the filter runs backwards)
                vDSP_conv(&line[pos], 1, &head[ch][B - 1], -1, dir.data(), 1, c, B);
                float *o = ch ? outR : outL;
                for (size_t i = 0; i < c; i++) o[done + i] += g * (dir[i] + tailOut[ch][pos + i]);
            }
            pos += (int)c; done += c;
            if (pos == B) { block(); pos = 0; }
        }
    }
    void clear() {
        std::fill(line.begin(), line.end(), 0.0f); std::fill(prev.begin(), prev.end(), 0.0f);
        std::fill(xRe.begin(), xRe.end(), 0.0f); std::fill(xIm.begin(), xIm.end(), 0.0f);
        for (int c = 0; c < 2; c++) std::fill(tailOut[c].begin(), tailOut[c].end(), 0.0f);
        pos = 0; ring = 0;
    }
    size_t pieces() const { return P; }

private:
    // a block of input is complete: its spectrum goes in the history, and the rest of the room's answer for the NEXT
    // block is summed from every earlier block against its piece of the room
    void block() {
        const float *cur = &line[B - 1];
        if (P > 1) {
            std::memcpy(win.data(), prev.data(), B * sizeof(float));
            std::memcpy(win.data() + B, cur, B * sizeof(float));
            size_t tail = P - 1;
            DSPSplitComplex x{&xRe[ring * B], &xIm[ring * B]};
            vDSP_ctoz(reinterpret_cast<const DSPComplex *>(win.data()), 2, &x, 1, B);
            vDSP_fft_zrip(fft, &x, 1, LOG2N, FFT_FORWARD);
            for (int ch = 0; ch < 2; ch++) {
                std::fill(accRe.begin(), accRe.end(), 0.0f); std::fill(accIm.begin(), accIm.end(), 0.0f);
                float dc = 0, ny = 0;
                DSPSplitComplex a{accRe.data() + 1, accIm.data() + 1};
                for (size_t k = 1; k <= tail; k++) {                 // piece k against the block k-1 blocks before this one
                    size_t r = (ring + tail - (k - 1)) % tail;
                    DSPSplitComplex xs{&xRe[r * B + 1], &xIm[r * B + 1]};
                    DSPSplitComplex hs{&hRe[ch][(k - 1) * B + 1], &hIm[ch][(k - 1) * B + 1]};
                    vDSP_zvma(&xs, 1, &hs, 1, &a, 1, &a, 1, B - 1);
                    dc += xRe[r * B] * hRe[ch][(k - 1) * B];      // (the packed first bin: DC and Nyquist, both real)
                    ny += xIm[r * B] * hIm[ch][(k - 1) * B];
                }
                accRe[0] = dc; accIm[0] = ny;
                DSPSplitComplex acc{accRe.data(), accIm.data()};
                vDSP_fft_zrip(fft, &acc, 1, LOG2N, FFT_INVERSE);
                vDSP_ztoc(&acc, 1, reinterpret_cast<DSPComplex *>(tmp.data()), 2, B);
                std::memcpy(tailOut[ch].data(), tmp.data() + B, B * sizeof(float));   // overlap-save: the second half
            }
            ring = (ring + 1) % tail;
        }
        std::memcpy(prev.data(), cur, B * sizeof(float));
        std::memmove(line.data(), line.data() + B, (B - 1) * sizeof(float));
    }

    FFTSetup fft = nullptr;
    size_t P = 1, ring = 0; int pos = 0;
    std::vector<float> head[2], revHead[2], hRe[2], hIm[2], tailOut[2];
    std::vector<float> xRe, xIm, line, prev, accRe, accIm, win, tmp, dir;
};

} // namespace boothfx
