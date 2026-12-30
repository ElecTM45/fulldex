// A record of how fast the game ran, for finding out why the pictures dropped on a phone nobody here has: a line a second
// (pictures, speed, map, zoom, and where the time went), one for each long wait, and the app's own notes. Kept in memory,
// the last half hour or so, for when the player asks (SETTINGS, SAVE LOG), and on disk as it comes (crash_log.h).
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <string>

#include "crash_log.h"

namespace gbaw
{

struct PerfLog
{
    enum Part { HIDDEN, SHOWN, VIEW, REST, DRAW, PRESENT, PARTS };   // the game's frame (nobody sees it / shown), pk_wide_view, the rest of RunFrame, Draw, SDL_RenderPresent
    typedef std::chrono::steady_clock Clock;

    std::deque<std::string> lines;
    Clock::time_point start = Clock::now(), since = start, lastPicture = start;
    double sum[PARTS] = {}, top[PARTS] = {}, now[PARTS] = {}, gap = 0;
    int count[PARTS] = {}, pictures = 0, frames = 0, cut = 0, slow = 0, seen = 0, jerks = 0;
    double step[3] = {};   // Draw's own parts, the last picture's: clearing (where a wait for the screen's buffer shows), the game, the buttons and text
    bool first = true;
    int minute = 0;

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
        CrashLog::Line(t);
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
        if (now[DRAW] > 8 && jerks++ < 2) Line("DIBUJO %.1f ms: preparar %.1f juego %.1f textos %.1f", now[DRAW], step[0], step[1], step[2]);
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
        if (++minute % 60 == 0)
            if (const long mb = CrashLog::Memory()) Line("memoria %ld MB", mb);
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
        pictures = frames = cut = slow = seen = jerks = 0;
    }
};

inline PerfLog& Perf() { static PerfLog p; return p; }

// How many of the game's frames to run for each picture while fast forwarding. By the clock, a picture that came late asked
// for more frames, which made the next one later still: after a map's loading it stayed at a third of the pictures for good.
// So it's a number of frames a picture, whatever the clock says, taken down only when the work really doesn't fit, a few
// pictures out of the last ones, and put back up soon after. What a frame costs can't settle it beforehand: a phone lowers
// its clock when there's less to do, and the same frame then takes half as long again (a first version, going by the cost,
// cut the speed, saw the frames get dearer, and cut it again, down to 1X).
struct FastPace
{
    static constexpr double Tick = 1000.0 / 60;
    int level = 0, late = 0, good = 0, hold = 20, grace = 0, sinceUp = 1000;   // frames a picture (0: all asked for); pictures late lately; on time in a row; how many before trying more; pictures the clock is given to come up after; pictures since then
    double mean = 0, hidden = 0, best = 1000;          // ms: a picture's work; a frame nobody sees, and the least it has been lately

    int Frames(int run, int speed)
    {
        if (!level || level > speed) level = speed;
        return std::max(std::min(run, 2), level);   // (never under the game's own speed)
    }

    // A picture's work, the frames and the drawing: `ms`.
    void Done(int speed, double ms)
    {
        mean += (ms - mean) * 0.1;
        sinceUp++;
        if (ms > Tick * 0.98)
        {
            good = 0;
            if (grace > 0) { grace--; return; }
            late += 4;
            // (Six or so close together: a phone's clock needs a moment to come up.)
            if (late < 24 || level <= 1) { late = std::min(late, 24); return; }
            level--;
            late = 0;
            mean = 0;
            // (Only a try for more that didn't work makes the next one wait longer: a map's loading doesn't.)
            hold = sinceUp < 120 ? std::min(hold * 3, 480) : 20;
            return;
        }
        if (late > 0) late--;
        if (grace > 0) grace--;
        good++;
        // (Room for one more at the clock the phone would go up to, as the cheapest frames of late say; or it's been a while.)
        const double full = hidden > 0 ? std::min(1.0, best / hidden) : 1;
        if (level < speed && good >= hold && (good >= 240 || (mean + hidden) * full < Tick * 0.97)) { level++; good = 0; grace = 20; sinceUp = 0; }
    }

    void Hidden(double ms)
    {
        if (!hidden) hidden = ms;
        hidden += (std::min(ms, hidden * 4) - hidden) * 0.05;
        best = std::min(best * 1.0001, hidden);
    }
};

} // namespace gbaw
