package io.github.codalilitari.openbattleblitz;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.KeyFactory;
import java.security.MessageDigest;
import java.security.Signature;
import java.security.spec.X509EncodedKeySpec;

final class Feed {
    final String version;
    final int versionCode,length;
    private final byte[] sha256;

    private Feed(String version,int length,byte[] sha256) {
        this.version=version;
        this.length=length;
        this.sha256=sha256;
        String[] parts=version.split("\\.");
        versionCode=Integer.parseInt(parts[0])*1000000+Integer.parseInt(parts[1])*1000+Integer.parseInt(parts[2]);
    }
    private static byte[] unhex(String s) {
        byte[] data=new byte[s.length()/2];
        for (int i=0;i<data.length;++i) data[i]=(byte)Integer.parseInt(s.substring(i*2,i*2+2),16);
        return data;
    }
    boolean accepts(byte[] apk) throws Exception {
        return apk.length==length && MessageDigest.isEqual(sha256,MessageDigest.getInstance("SHA-256").digest(apk));
    }
    static Feed read(byte[] document,byte[] key) throws Exception {
        if (document.length>4096) throw new IOException("Oversized feed");
        for (byte b:document) if ((b<32 && b!=10) || b>126) throw new IOException("Invalid character");
        String text=new String(document,StandardCharsets.US_ASCII);
        String[] lines=text.split("\n",-1);
        if (lines.length!=7 || !lines[6].isEmpty() || !lines[5].matches("signature [0-9a-f]{768}"))
            throw new IOException("Invalid envelope");
        Signature signature=Signature.getInstance("SHA256withRSA");
        signature.initVerify(KeyFactory.getInstance("RSA").generatePublic(new X509EncodedKeySpec(key)));
        signature.update(document,0,document.length-lines[5].length()-1);
        if (!signature.verify(unhex(lines[5].substring(10)))) throw new IOException("Signature mismatch");
        if (!lines[0].equals("OBB-UPDATE-1") ||
            !lines[1].matches("version (0|[1-9][0-9]{0,2})(\\.(0|[1-9][0-9]{0,2})){2}") ||
            !lines[2].startsWith("win64 ") || !lines[3].startsWith("linux-x64 ") ||
            !lines[4].matches("android [1-9][0-9]{0,7} [0-9a-f]{64}"))
            throw new IOException("Invalid release");
        String[] apk=lines[4].split(" ");
        int length=Integer.parseInt(apk[1]);
        if (length>(64<<20)) throw new IOException("Oversized APK");
        return new Feed(lines[1].substring(8),length,unhex(apk[2]));
    }
}
