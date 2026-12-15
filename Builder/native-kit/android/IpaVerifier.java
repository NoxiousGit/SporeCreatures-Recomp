package org.sporecreatures.recomp;

import java.io.IOException;
import java.io.InputStream;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Locale;
import java.util.Properties;

final class IpaVerifier {
    static final class Profile {
        final String version;
        final long size;
        final String sha256;

        Profile(InputStream stream) throws IOException {
            Properties properties = new Properties();
            properties.load(stream);
            version = properties.getProperty("version");
            sha256 = properties.getProperty("sha256", "");
            try {
                size = Long.parseLong(properties.getProperty("size", ""));
            } catch (NumberFormatException error) {
                throw new IOException("Profil IPA illisible.", error);
            }
            if (version == null || version.isEmpty() || size <= 0 || !sha256.matches("[0-9a-f]{64}")) {
                throw new IOException("Profil IPA incomplet.");
            }
        }
    }

    private IpaVerifier() {}

    static String verify(InputStream stream, Profile profile) throws IOException {
        MessageDigest digest;
        try {
            digest = MessageDigest.getInstance("SHA-256");
        } catch (NoSuchAlgorithmException error) {
            throw new IllegalStateException("SHA-256 indisponible.", error);
        }
        byte[] buffer = new byte[64 * 1024];
        long count = 0;
        while (count < profile.size) {
            int read = stream.read(buffer, 0, (int) Math.min(buffer.length, profile.size - count));
            if (read <= 0) {
                throw new IOException("Archive incomplète. Taille attendue : " + profile.size + " octets.");
            }
            digest.update(buffer, 0, read);
            count += read;
        }
        if (stream.read() != -1) {
            throw new IOException("Archive trop grande. Taille attendue : " + profile.size + " octets.");
        }
        StringBuilder hash = new StringBuilder(64);
        for (byte value : digest.digest()) {
            hash.append(String.format(Locale.ROOT, "%02x", value & 0xff));
        }
        if (!profile.sha256.contentEquals(hash)) {
            throw new IOException("Empreinte différente du profil v" + profile.version + ".\nSHA-256 lu : " + hash);
        }
        return hash.toString();
    }
}
