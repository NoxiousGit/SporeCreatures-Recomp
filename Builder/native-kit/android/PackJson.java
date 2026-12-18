package org.sporecreatures.recomp;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/** Small bounded JSON reader shared by desktop tests and Android.
 * Reject duplicate names and non-JSON input rather than relying on JSONObject's
 * lenient coercions. Numbers other than integers are only used by metadata. */
final class PackJson {
    // A manifest can contain thousands of numbers. Keep the matcher local to this reader.
    private static final java.util.regex.Pattern NUMBER = java.util.regex.Pattern.compile("-?(0|[1-9][0-9]*)(\\.[0-9]+)?([Ee][+-]?[0-9]+)?");
    private final java.util.regex.Matcher number = NUMBER.matcher("");
    private final String text;
    private int pos, nodes;

    private PackJson(byte[] bytes) throws IOException {
        text = StandardCharsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(bytes)).toString();
    }

    static Map<?,?> read(byte[] bytes) throws IOException {
        PackJson reader = new PackJson(bytes);
        Object value = reader.value(0);
        if (!(value instanceof Map) || reader.skip() != -1) throw invalid();
        return (Map<?,?>)value;
    }

    private static IOException invalid() { return new LauncherText.Failure(LauncherText.JSON_ERROR.text()); }

    private int skip() {
        while (pos < text.length()) {
            char c = text.charAt(pos);
            if (" \t\r\n".indexOf(c) < 0) return c;
            ++pos;
        }
        return -1;
    }

    private boolean take(char c) {
        if (skip() != c) return false;
        ++pos;
        return true;
    }

    private String string() throws IOException {
        if (!take('"')) throw invalid();
        StringBuilder out = new StringBuilder();
        while (pos < text.length()) {
            char c = text.charAt(pos++);
            if (c == '"') return out.toString();
            if (c < ' ') throw invalid();
            if (c == '\\') {
                if (pos == text.length()) throw invalid();
                char next = text.charAt(pos++);
                if (next == 'u') {
                    int v = 0;
                    for (int i=0; i<4; ++i) {
                        if (pos == text.length()) throw invalid();
                        int digit = Character.digit(text.charAt(pos++),16);
                        if (digit < 0) throw invalid();
                        v = v * 16 + digit;
                    }
                    c = (char)v;
                } else {
                    int i = "\"\\/bfnrt".indexOf(next);
                    if (i < 0) throw invalid();
                    c = "\"\\/\b\f\n\r\t".charAt(i);
                }
            }
            out.append(c);
        }
        throw invalid();
    }

    private Object value(int level) throws IOException {
        if (++nodes > 150000 || level > 16) throw invalid();
        if (take('{')) {
            Map<String,Object> map = new LinkedHashMap<>();
            if (!take('}')) {
                do {
                    String key = string();
                    if (map.containsKey(key) || !take(':')) throw invalid();
                    map.put(key, value(level+1));
                } while (take(','));
                if (!take('}')) throw invalid();
            }
            return map;
        }
        if (take('[')) {
            List<Object> list = new ArrayList<>();
            if (!take(']')) {
                do { list.add(value(level+1)); } while (take(','));
                if (!take(']')) throw invalid();
            }
            return list;
        }
        if (skip() == '"') return string();
        int start = pos;
        while (pos < text.length() && " \t\r\n,]}".indexOf(text.charAt(pos)) < 0) ++pos;
        if (pos-start > 64) throw invalid();
        String token = text.substring(start,pos);
        if (token.equals("null")) return null;
        if (token.equals("true")) return true;
        if (token.equals("false")) return false;
        if (!number.reset(token).matches()) throw invalid();
        try { return Long.valueOf(token); }
        catch (NumberFormatException fractionalOrLarge) { return Double.valueOf(token); }
    }
}
