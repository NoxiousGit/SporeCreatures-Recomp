package org.sporecreatures.recomp;

import java.io.IOException;
import java.nio.file.*;
import java.util.Arrays;

/** Host check using only the local synthetic gameplay profile. */
public final class VaultTest {
    public static void main(String[] args) throws IOException {
        Path base=Files.createTempDirectory(Path.of(args[0]),"test-");
        Path save=base.resolve("saves"),vault=base.resolve("pre-07");
        SaveVault.snapshot(save,vault);
        if(Files.exists(vault))throw new AssertionError("Unexpected empty snapshot");
        Files.createDirectory(save);
        Path src=Path.of(args[1]);
        for(String item:new String[]{"gameinfo.dat","gameinfo.bak"})
            Files.copy(src.resolve(item),save.resolve(item));
        SaveVault.snapshot(save,vault);
        Files.write(save.resolve("gameinfo.dat"),new byte[]{1});
        SaveVault.snapshot(save,vault);
        for(String item:new String[]{"gameinfo.dat","gameinfo.bak"})
            if(!Arrays.equals(Files.readAllBytes(src.resolve(item)),Files.readAllBytes(vault.resolve(item))))
                throw new AssertionError("Mismatch");
        Files.write(vault.resolve("gameinfo.bak"),new byte[]{2});
        try {SaveVault.snapshot(save,vault);throw new AssertionError("Accepted corrupt copy");}
        catch(IOException expected) {
            if(Files.size(save.resolve("gameinfo.dat"))!=1)throw new AssertionError("Live save changed");
            System.out.println("PASS absent, first snapshot, write isolation, integrity failure");
        }
    }
}
