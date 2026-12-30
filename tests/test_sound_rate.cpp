// SoundRate against mGBA's own resampler: the same samples (a bit of rounding aside), and how long each takes.
//   g++ -O2 -std=c++17 -Igba/frontend -I$MGBA/include tests/test_sound_rate.cpp $MGBA/src/util/{audio-buffer,audio-resampler,interpolator,circle-buffer}.c
#include "sound_rate.h"
extern "C" {
#include <mgba-util/audio-resampler.h>
}
#include <cassert>
#include <chrono>
#include <cstdio>
int main()
{
    struct mAudioBuffer a, b, o;
    mAudioBufferInit(&a, 16384, 2);
    mAudioBufferInit(&b, 16384, 2);
    mAudioBufferInit(&o, 16384, 2);
    struct mAudioResampler m{};
    mAudioResamplerInit(&m, mINTERPOLATOR_SINC);
    gbaw::SoundRate s;
    std::vector<int16_t> x(32768), y(32768);
    int t = 0, worst = 0;
    size_t total = 0;
    double ta = 0, tb = 0;
    auto now = [] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    for (int f = 0; f < 600; f++)
    {
        for (int i = 0; i < 548 + f % 3; i++, t++)
        {
            const int16_t v[2] = { (int16_t)(12000 * std::sin(t * 0.05) + 6000 * std::sin(t * 0.9)), (int16_t)(t * 7919 % 20000 - 10000) };
            mAudioBufferWrite(&a, v, 1);
            mAudioBufferWrite(&b, v, 1);
        }
        const double src = 32768 * 1.0045, dst = 48000 * (1 + (f % 7 - 3) * 0.001);
        const double t0 = now();
        mAudioResamplerSetSource(&m, &a, src, true);
        mAudioResamplerSetDestination(&m, &o, dst);
        mAudioResamplerProcess(&m);
        const size_t n = mAudioBufferRead(&o, x.data(), 16384);
        const double t1 = now();
        const size_t k = s.Run(&b, src / dst, y.data(), 16384);
        const double t2 = now();
        ta += t1 - t0;
        tb += t2 - t1;
        assert(n == k);
        for (size_t i = 0; i < n * 2; i++) worst = std::max(worst, std::abs(x[i] - y[i]));
        total += n;
    }
    printf("%zu muestras, diferencia maxima %d, mGBA %.3f ms, nuevo %.3f ms por cuadro\n", total, worst, ta / 600, tb / 600);
    assert(worst <= 12);
    puts("sound rate passed");
}
