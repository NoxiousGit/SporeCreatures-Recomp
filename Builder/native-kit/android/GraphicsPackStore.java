package org.sporecreatures.recomp;

import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.FileVisitResult;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.SimpleFileVisitor;
import java.nio.file.StandardCopyOption;
import java.nio.file.attribute.BasicFileAttributes;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Enumeration;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.UUID;
import java.util.regex.Pattern;
import java.util.zip.CRC32;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/** Nitro Kart 2's single-pack store with Spore-specific JSON, texture table
 * and selectors. All calls on the launcher's single worker, including JNI
 * sessions, so a generation cannot be retired while it is being drawn. */
final class GraphicsPackStore {
    private static final String MANIFEST = "manifest.json";
    private static final long MAX_ARCHIVE = 1536L << 20;
    private static final long MAX_ENTRY = 64L << 20;
    private static final long RESERVE = 32L << 20;
    private static final int MAX_MANIFEST = 2 << 20;
    private static final int MAX_FILES = 4096;
    private static final Pattern SHA = Pattern.compile("[0-9a-f]{64}");
    private static final Pattern GENERATION = Pattern.compile("[0-9a-f]{32}");
    private static final Pattern PAYLOAD = Pattern.compile(
        "[0-9a-f]{16}\\.(?:rgba|atc)|index\\.bin|settings\\.bin|(?:icon|logo)\\.png");
    private static final byte[] HEX = "0123456789abcdef".getBytes(StandardCharsets.US_ASCII);

    static final class Installed {
        final Path directory;
        final String title;
        final boolean enabled;

        Installed(Path directory, String title, boolean enabled) {
            this.directory = directory;
            this.title = title;
            this.enabled = enabled;
        }
    }

    private static final class Member {
        final long size;
        final String sha;
        Member(long size, String sha) { this.size = size; this.sha = sha; }
    }

    private static final class Manifest {
        final String title;
        final Map<String,Member> members = new LinkedHashMap<>();
        long size;

        Manifest(byte[] json) throws IOException {
            Map<?,?> header = PackJson.read(json);
            Object nameId = header.get("name"), version = header.get("version");
            boolean current = "SporeCreatures-HD".equals(nameId) && "1.0".equals(version);
            boolean legacy = ("SporeCreatures-HD-Standard".equals(nameId)
                    || "SporeCreatures-HD-Complete".equals(nameId))
                    && ("2.0".equals(version) || "2.1".equals(version)
                    || "2.2".equals(version) || "2.3".equals(version));
            if (!"org.sporecreatures.recomp".equals(header.get("game"))
                    || !(current || legacy) || !"SCH2".equals(header.get("engineAbi"))
                    || !(header.get("files") instanceof List))
                throw new LauncherText.Failure(LauncherText.INCOMPATIBLE.text());
            title = LauncherText.PACK.text() + " " + version;
            List<?> files = (List<?>)header.get("files");
            if (files.size() > MAX_FILES) throw new LauncherText.Failure(LauncherText.COUNT.text());
            java.util.regex.Matcher pathCheck = PAYLOAD.matcher(""), shaCheck = SHA.matcher("");
            for (Object item : files) {
                if (!(item instanceof Map)) throw new LauncherText.Failure(LauncherText.ASSET.text());
                Map<?,?> entry = (Map<?,?>)item;
                if (!(entry.get("size") instanceof Long) || !(entry.get("path") instanceof String)
                        || !(entry.get("sha256") instanceof String)) throw new LauncherText.Failure(LauncherText.ENTRY.text());
                String name = (String)entry.get("path"), sha = (String)entry.get("sha256");
                long length = (long)entry.get("size");
                if (!pathCheck.reset(name).matches() || !shaCheck.reset(sha).matches()
                        || length <= 0 || length > MAX_ENTRY || length > MAX_ARCHIVE-size
                        || members.put(name, new Member(length,sha)) != null)
                    throw new LauncherText.Failure(LauncherText.DUPLICATE.text());
                size += length;
            }
            if (!members.containsKey("index.bin")) throw new LauncherText.Failure(LauncherText.NO_INDEX.text());
            if ("SporeCreatures-HD-Standard".equals(header.get("name"))) {
                Member recipes = members.get("settings.bin");
                if (members.size() != 2 || recipes == null || !recipes.sha.equals(members.get("index.bin").sha))
                    throw new LauncherText.Failure(LauncherText.LEGACY.text());
            }
        }
    }

