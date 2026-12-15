package org.sporecreatures.recomp;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.zip.ZipEntry;
import java.util.zip.ZipOutputStream;

/** Host checks with synthetic archives, then optional production ZIP paths. */
public final class VerifyPacks {
    private static final String KEY = "fc00aaaabc123fff";
    private static final String PIXELS = KEY + ".rgba";
    private static void check(boolean ok) { if (!ok) throw new AssertionError(); }

    private static byte[] zip(String fault) throws Exception {
        boolean standard = "standard".equals(fault);
        Map<String,byte[]> files = new LinkedHashMap<>();
        ByteBuffer index = ByteBuffer.allocate(32).order(ByteOrder.LITTLE_ENDIAN);
        index.putInt(0x32484353).putInt(1).putLong(Long.parseUnsignedLong(KEY,16));
        index.putInt(standard ? 64 : 1).putInt(standard ? 64 : 1)
                .putInt("scale".equals(fault) ? 7 : 2).putInt(standard ? 4 : 3);
        files.put("index.bin",index.array());
        if (standard) files.put("settings.bin",index.array());
        if (!standard) {
            files.put(PIXELS,new byte["size".equals(fault) ? 12 : 16]);
            files.put(KEY+".atc",new byte[16]);
        }
        if ("traversal".equals(fault)) files.put("../saves/keep",new byte[1]);
        if ("orphan".equals(fault)) files.put("0000000000000000.rgba",new byte[16]);
        if ("missing".equals(fault)) files.remove(PIXELS);
        String game = "game".equals(fault) ? "com.example" : "org.sporecreatures.recomp";
        StringBuilder json = new StringBuilder("{\"game\":\""+game+"\",\"version\":\"2.0\",");
        json.append("\"engineAbi\":\"").append("abi".equals(fault) ? "BAD" : "SCH2").append("\",");
        if ("duplicate".equals(fault)) json.append("\"version\":\"2.0\",");
        json.append("\"name\":\"SporeCreatures-HD-").append(standard || "scope".equals(fault) ? "Standard" : "Complete");
        json.append("\",\"files\":[");
        boolean first = true;
        for (Map.Entry<String,byte[]> file : files.entrySet()) {
            if (!first) json.append(',');
            first = false;
            json.append("{\"path\":\"").append(file.getKey()).append("\",\"size\":").append(file.getValue().length);
            json.append(",\"sha256\":\"");
            for (byte b : MessageDigest.getInstance("SHA-256").digest(file.getValue())) json.append(String.format("%02x", b & 255));
            json.append("\"}");
        }
        json.append("]}");
        files.put("manifest.json",json.toString().getBytes(StandardCharsets.UTF_8));
        if ("checksum".equals(fault)) files.get(PIXELS)[0] = 1;
        if ("extra".equals(fault)) files.put("saves",new byte[1]);
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        try (ZipOutputStream archive = new ZipOutputStream(out)) {
            for (Map.Entry<String,byte[]> file : files.entrySet()) {
                archive.putNextEntry(new ZipEntry(file.getKey()));
                archive.write(file.getValue());
                archive.closeEntry();
            }
        }
        byte[] data = out.toByteArray();
        if ("truncated".equals(fault)) return Arrays.copyOf(data,data.length-1);
        if ("symlink".equals(fault)) {
            int central = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN).getInt(data.length-6);
            data[central + 5] = 3;
            data[central + 41] = (byte)0xa0;
        }
        return data;
    }

    public static void main(String[] args) throws Exception {
        Path base = Files.createTempDirectory(Path.of(args[0]),"hdtest-");
        Path saves = Files.createDirectory(base.resolve("saves")).resolve("keep");
        Path game = Files.createDirectory(base.resolve("game")).resolve("keep");
        Files.writeString(saves,"save sentinel");
        Files.writeString(game,"game sentinel");
        GraphicsPackStore store = new GraphicsPackStore(base);
        store.recover();
        check(!store.present() && store.inspect(true)==null);
        store.install(new ByteArrayInputStream(zip("standard")));
        GraphicsPackStore.Installed old = store.inspect(true);
        check(old.enabled && old.title.equals(LauncherText.PACK.text()+" 2.0"));
        store.toggle(false);
        check(!store.inspect(false).enabled && !Files.exists(base.resolve("hd/enabled")));
        for (String fault : new String[]{"size","scale","traversal","orphan","missing","abi","game","scope","duplicate",
                "checksum","extra","truncated","symlink"}) {
            try {
                store.install(new ByteArrayInputStream(zip(fault)));
                throw new AssertionError("Accepted "+fault);
            } catch (IOException expected) {
                System.out.println("Rejected "+fault+" : "+expected.getMessage());
                check(!store.inspect(true).enabled && store.inspect(true).directory.equals(old.directory));
            }
        }
        store.toggle(true);
        check(store.inspect(true).enabled);
        store.install(new ByteArrayInputStream(zip("complete")));
        check(!Files.exists(old.directory) && store.inspect(true).title.equals(LauncherText.PACK.text()+" 2.0"));
        Path lost = Files.createDirectory(base.resolve("hd/c0000000000000000000000000000000"));
        Files.createFile(base.resolve("hd/incoming.tmp"));
        store = new GraphicsPackStore(base);
        store.recover();
        check(store.inspect(true).enabled && !Files.exists(lost) && !Files.exists(base.resolve("hd/incoming.tmp")));
        byte[] damaged = new byte[16];
        damaged[2]=1;
        Files.write(store.inspect(false).directory.resolve(PIXELS),damaged);
        try {
            store.inspect(true);
            throw new AssertionError("Damaged member not detected");
        } catch (IOException expected) {
            store.toggle(false);
            check(!store.inspect(false).enabled);
        }
        for (int i=1; i<args.length; ++i) {
            long t = System.nanoTime();
            try (InputStream in = Files.newInputStream(Path.of(args[i]))) { store.install(in); }
            long end = System.nanoTime();
            var pack = store.inspect(true);
            check(pack.enabled);
            if (args[i].endsWith("HD-1.0.zip")) check(pack.title.equals(LauncherText.PACK.text()+" 1.0"));
            System.out.printf("%s · host Java install %.0f ms · readback %.0f ms%n",pack.title,
                    (end-t)/1e6,(System.nanoTime()-end)/1e6);
        }
        store.remove();
        check(!store.present() && store.inspect(true)==null);
        check(Files.readString(saves).equals("save sentinel") && Files.readString(game).equals("game sentinel"));
        Files.delete(base.resolve("hd"));
        Files.delete(game);
        Files.delete(saves);
        Files.delete(game.getParent());
        Files.delete(saves.getParent());
        Files.delete(base);
        System.out.println("Passed: swap, disable, restart, corruption, removal, save and game sentinels.");
    }
}
