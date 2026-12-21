// FullDex Lite: no notification access, so other apps' music is never read. Same methods as the
// full app's class, which frontend/now_playing.h calls by name.
package io.github.mamesj.pokemonds;

public final class NowPlaying {
    private NowPlaying() { }
    public static boolean allowed() { return false; }
    public static String info() { return ""; }
    public static int[] art() { return null; }
    public static void command(int which) { }
    public static void openSettings() { }
}