    private final Path root, enabled, disabled;
    GraphicsPackStore(Path files) {
        root = files.resolve("hd");
        enabled = root.resolve("enabled");
        disabled = root.resolve("disabled");
    }
    // Archive and extraction streams are bounded independently. Reading the central directory
    // also rejects an interrupted ZIP before any temporary payload is written.
    private static void checkDirectory(File archive, int maxEntries) throws IOException {
        try (RandomAccessFile input = new RandomAccessFile(archive, "r")) {
            long length = input.length();
            if (length < 22 || length > MAX_ARCHIVE) throw new LauncherText.Failure(LauncherText.ZIP_SIZE.text());
            int endSize = (int) Math.min(length, 22 + 65535L);
            byte[] end = new byte[endSize];
            input.seek(length - endSize);
            input.readFully(end);
            for (int i = endSize - 22; i >= 0; --i) {
                if (u32(end, i) != 0x06054b50L || i + 22 + u16(end, i + 20) != endSize) continue;
                int entries = u16(end, i + 10);
                long centralSize = u32(end, i + 12);
                long centralStart = u32(end, i + 16);
                if (u16(end, i + 4) != 0 || u16(end, i + 6) != 0
                        || entries != u16(end, i + 8) || entries < 2 || entries > maxEntries + 1
                        || centralSize < 46L * entries || centralSize > (1 << 20)
                        || centralStart + centralSize != length - endSize + i)
                    throw new LauncherText.Failure(LauncherText.DIRECTORY_FORMAT.text());
                input.seek(centralStart);
                byte[] central = new byte[(int) centralSize];
                input.readFully(central);
                int offset = 0;
                for (int entry = 0; entry < entries; ++entry) {
                    if (offset > central.length - 46 || u32(central, offset) != 0x02014b50L)
                        throw new LauncherText.Failure(LauncherText.DIRECTORY.text());
                    int mode = u16(central, offset + 40) & 0170000;
                    if ((central[offset + 5] & 255) == 3 && mode != 0 && mode != 0100000)
                        throw new LauncherText.Failure(LauncherText.SPECIAL.text());
                    if ((u16(central, offset + 8) & 1) != 0 || u16(central, offset + 34) != 0)
                        throw new LauncherText.Failure(LauncherText.ENCRYPTED.text());
                    offset += 46 + u16(central, offset + 28) + u16(central, offset + 30)
                            + u16(central, offset + 32);
                }
                if (offset != central.length) throw new LauncherText.Failure(LauncherText.SHORT_DIRECTORY.text());
                return;
            }
            throw new LauncherText.Failure(LauncherText.INVALID_ZIP.text());
        }
    }

    private static int u16(byte[] bytes, int offset) {
        return (bytes[offset] & 255) | ((bytes[offset + 1] & 255) << 8);
    }

    private static long u32(byte[] bytes, int offset) {
        return u16(bytes, offset) | ((long) u16(bytes, offset + 2) << 16);
    }

    private static void checkMembers(ZipFile zip, Manifest manifest) throws IOException {
        Set<String> seen = new HashSet<>();
        Enumeration<? extends ZipEntry> entries = zip.entries();
        while (entries.hasMoreElements()) {
            ZipEntry zipEntry = entries.nextElement();
            String name = zipEntry.getName();
            if (!seen.add(name) || zipEntry.isDirectory()) throw new LauncherText.Failure(LauncherText.ZIP_ENTRY.text());
            if (name.equals(MANIFEST)) continue;
            Member declaration = manifest.members.get(name);
            if (declaration == null || zipEntry.getSize() != declaration.size)
                throw new LauncherText.Failure(LauncherText.MISMATCH.text());
        }
        if (seen.size() != manifest.members.size() + 1) throw new LauncherText.Failure(LauncherText.MISSING.text());
    }

