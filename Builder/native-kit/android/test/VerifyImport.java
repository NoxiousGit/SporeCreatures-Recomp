package org.sporecreatures.recomp;

import java.io.IOException;
import java.io.InputStream;
import java.io.ByteArrayInputStream;
import java.io.SequenceInputStream;
import java.nio.file.Files;
import java.nio.file.Path;

public final class VerifyImport {
    private static void reject(GameFiles files, InputStream input) throws IOException {
        try {
            files.install(input);
            throw new AssertionError("Accepted invalid input");
        } catch (IOException expected) {
            if (!files.ready()) throw new AssertionError("Previous import lost");
        }
    }

    public static void main(String[] args) throws IOException {
        Path base = Files.createDirectory(Path.of(args[0]));
        GameFiles files;
        try (InputStream props = Files.newInputStream(Path.of(args[1]))) {
            files = new GameFiles(base, props);
        }
        Path ipa = Path.of(args[2]);
        try (InputStream input = Files.newInputStream(ipa)) {
            files.install(input);
        }
        if (!files.ready()) throw new AssertionError("Missing installed game");
        try (InputStream truncated = Files.newInputStream(ipa)) {
            truncated.read();
            reject(files, truncated);
        }
        try (InputStream altered = Files.newInputStream(ipa)) {
            byte[] changed = {(byte) (altered.read() ^ 1)};
            reject(files, new SequenceInputStream(new ByteArrayInputStream(changed), altered));
        }
        Files.createDirectories(files.saves);
        Path sentinel = files.saves.resolve("profile-test");
        Files.write(sentinel, new byte[]{6, 1});
        for (String name : new String[]{"Data/baselevels1.dat", "Spore2"}) {
            Files.write(files.game.resolve(name), new byte[]{1});
            if (files.ready()) throw new AssertionError("Truncated cache accepted " + name);
            try (InputStream input = Files.newInputStream(ipa)) {
                files.install(input);
            }
            if (!files.ready() || !java.util.Arrays.equals(Files.readAllBytes(sentinel), new byte[]{6, 1}))
                throw new AssertionError("Cache repair or save isolation failed");
        }
        System.out.println("Repaired level bank and executable separately, live test profile preserved.");
        try (var list = Files.walk(files.game)) {
            long count = list.filter(Files::isRegularFile).count() - 1;
            System.out.println("Host import verified, " + count + " files, truncated and changed inputs rejected.");
        }
    }
}
