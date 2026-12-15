package org.sporecreatures.recomp;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.DirectoryStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.nio.file.StandardOpenOption;
import java.util.Enumeration;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

/** One private, immutable installation per supported archive. Saves live outside it. */
final class GameFiles {
    private static final String PREFIX = "Payload/Spore2.app/";
    private static final long MAX_UNPACKED = 512L << 20;
    private final Path base;
    final Path game;
    final Path saves;
    private final IpaVerifier.Profile profile;

    GameFiles(Path base, InputStream properties) throws IOException {
        this.base = base;
        this.game = base.resolve("game");
        this.saves = base.resolve("saves");
        this.profile = new IpaVerifier.Profile(properties);
    }

    private static boolean complete(Path dir) throws IOException {
        // Constant-time checks for the supported IPA. No scan during gameplay.
        return Files.isRegularFile(dir.resolve("Spore2"))
                && Files.size(dir.resolve("Spore2")) == 2045072L
                && Files.isRegularFile(dir.resolve("Info.plist"))
                && Files.size(dir.resolve("Info.plist")) > 0
                && Files.isRegularFile(dir.resolve("Data/baselevels1.dat"))
                && Files.size(dir.resolve("Data/baselevels1.dat")) == 525792L;
    }

    boolean ready() {
        try {
            return Files.isRegularFile(game.resolve(".import-" + profile.sha256)) && complete(game);
        } catch (IOException unavailable) {
            return false;
        }
    }

    private static void clean(Path path) throws IOException {
        if (Files.isDirectory(path, LinkOption.NOFOLLOW_LINKS)) {
            try (DirectoryStream<Path> children = Files.newDirectoryStream(path)) {
                for (Path child : children) clean(child);
            }
        }
        Files.deleteIfExists(path);
    }

    private static long copy(InputStream input, Path output, byte[] buffer, long limit)
            throws IOException {
        long count = 0;
        try (OutputStream out = Files.newOutputStream(output, StandardOpenOption.CREATE_NEW)) {
            int n;
            while ((n = input.read(buffer)) != -1) {
                count += n;
                if (count > limit) throw new LauncherText.Failure(LauncherText.SIZE.text());
                out.write(buffer, 0, n);
            }
        }
        return count;
    }

    // Only unpack the exact bytes that were verified, even for non-seekable SAF providers.
    void install(InputStream input) throws IOException {
        Path archive = base.resolve("import.ipa.tmp");
        Path stage = base.resolve("import.tmp");
        Files.deleteIfExists(archive);
        clean(stage);
        try {
            byte[] buffer = new byte[65536];
            copy(input, archive, buffer, profile.size);
            try (InputStream staged = Files.newInputStream(archive)) {
                IpaVerifier.verify(staged, profile);
            }
            if (ready()) return;
            Files.createDirectory(stage);
            try (ZipFile zip = new ZipFile(archive.toFile())) {
                long remaining = MAX_UNPACKED;
                Enumeration<? extends ZipEntry> entries = zip.entries();
                while (entries.hasMoreElements()) {
                    ZipEntry entry = entries.nextElement();
                    if (!entry.getName().startsWith(PREFIX) || entry.isDirectory()) continue;
                    String relative = entry.getName().substring(PREFIX.length());
                    Path target = stage.resolve(relative).normalize();
                    if (relative.contains("\\") || !target.startsWith(stage) || target.equals(stage)) {
                        throw new LauncherText.Failure(LauncherText.PATH.text());
                    }
                    Files.createDirectories(target.getParent());
                    try (InputStream stream = zip.getInputStream(entry)) {
                        long size = copy(stream, target, buffer, remaining);
                        if (size != entry.getSize()) throw new LauncherText.Failure(LauncherText.SHORT_FILE.text());
                        remaining -= size;
                    }
                }
            }
            if (!complete(stage)) {
                throw new LauncherText.Failure(LauncherText.SHORT_GAME.text());
            }
            Files.createFile(stage.resolve(".import-" + profile.sha256));
            // Previous successful imports are never replaced. Only incomplete caches are rebuilt.
            clean(game);
            Files.move(stage, game, StandardCopyOption.ATOMIC_MOVE);
        } finally {
            Files.deleteIfExists(archive);
            clean(stage);
        }
    }
}
