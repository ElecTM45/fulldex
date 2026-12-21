// FullDex Lite: the app never downloads or installs anything (it has no INTERNET permission).
package io.github.mamesj.pokemonds;

import android.app.Activity;
import android.widget.Toast;

final class Updates {
    private Updates() { }
    static void check(Activity a) { check(a, false); }
    static void check(final Activity a, boolean launch) {
        if (!launch) a.runOnUiThread(() -> Toast.makeText(a, "FullDex Lite works offline: it has no updater.", Toast.LENGTH_LONG).show());
    }
}
