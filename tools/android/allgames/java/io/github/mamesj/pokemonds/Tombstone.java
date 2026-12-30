package io.github.mamesj.pokemonds;

// The few things worth knowing in Android's record of a native crash (a protobuf, system/core/debuggerd/proto/
// tombstone.proto): the signal, the abort message and the stack of the thread that died. Nothing else of it is kept:
// the rest names the phone and copies pieces of memory.
final class Tombstone {
    private final byte[] b;
    private int at;
    private final int end;

    private Tombstone(byte[] b, int at, int end) { this.b = b; this.at = at; this.end = end; }

    private long number() {
        long v = 0;
        for (int shift = 0; at < end && shift < 64; shift += 7) {
            byte c = b[at++];
            v |= (long) (c & 127) << shift;
            if (c >= 0) break;
        }
        return v;
    }

    private Tombstone part() {
        long n = number();
        int from = at;
        if (n < 0 || n > end - at) throw new IllegalArgumentException("length");
        at += (int) n;
        return new Tombstone(b, from, at);
    }

    private String text() { return new String(b, at, end - at, java.nio.charset.StandardCharsets.UTF_8); }

    private void skip(int wire) {
        if (wire == 0) number();
        else if (wire == 1) at += 8;
        else if (wire == 2) part();
        else if (wire == 5) at += 4;
        else throw new IllegalArgumentException("wire " + wire);
    }

    static String read(byte[] data) {
        StringBuilder out = new StringBuilder();
        java.util.Map<Long, String> stacks = new java.util.HashMap<>();
        long tid = -1;
        Tombstone t = new Tombstone(data, 0, data.length);
        try {
            while (t.at < t.end) {
                int tag = (int) t.number(), field = tag >>> 3, wire = tag & 7;
                if (field == 6 && wire == 0) tid = t.number();
                else if (field == 10 && wire == 2) {
                    Tombstone s = t.part();
                    while (s.at < s.end) {
                        int g = (int) s.number(), f = g >>> 3, w = g & 7;
                        if ((f == 2 || f == 4) && w == 2) out.append(s.part().text()).append(' ');
                        else if (f == 9 && w == 0) out.append("direccion ").append(Long.toHexString(s.number())).append(' ');
                        else s.skip(w);
                    }
                } else if (field == 14 && wire == 2) out.append("| ").append(t.part().text());
                else if (field == 16 && wire == 2) {
                    Tombstone e = t.part();
                    long id = -1;
                    String stack = "";
                    while (e.at < e.end) {
                        int g = (int) e.number(), f = g >>> 3, w = g & 7;
                        if (f == 1 && w == 0) id = e.number();
                        else if (f == 2 && w == 2) stack = thread(e.part());
                        else e.skip(w);
                    }
                    stacks.put(id, stack);
                } else t.skip(wire);
            }
        } catch (RuntimeException error) { out.append("(cortado)"); }
        out.append('\n');
        String stack = stacks.get(tid);
        return out.append(stack != null ? stack : "  sin pila\n").toString();
    }

    private static String thread(Tombstone t) {
        StringBuilder out = new StringBuilder();
        int n = 0;
        while (t.at < t.end) {
            int tag = (int) t.number(), field = tag >>> 3, wire = tag & 7;
            if (field == 2 && wire == 2) out.append("  hilo ").append(t.part().text()).append('\n');
            else if (field == 4 && wire == 2) {
                Tombstone f = t.part();
                long pc = 0;
                String function = "", file = "";
                while (f.at < f.end) {
                    int g = (int) f.number(), k = g >>> 3, w = g & 7;
                    if (k == 1 && w == 0) pc = f.number();
                    else if (k == 4 && w == 2) function = f.part().text();
                    else if (k == 6 && w == 2) file = f.part().text();
                    else f.skip(w);
                }
                if (n++ < 40) out.append("  ").append(file.substring(file.lastIndexOf('/') + 1)).append('+').append(Long.toHexString(pc)).append(' ').append(function).append('\n');
            } else t.skip(wire);
        }
        return out.toString();
    }
}