    private static void transfer(InputStream input, java.io.OutputStream output, long expectedSize,
                                 long expectedCrc, String expectedSha, byte[] buffer) throws IOException {
        MessageDigest digest = null;
        if (expectedSha != null) {
            try {
                digest = MessageDigest.getInstance("SHA-256");
            } catch (NoSuchAlgorithmException impossible) {
                throw new AssertionError(impossible);
            }
        }
        CRC32 crc = new CRC32();
        long remaining = expectedSize;
        for (int n; (n = input.read(buffer)) != -1; ) {
            if (n > remaining) throw new LauncherText.Failure(LauncherText.OVERSIZE.text());
            remaining -= n;
            if (expectedCrc >= 0) crc.update(buffer, 0, n);
            if (digest != null) digest.update(buffer, 0, n);
            if (output != null) output.write(buffer, 0, n);
        }
        if (remaining != 0 || (expectedCrc >= 0 && crc.getValue() != expectedCrc)
                || (digest != null && !expectedSha.equals(hex(digest.digest()))))
            throw new LauncherText.Failure(LauncherText.DIGEST.text());
    }

    private static String hex(byte[] bytes) {
        byte[] text = new byte[2 * bytes.length];
        for (int i = 0; i < bytes.length; ++i) {
            text[2 * i] = HEX[(bytes[i] & 255) >>> 4];
            text[2 * i + 1] = HEX[bytes[i] & 15];
        }
        return new String(text, StandardCharsets.US_ASCII);
    }

    private static void publish(Path parent, String contents) throws IOException {
        Path pointer = Files.createTempFile(parent, "active-", ".tmp");
        try {
            try (FileOutputStream to = new FileOutputStream(pointer.toFile())) {
                to.write(contents.getBytes(StandardCharsets.UTF_8));
                to.getFD().sync();
            }
            Files.move(pointer, parent.resolve("enabled"), StandardCopyOption.ATOMIC_MOVE,
                       StandardCopyOption.REPLACE_EXISTING);
        } finally {
            try { Files.deleteIfExists(pointer); } catch (IOException ignored) { }
        }
    }

    private static void cleanInactive(Path parent, Path keep) {
        try (java.nio.file.DirectoryStream<Path> children = Files.newDirectoryStream(parent)) {
            for (Path path : children) {
                String name = path.getFileName().toString();
                if (!path.equals(keep) && (GENERATION.matcher(name).matches() || name.startsWith("active-")))
                    deleteTreeQuietly(path);
            }
        } catch (IOException | java.nio.file.DirectoryIteratorException ignored) { }
    }

    private static void deleteTreeQuietly(Path path) {
        try {
            Files.walkFileTree(path, new SimpleFileVisitor<Path>() {
                @Override public FileVisitResult visitFile(Path file, BasicFileAttributes attributes) throws IOException {
                    Files.delete(file);
                    return FileVisitResult.CONTINUE;
                }

                @Override public FileVisitResult postVisitDirectory(Path directory, IOException failure) throws IOException {
                    if (failure != null) throw failure;
                    Files.delete(directory);
                    return FileVisitResult.CONTINUE;
                }
            });
        } catch (IOException ignored) { }
    }

    private static void require(Map<String,Member> members, String path, long length) throws IOException {
        Member expected = members.remove(path);
        if (expected == null || expected.size != length)
            throw new LauncherText.Failure(LauncherText.TEXTURE.text());
    }

