#include "perf_log.h"
#include <cassert>
#include <cmath>
// A phone on which a hidden frame costs `h` ms and a shown one with its drawing `r` at full clock, and up to 1.5 times as
// much when that keeps it about 85% busy (its clock goes down: the second report's log): pictures a second and the speed, after a map's loading made half a
// second of pictures take 25 ms more.
struct Got { double fps, speed; };
static Got Run(double h, double r, int speed, bool pace)
{
    gbaw::FastPace f;
    double t = 0, last = 0, due = 0, frames = 0, clock = 1, busy = 1;
    int pictures = 0;
    const double tick = 1000.0 / 60;
    for (int p = 0; t < 70000; p++)
    {
        due += (t - last) / tick;
        last = t;
        int run = (int)(due + 1e-6);
        due -= run;
        if (run > 4) { run = 4; due = 0; }
        const int n = pace ? f.Frames(run, speed) : run * speed;
        double ms = ((n - 1) * h + r) * clock + (p > 200 && p < 230 ? 25 : 0);
        for (int i = 0; i < n - 1; i++) f.Hidden(h * clock);
        f.Done(speed, ms);
        busy += (std::min(1.0, ms / tick) - busy) * 0.1;
        clock = std::max(1.0, std::min(1.5, clock * (1 + (0.85 - busy) * (busy > 0.85 ? 0.4 : 0.1))));
        t = std::max(t + ms, (std::floor(t / tick + 1e-6) + 1) * tick);   // the screen's next refresh
        if (t > 10000) { pictures++; frames += n; }
    }
    return { pictures / 60.0, frames / (60 * 60) };
}
int main()
{
    setbuf(stdout, nullptr);
    auto show = [](const char* what, Got g) { printf("%s: %.0f FPS x%.2f\n", what, g.fps, g.speed); return g; };
    // The first report: 20 pictures a second at 3X after the loading, for good.
    Got g = show("antes, por reloj", Run(5.4, 7.0, 3, false));
    assert(g.fps < 32);
    g = show("el mismo telefono", Run(5.4, 7.0, 3, true));
    assert(g.fps > 57 && g.speed > 1.9);
    // The second one's log: 3X fits at the full clock (2.1 hidden, 7.5 the rest), but not at the clock 2X lets it fall to.
    g = show("el del log", Run(3.3, 8.7, 3, true));
    assert(g.fps > 57 && g.speed > 2.9);
    // One that can't draw 60: never slower than the game's own speed.
    g = show("telefono lento", Run(5.4, 20.0, 3, true));
    assert(g.speed > 0.95);
    puts("fast forward pace passed");
}
