package org.sporecreatures.recomp;

import java.io.IOException;
import java.nio.file.*;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Arrays;
import java.util.TreeMap;

/** One pre-upgrade snapshot. Never write into the live game directory. */
final class SaveVault {
    private static final String INDEX = "SHA256SUMS";
    private static byte[] manifest(Path source) throws IOException {
        TreeMap<String,String> list=new TreeMap<>();
        try (DirectoryStream<Path> entries=Files.newDirectoryStream(source)) {
            MessageDigest sha=MessageDigest.getInstance("SHA-256");
            for(Path p:entries) {
                String name=p.getFileName().toString();
                if(name.equals(INDEX))continue;
                if(!Files.isRegularFile(p,LinkOption.NOFOLLOW_LINKS))throw new LauncherText.Failure(LauncherText.UNEXPECTED.text());
                StringBuilder hex=new StringBuilder();
                for(byte b:sha.digest(Files.readAllBytes(p)))hex.append(String.format("%02x",b&255));
                list.put(name,hex+"  "+name+"\n");
            }
        } catch(NoSuchAlgorithmException e) {throw new IOException(e);}
        return String.join("",list.values()).getBytes(java.nio.charset.StandardCharsets.UTF_8);
    }

    static synchronized void snapshot(Path source,Path target) throws IOException {
        if(Files.notExists(source))return;
        if(Files.notExists(target)) {
            byte[] expected=manifest(source);
            if(expected.length==0)return;
            Path temp=Files.createTempDirectory(target.getParent(),"stage04-");
            try(DirectoryStream<Path> entries=Files.newDirectoryStream(source)) {
                for(Path p:entries)if(!p.getFileName().toString().equals(INDEX))
                    Files.copy(p,temp.resolve(p.getFileName()));
            }
            if(!Arrays.equals(expected,manifest(temp)))throw new LauncherText.Failure(LauncherText.COPY.text());
            Files.write(temp.resolve(INDEX),expected,StandardOpenOption.CREATE_NEW);
            Files.move(temp,target,StandardCopyOption.ATOMIC_MOVE);
        }
        if(!Arrays.equals(manifest(target),Files.readAllBytes(target.resolve(INDEX))))
            throw new LauncherText.Failure(LauncherText.SAVE_ERROR.text());
    }
}