    private static void validate(Path dir, Manifest manifest) throws IOException {
        Map<String,Member> remaining = new LinkedHashMap<>(manifest.members);
        long length = remaining.remove("index.bin").size;
        if (length < 32 || length > 8 + MAX_FILES*24 || length % 24 != 8)
            throw new LauncherText.Failure(LauncherText.INDEX_LENGTH.text());
        ByteBuffer table = ByteBuffer.wrap(Files.readAllBytes(dir.resolve("index.bin"))).order(ByteOrder.LITTLE_ENDIAN);
        int count = (int)((length-8)/24);
        if (table.getInt() != 0x32484353 || table.getInt() != count)
            throw new LauncherText.Failure(LauncherText.INDEX.text());
        long previous = 0;
        for (int i=0; i<count; ++i) {
            long key = table.getLong();
            int w = table.getInt(), h = table.getInt(), scale = table.getInt(), flags = table.getInt();
            if ((i != 0 && Long.compareUnsigned(previous,key) >= 0)
                    || w < 1 || h < 1 || w > 1024 || h > 1024
                    || (scale != 2 && scale != 4) || flags < 1 || flags > 4
                    || (flags == 4 && (w != 64 || h != 64)))
                throw new LauncherText.Failure(LauncherText.SELECTOR.text());
            previous = key;
            String name = Long.toHexString(key);
            if (name.length() < 16) name = "0000000000000000".substring(name.length()) + name;
            if ((flags & 1) != 0) require(remaining,name+".rgba",w*h*scale*scale*4L);
            if ((flags & 2) != 0) require(remaining,name+".atc",((w*scale+3)/4)*((h*scale+3)/4)*16L);
        }
        remaining.remove("settings.bin");
        for (String name : remaining.keySet()) {
            if (!name.endsWith(".png") || remaining.get(name).size > (16L << 20))
                throw new LauncherText.Failure(LauncherText.OUTSIDE.text());
            try (DataInputStream input = new DataInputStream(Files.newInputStream(dir.resolve(name)))) {
                if (input.readLong() != 0x89504e470d0a1a0aL || input.readInt() != 13 || input.readInt() != 0x49484452)
                    throw new LauncherText.Failure(LauncherText.LOGO.text());
                int w = input.readInt(), h = input.readInt();
                if (w < 1 || h < 1 || w > 2048 || h > 2048) throw new LauncherText.Failure(LauncherText.DIMENSIONS.text());
            }
        }
    }

    private Path current() throws IOException {
        Path pointer = Files.exists(enabled) ? enabled : disabled;
        if (Files.notExists(pointer)) return null;
        if (Files.size(pointer) != 32) throw new LauncherText.Failure(LauncherText.BROKEN_REF.text());
        String id = new String(Files.readAllBytes(pointer),StandardCharsets.US_ASCII);
        if (!GENERATION.matcher(id).matches()) throw new LauncherText.Failure(LauncherText.INVALID_REF.text());
        return root.resolve(id);
    }

    // Only our own generation names can be retired. An interrupted update
    // either kept the old pointer or fully committed the new pointer.
    void recover() throws IOException {
        Files.createDirectories(root);
        Files.deleteIfExists(root.resolve("incoming.tmp"));
        Path keep = current();
        if (Files.exists(enabled)) Files.deleteIfExists(disabled);
        cleanInactive(root,keep);
    }

    boolean present() { return Files.exists(enabled) || Files.exists(disabled); }

    Installed inspect(boolean verify) throws IOException {
        return inspect(verify, null);
    }

