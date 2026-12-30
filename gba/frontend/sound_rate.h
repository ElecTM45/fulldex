// The emulator's sound brought to the device's rate: mGBA's windowed sinc (interpolator.c), the same filter to the last
// bit or so, with its weights laid out a phase to a row. mGBA looks each of the 16 up in its own page of a half-megabyte
// table, for each channel: on a phone that took as long as the game's own frame, for every frame of fast forward.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

extern "C" {
#include <mgba-util/audio-buffer.h>
}

namespace gbaw
{

class SoundRate
{
    static constexpr int Width = 8, Taps = 2 * Width, Resolution = 8192, Phases = 2609;   // (mGBA divides the phase by pi: 8192 / pi rows)
    std::vector<float> table;
    std::vector<int16_t> in;   // what's left of the source, interleaved
    double at = 0;

    static double Window(double t)
    {
        const double sinc = t == 0 ? 1.0 : std::sin(t) / t, y = t / Width;
        return sinc * (0.21557895 + 0.41663158 * std::cos(y) + 0.27723158 * std::cos(y * 2) + 0.083578947 * std::cos(y * 3) + 0.006947368 * std::cos(y * 4));
    }

public:
    SoundRate() : table((size_t)Phases * Taps)
    {
        const double dx = 3.14159265358979323846 / Resolution;
        for (int p = 0; p < Phases; p++)
            for (int k = 0; k < Taps; k++)
            {
                const int i = k + 1 - Width;   // the source sample, from the one before
                const int n = i > 0 ? i * Resolution - p - 1 : -i * Resolution + p;
                table[(size_t)p * Taps + k] = (float)Window(n * dx);
            }
    }

    void Clear() { in.clear(); at = 0; }

    // All the source has, at `rate` samples of it for each one made; at most `room` made. How many.
    size_t Run(struct mAudioBuffer* source, double rate, int16_t* out, size_t room)
    {
        const size_t more = mAudioBufferAvailable(source), had = in.size();
        in.resize(had + more * 2);
        if (more) mAudioBufferRead(source, in.data() + had, more);
        const size_t have = in.size() / 2;
        size_t made = 0;
        while (at + Width < (double)have && made < room)
        {
            const int x = (int)at;
            const float* w = &table[(size_t)std::min(Phases - 1, (int)((at - x) * (Resolution / 3.14159265358979323846))) * Taps];
            float l = 0, r = 0;
            const int first = x + 1 - Width;
            if (first >= 0)
            {
                const int16_t* s = &in[(size_t)first * 2];
                float a[4] = {}, b[4] = {};
                for (int k = 0; k < Taps; k += 4)
                    for (int j = 0; j < 4; j++)
                    {
                        a[j] += w[k + j] * s[(k + j) * 2];
                        b[j] += w[k + j] * s[(k + j) * 2 + 1];
                    }
                l = a[0] + a[1] + a[2] + a[3];
                r = b[0] + b[1] + b[2] + b[3];
            }
            else
                for (int k = -first; k < Taps; k++)
                {
                    l += w[k] * in[(size_t)(first + k) * 2];
                    r += w[k] * in[(size_t)(first + k) * 2 + 1];
                }
            out[made * 2] = (int16_t)std::max(-32768.0f, std::min(32767.0f, l));
            out[made * 2 + 1] = (int16_t)std::max(-32768.0f, std::min(32767.0f, r));
            at += rate;
            made++;
        }
        if (at > Width)
        {
            const size_t drop = std::min(have, (size_t)(at - Width));
            in.erase(in.begin(), in.begin() + (std::ptrdiff_t)(drop * 2));
            at -= (double)drop;
        }
        return made;
    }

    // Nothing of it wanted: the source emptied.
    void Drop(struct mAudioBuffer* source) { mAudioBufferClear(source); Clear(); }
};

} // namespace gbaw
