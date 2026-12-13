#pragma once

#include "backend.h"

struct CostasOut {
    std::vector<cplx> s;
    double freq_hz = 0, phase_deg = 0;
};

struct CostasPLL {
    void run(const std::vector<cplx> &in, double bloop, double zeta, CostasOut &out) {
        const double M = 1.0, K = 2.0;
        const double theta = bloop / (M * (zeta + 0.25 / zeta));
        const double denom = 1.0 + 2.0 * zeta * theta + theta * theta;
        const double gp = 4.0 * zeta * theta / (denom * M * K);
        const double gi = 4.0 * theta * theta / (denom * M * K);

        out.s.assign(in.size(), cplx(0, 0));
        double loop_freq = 0.0;
        double acc = 0.0;
        double phase = 0.0;
        double prev_phase = 0.0;
        double delta_sum = 0.0;
        int delta_count = 0;

        for (size_t k = 0; k < in.size(); k++) {
            const cplx y = in[k] * cplx((float)std::cos(phase), (float)std::sin(phase));
            out.s[k] = y;

            const double ped = (y.real() >= 0 ? 1.0 : -1.0) * y.imag()
                             - (y.imag() >= 0 ? 1.0 : -1.0) * y.real();
            loop_freq += gi * ped;
            acc += gp * ped + loop_freq;
            const double next_phase = -acc;

            if (k > 0) {
                double d = next_phase - prev_phase;
                while (d > M_PI) d -= 2.0 * M_PI;
                while (d < -M_PI) d += 2.0 * M_PI;
                delta_sum += d;
                delta_count++;
            }
            prev_phase = next_phase;
            phase = next_phase;
        }

        out.freq_hz = delta_count ? -(delta_sum / delta_count) / (2.0 * M_PI) * FS / SPS : 0.0;
        out.phase_deg = phase * 180.0 / M_PI;
    }
};