    // A preview uses the very same manifest as full verification. It cannot authorize play.
    Installed inspect(boolean verify, java.util.function.Consumer<Installed> preview) throws IOException {
        Path dir = current();
        if (dir == null) return null;
        Path file = dir.resolve(MANIFEST);
        if (Files.size(file) > MAX_MANIFEST) throw new LauncherText.Failure(LauncherText.MANIFEST_SIZE.text());
        Manifest manifest = new Manifest(Files.readAllBytes(file));
        Installed result = new Installed(dir,manifest.title,Files.exists(enabled));
        if (verify) {
            byte[] buffer = new byte[65536];
            Member logo = manifest.members.get("logo.png");
            if (preview != null && logo != null && logo.size <= (4L<<20)) {
                try (InputStream in = Files.newInputStream(dir.resolve("logo.png"))) {
                    transfer(in,null,logo.size,-1,logo.sha,buffer);
                }
                preview.accept(result);
            }
            for (Map.Entry<String,Member> entry : manifest.members.entrySet()) {
                Member item = entry.getValue();
                try (InputStream in = Files.newInputStream(dir.resolve(entry.getKey()))) {
                    transfer(in,null,item.size,-1,item.sha,buffer);
                }
            }
            validate(dir,manifest);
        }
        return result;
    }

    void toggle(boolean on) throws IOException {
        if (on && inspect(true) == null) throw new LauncherText.Failure(LauncherText.ABSENT.text());
        Path from = on ? disabled : enabled;
        if (Files.exists(from)) Files.move(from,on ? enabled : disabled,
                StandardCopyOption.ATOMIC_MOVE,StandardCopyOption.REPLACE_EXISTING);
    }

    void remove() throws IOException {
        Files.deleteIfExists(disabled);
        Files.deleteIfExists(enabled);
        cleanInactive(root,null);
    }

    private static void write(Path path, byte[] data) throws IOException {
        try (FileOutputStream file = new FileOutputStream(path.toFile())) {
            file.write(data);
            file.getFD().sync();
        }
    }

    void install(InputStream input) throws IOException {
        Files.createDirectories(root);
        Path archive = root.resolve("incoming.tmp");
        Path dir = root.resolve(UUID.randomUUID().toString().replace("-",""));
        boolean committed = false;
        byte[] buffer = new byte[65536];
        try {
            long remaining = Math.min(MAX_ARCHIVE,root.toFile().getUsableSpace()-RESERVE);
            try (FileOutputStream to = new FileOutputStream(archive.toFile())) {
                for (int n; (n=input.read(buffer)) != -1;) {
                    if (n > remaining) throw new LauncherText.Failure(LauncherText.SPACE.text());
                    remaining -= n;
                    to.write(buffer,0,n);
                }
            }
            checkDirectory(archive.toFile(),MAX_FILES);
            try (ZipFile zip = new ZipFile(archive.toFile())) {
                ZipEntry header = zip.getEntry(MANIFEST);
                if (header == null || header.getSize() <= 0 || header.getSize() > MAX_MANIFEST)
                    throw new LauncherText.Failure(LauncherText.MANIFEST.text());
                ByteArrayOutputStream bytes = new ByteArrayOutputStream();
                try (InputStream in = zip.getInputStream(header)) {
                    transfer(in,bytes,header.getSize(),header.getCrc(),null,buffer);
                }
                byte[] json = bytes.toByteArray();
                Manifest manifest = new Manifest(json);
                checkMembers(zip,manifest);
                if (root.toFile().getUsableSpace() < manifest.size+RESERVE)
                    throw new LauncherText.Failure(LauncherText.KEEP_SPACE.text());
                Files.createDirectory(dir);
                write(dir.resolve(MANIFEST),json);
                for (Map.Entry<String,Member> entry : manifest.members.entrySet()) {
                    ZipEntry source = zip.getEntry(entry.getKey());
                    Member item = entry.getValue();
                    try (InputStream in = zip.getInputStream(source);
                         FileOutputStream to = new FileOutputStream(dir.resolve(entry.getKey()).toFile())) {
                        transfer(in,to,item.size,source.getCrc(),item.sha,buffer);
                        to.getFD().sync();
                    }
                }
                validate(dir,manifest);
            }
            publish(root,dir.getFileName().toString());
            committed = true;
            try { Files.deleteIfExists(disabled); } catch (IOException ignored) { }
            cleanInactive(root,dir);
        } finally {
            if (!committed) deleteTreeQuietly(dir);
            try { Files.deleteIfExists(archive); } catch (IOException ignored) { }
        }
    }
}
