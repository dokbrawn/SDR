#pragma once

#include "backend.h"

enum Ted { TED_ZC = 0, TED_GARDNER = 1, TED_MM = 2 };

struct SyncOut {
    std::vector<cplx> s;
    std::vector<int> pos;
    std::vector<float> err, mu;
    int stuffed = 0;
};

#ifndef TIMING_GAP_MIN
#define TIMING_GAP_MIN(N) ((N) - 1)
#endif

struct TimingPLL {
    double counter = 0;
    double integ = 0;
    double mu = 0;
    bool trig = false;

    void run(const std::vector<cplx> &y, int i0, int i1, int N, int ted,
             double bloop, double zeta, double gd, int off, SyncOut &out_sync) {
        out_sync = SyncOut();
        i0 = std::max(0, i0);
        i1 = std::min((int)y.size(), i1);
        if (N < 2 || i0 >= i1) return;

        const float alpha = 0.5f;
        const double theta = bloop / (N * (zeta + 0.25 / zeta));
        const double denom = 1.0 + 2.0 * zeta * theta + theta * theta;
        const double kp = -4.0 * zeta * theta / (gd * N * denom);
        const double ki = -4.0 * theta * theta / (gd * N * denom);
        auto sign_f = [](float v) { return v < 0 ? -1.f : 1.f; };

        double power = 0.0;
        for (int i = i0; i < i1; i++) power += std::norm(y[i]);
        const float scale = power > 0 ? (float)std::sqrt((double)(i1 - i0) / power) : 1.f;

        const int hist_len = N + 1;
        std::vector<cplx> hist(hist_len, cplx(0, 0));
        int hist_idx = 0;

        cplx prev(0, 0);
        bool has_prev = false;
        const int gap_min = std::max(2, (int)TIMING_GAP_MIN(N));
        int since = N;

        counter = (off + 1.5) / N;
        integ = 0.0;
        mu = 0.0;
        trig = false;

        for (int n = i0; n < i1; n++) {
            auto sample_at = [&](int k) { return y[std::max(0, n - k)]; };
            const float m = (float)mu;
            const float m2 = m * m;
            cplx interp = (alpha * m2 - alpha * m) * sample_at(0)
                        + (-alpha * m2 + (1.f + alpha) * m) * sample_at(1)
                        + (-alpha * m2 - (1.f - alpha) * m + 1.f) * sample_at(2)
                        + (alpha * m2 - alpha * m) * sample_at(3);

            hist[hist_idx] = interp * scale;
            const int mid_idx = (hist_idx - N / 2 + hist_len) % hist_len;
            hist_idx = (hist_idx + 1) % hist_len;

            double err = 0.0;
            if (trig) {
                const cplx raw = interp;
                const cplx cur = interp * scale;
                if (since >= gap_min) {
                    const cplx mid = hist[mid_idx];
                    if (!has_prev) {
                        err = 0.0;
                    } else if (ted == TED_GARDNER) {
                        err = mid.real() * (prev.real() - cur.real())
                            + mid.imag() * (prev.imag() - cur.imag());
                    } else if (ted == TED_ZC) {
                        err = mid.real() * (sign_f(prev.real()) - sign_f(cur.real()))
                            + mid.imag() * (sign_f(prev.imag()) - sign_f(cur.imag()));
                    } else {
                        err = cur.real() * sign_f(prev.real()) - prev.real() * sign_f(cur.real())
                            + cur.imag() * sign_f(prev.imag()) - prev.imag() * sign_f(cur.imag());
                    }
                    prev = cur;
                    has_prev = true;
                } else {
                    out_sync.stuffed++;
                }
                since = 0;
                out_sync.s.push_back(raw);
                out_sync.pos.push_back(std::max(0, n - 2));
                out_sync.err.push_back((float)err);
                out_sync.mu.push_back((float)mu);
            }
            since++;

            const double prop = kp * err + integ;
            integ += ki * err;
            const double step = std::clamp(prop + 1.0 / N, 0.5 / N, 2.0 / N);
            trig = counter < step;
            if (trig) mu = counter / step;
            counter -= step;
            if (counter < 0.0) counter += 1.0;
        }
    }
};
