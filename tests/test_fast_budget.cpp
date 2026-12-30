#include "perf_log.h"
#include <cassert>
#include <cmath>
// A phone on which a hidden frame costs `h` ms and a shown one with its drawing `r`: pictures a second, half a minute after
// a map's loading made some of them take 60 ms more. By the clock alone (what it was) and with FastBudget.
static double Run(double h, double r, int speed, bool budget, double* got)
{
    gbaw::FastBudget f;
    double t = 0, last = 0, due = 0, frames = 0;
    int pictures = 0;
    const double tick = 1000.0 / 60;
    for (int p = 0; t < 40000; p++)
    {
        due += (t - last) / tick;
        last = t;
        int run = (int)(due + 1e-6);
        due -= run;
        if (run > 4) { run = 4; due = 0; }
        double spent = 0;
        const int least = budget ? std::min(run, 2) : run, n = least * speed;
        int done = 0;
        for (int i = 0; i < n; i++)
        {
            const bool end = budget ? f.Last(i, n, least, spent) : i == n - 1;
            spent += end ? r : h;
            done++;
            if (end) { gbaw::FastBudget::Mean(f.rest, r); break; }
            gbaw::FastBudget::Mean(f.hidden, h);
        }
        if (p > 200 && p < 230) spent += 60;
        t = std::max(t + spent, (std::floor(t / tick) + 1) * tick);   // the screen's next refresh
        if (t > 10000) { pictures++; frames += done; }
    }
    *got = frames / (30 * 60);
    return pictures / 30.0;
}
int main()
{
    double x;
    setbuf(stdout, nullptr);
    // The reported phone: 20 pictures a second at 3X after the loading, for good.
    double was = Run(5.4, 7.0, 3, false, &x);
    printf("antes: %.0f FPS x%.1f\n", was, x);
    assert(was < 32);
    double now = Run(5.4, 7.0, 3, true, &x);
    printf("con limite: %.0f FPS x%.1f\n", now, x);
    assert(now > 55 && x > 1.9);
    now = Run(2.7, 7.0, 3, true, &x);
    printf("y sin dibujar los ocultos: %.0f FPS x%.1f\n", now, x);
    assert(now > 55 && x > 2.9);
    // A phone that can't draw 60: never slower than the game's own speed.
    now = Run(5.4, 20.0, 3, true, &x);
    printf("telefono lento: %.0f FPS x%.1f\n", now, x);
    assert(x > 0.95);
    puts("fast forward budget passed");
}
