// Minimal in-place radix-2 complex FFT (power-of-two sizes only).
// Used for designing minimum-phase FIR filters off the audio path.
#pragma once
#include <cmath>
#include <complex>
#include <vector>

namespace vk {

class FFT {
public:
    using cpx = std::complex<double>;

    void init(int n) {
        n_ = n;
        bits_ = 0;
        while ((1 << bits_) < n) ++bits_;
        rev_.resize(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            int r = 0;
            for (int b = 0; b < bits_; ++b)
                if (i & (1 << b)) r |= 1 << (bits_ - 1 - b);
            rev_[static_cast<size_t>(i)] = r;
        }
        tw_.resize(static_cast<size_t>(n / 2));
        for (int i = 0; i < n / 2; ++i)
            tw_[static_cast<size_t>(i)] = std::polar(1.0, -2.0 * M_PI * i / n);
    }

    int size() const { return n_; }

    // inverse == true computes the unscaled inverse transform.
    void transform(cpx* a, bool inverse) const {
        for (int i = 0; i < n_; ++i)
            { const int r = rev_[static_cast<size_t>(i)]; if (i < r) std::swap(a[i], a[r]); }
        for (int len = 2; len <= n_; len <<= 1) {
            const int half = len >> 1;
            const int step = n_ / len;
            for (int i = 0; i < n_; i += len) {
                for (int j = 0; j < half; ++j) {
                    cpx w = tw_[static_cast<size_t>(j * step)];
                    if (inverse) w = std::conj(w);
                    const cpx u = a[i + j];
                    const cpx v = a[i + j + half] * w;
                    a[i + j] = u + v;
                    a[i + j + half] = u - v;
                }
            }
        }
    }

private:
    int n_ = 0, bits_ = 0;
    std::vector<int> rev_;
    std::vector<cpx> tw_;
};

} // namespace vk
