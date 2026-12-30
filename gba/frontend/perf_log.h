// A record of how fast the game ran, for finding out why the pictures dropped on a phone nobody here has: a line a second
// (pictures, speed, map, zoom, and where the time went), one for each long wait, and the app's own notes. Kept in memory,
// the last half hour or so, and written out only when the player asks (SETTINGS, SAVE LOG).
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <string>

namespace gbaw
{

struct PerfLog
{
    enum Part { HIDDEN, SHOWN, VIEW, REST, DRAW, PRESENT, PARTS };   // the game's frame (nobody sees it / shown), pk_wide_view, the rest of RunFrame, Draw, SDL_RenderPresent
    typedef std::chrono::steady_clock Clock;

    std::deque<std::string> lines;
    Clock::time_point start = Clock::now(), since = start, lastPicture = start;
    double sum[PARTS] = {}, top[PARTS] = {}, now[PARTS] = {}, gap = 0;
    int count[PARTS] = {}, pictures = 0, frames = 0, cut = 0, slow = 0, seen = 0;
    bool first = true;

    static double Ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

    void Line(const char* fmt, ...)
    {
        char t[600];
        const int n = snprintf(t, sizeof t, "%7.1f ", Ms(start, Clock::now()) / 1000);
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(t + n, sizeof t - (size_t)n, fmt, ap);
        va_end(ap);
        lines.push_back(t);
        if (lines.size() > 2400) lines.pop_front();
    }

    void Add(Part p, double ms)
    {
        sum[p] += ms;
        top[p] = std::max(top[p], ms);
        now[p] += ms;
        count[p]++;
    }

    double Mean(Part p) const { return count[p] ? sum[p] / count[p] : 0; }

    // Not playing (a menu, the app in the background): the wait isn't the game's.
    void Pause() { first = true; }

    // A picture is up. where: what was on it (the map, the scene, the zoom).
    void Picture(const std::string& where, int asked)
    {
        const auto t = Clock::now();
        if (first)
        {
            first = false;
            Clear();
            since = lastPicture = t;
            return;
        }
        if (frames != seen) pictures++;   // (a faster screen shows some twice)
        seen = frames;
        const double wait = Ms(lastPicture, t);
        lastPicture = t;
        gap = std::max(gap, wait);
        if (wait > 45 && slow++ < 4)
            Line("LENTA %.0f ms: oculto %.1f visto %.1f vista %.1f resto %.1f dibujo %.1f pantalla %.1f | %s", wait, now[HIDDEN], now[SHOWN],
                 now[VIEW], now[REST], now[DRAW], now[PRESENT], where.c_str());
        std::fill(now, now + PARTS, 0.0);
        const double span = Ms(since, t);
        if (span < 1000) return;
        Line("FPS %.0f X%.1f (pide %d, recortadas %d) | oculto %.1f/%.1f visto %.1f/%.1f vista %.1f/%.1f resto %.1f/%.1f dibujo %.1f/%.1f pantalla %.1f/%.1f | espera max %.0f | %s",
             pictures * 1000 / span, frames * 1000 / span / 59.7275, asked, cut, Mean(HIDDEN), top[HIDDEN], Mean(SHOWN), top[SHOWN], Mean(VIEW), top[VIEW],
             Mean(REST), top[REST], Mean(DRAW), top[DRAW], Mean(PRESENT), top[PRESENT], gap, where.c_str());
        Clear();
        since = t;
    }

    std::string Text(const std::string& head) const
    {
        std::string out = head + "Tiempos en ms, promedio/maximo por cuadro.\n\n";
        for (const std::string& l : lines) out += l + "\n";
        return out;
    }

private:
    void Clear()
    {
        std::fill(sum, sum + PARTS, 0.0);
        std::fill(top, top + PARTS, 0.0);
        std::fill(now, now + PARTS, 0.0);
        std::fill(count, count + PARTS, 0);
        gap = 0;
        pictures = frames = cut = slow = seen = 0;
    }
};

inline PerfLog& Perf() { static PerfLog p; return p; }

// How many of the game's frames fit in one picture while fast forwarding. By the clock, a picture that came late asked for
// more frames, which made the next one later still: after a map's loading it stayed at a third of the pictures for good.
struct FastBudget
{
    double hidden = 2, rest = 6;   // ms: a frame nobody sees; the shown one, its view and the drawing (running means)
    static constexpr double Picture = 1000.0 / 60 - 1.0;

    static void Mean(double& m, double ms) { m += (std::min(ms, m * 4 + 2) - m) * 0.15; }
    // Whether frame i is the picture's last: n were asked for, at least `least` always run, `spent` ms gone so far.
    bool Last(int i, int n, int least, double spent) const
    {
        return i >= n - 1 || (i >= least - 1 && spent + hidden + rest > Picture);
    }
};

} // namespace gbaw
