package io.github.codalilitari.openbattleblitz;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;

public final class FeedTest {
    public static void main(String[] args) throws Exception {
        Path base=Paths.get(args[0]);
        byte[] der=Files.readAllBytes(base.resolve("key.der"));
        Feed ok=Feed.read(Files.readAllBytes(base.resolve("good")),der);
        if (ok==null || ok.versionCode!=2010001 || ok.length!=1280 || !ok.version.equals("2.10.1"))
            throw new AssertionError("valid signed update was rejected");
        if (ok.accepts(new byte[1280]) || !ok.accepts(Files.readAllBytes(base.resolve("OpenBattleBlitz-android.apk"))))
            throw new AssertionError("wrong payload verified");
        if (Feed.read(Files.readAllBytes(base.resolve("old")),der).versionCode>=2000)
            throw new AssertionError("downgrade");
        for (String file:new String[]{"bad","extra","huge","invalid"}) {
            boolean refused=false;
            try { Feed.read(Files.readAllBytes(base.resolve(file)),der); }
            catch (Exception e) { refused=true; }
            if (!refused) throw new AssertionError(file);
        }
        System.out.println("Signed Android update checks passed");
    }
}
