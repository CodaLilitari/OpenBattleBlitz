package io.github.codalilitari.openbattleblitz;

import android.app.AlertDialog;
import android.app.PendingIntent;
import android.content.Intent;
import android.content.pm.PackageInstaller;
import android.net.Uri;
import android.os.Build;
import android.provider.Settings;
import android.widget.Toast;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.URL;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import javax.net.ssl.HttpsURLConnection;

final class Updates {
    private static final String BASE="https://github.com/CodaLilitari/OpenBattleBlitz/releases/";
    private final BattleActivity app;
    private final ExecutorService worker=Executors.newSingleThreadExecutor();
    private boolean busy,permissionRequested;
    private Feed pending;
    private byte[] apk;

    Updates(BattleActivity app) { this.app=app; }

    private static byte[] bytes(InputStream in,int max) throws IOException {
        try (InputStream stream=in; ByteArrayOutputStream body=new ByteArrayOutputStream()) {
            byte[] buffer=new byte[32768];
            int n;
            while ((n=stream.read(buffer))!=-1) {
                if (Thread.currentThread().isInterrupted() || n>max-body.size()) throw new IOException();
                body.write(buffer,0,n);
            }
            return body.toByteArray();
        }
    }

    private static byte[] download(String path,int max) throws IOException {
        URL url=new URL(BASE+path);
        for (int redirects=0;redirects<6;redirects++) {
            if (!"https".equals(url.getProtocol()) || url.getUserInfo()!=null ||
                !("github.com".equals(url.getHost()) || url.getHost().endsWith(".githubusercontent.com")))
                throw new IOException();
            HttpsURLConnection link=(HttpsURLConnection)url.openConnection();
            link.setInstanceFollowRedirects(false);
            link.setUseCaches(false);
            link.setConnectTimeout(6500);
            link.setReadTimeout(15000);
            try {
                int code=link.getResponseCode();
                if (code==200 && link.getContentLengthLong()<=max) return bytes(link.getInputStream(),max);
                if (code<300 || code>399 || link.getHeaderField("Location")==null) throw new IOException();
                url=new URL(url,link.getHeaderField("Location"));
            } finally { link.disconnect(); }
        }
        throw new IOException();
    }
    void check(boolean manual) {
        if (busy || worker.isShutdown()) return;
        if (pending!=null) { if (manual) offer(); return; }
        busy=true;
        app.status("Checking...");
        worker.execute(() -> {
            try {
                Feed feed=Feed.read(download("latest/download/OpenBattleBlitz.updates",4096),
                        bytes(app.getAssets().open("update.der"),1024));
                int current=app.getPackageManager().getPackageInfo(app.getPackageName(),0).versionCode;
                if (feed.versionCode<=current) {
                    app.runOnUiThread(() -> { busy=false; app.status("Up to date"); });
                    return;
                }
                app.runOnUiThread(() -> app.status("Downloading..."));
                byte[] payload=download("download/v"+feed.version+"/OpenBattleBlitz-android.apk",feed.length);
                if (!feed.accepts(payload)) throw new IOException();
                app.runOnUiThread(() -> {
                    busy=false; pending=feed; apk=payload;
                    app.status("Install "+feed.version);
                    if (app.hasWindowFocus()) offer();
                });
            } catch (Exception failure) {
                app.runOnUiThread(() -> { busy=false; app.status("Check failed"); });
            }
        });
    }
    private void offer() {
        if (pending==null || app.isFinishing() || app.isDestroyed()) return;
        new AlertDialog.Builder(app).setTitle("OpenBattleBlitz "+pending.version)
            .setMessage("The signed update is ready. Installing will end the current session. Your local game data stays in place.")
            .setNegativeButton("Later",null)
            .setPositiveButton("Install",(dialog,which)->{
                if (app.getPackageManager().canRequestPackageInstalls()) submit();
                else {
                    try {
                        permissionRequested=true;
                        app.startActivity(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES,
                            Uri.parse("package:"+app.getPackageName())));
                    } catch (RuntimeException e) { permissionRequested=false; failed(); }
                }
            }).show();
    }
    void resume() {
        if (!permissionRequested) return;
        permissionRequested=false;
        if (pending!=null && app.getPackageManager().canRequestPackageInstalls()) submit();
    }
    private void failed() {
        busy=false;
        Toast.makeText(app,"Install unavailable. You can also download the APK from Releases.",Toast.LENGTH_LONG).show();
    }
    private void submit() {
        if (busy || pending==null) return;
        busy=true;
        byte[] payload=apk;
        Feed feed=pending;
        worker.execute(() -> {
            PackageInstaller installer=app.getPackageManager().getPackageInstaller();
            int id=-1;
            try {
                if (!feed.accepts(payload)) throw new IOException();
                PackageInstaller.SessionParams params=new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
                params.setAppPackageName(app.getPackageName());
                params.setSize(payload.length);
                if (Build.VERSION.SDK_INT>=31)
                    params.setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_REQUIRED);
                id=installer.createSession(params);
                try (PackageInstaller.Session session=installer.openSession(id)) {
                    try (OutputStream stream=session.openWrite("base.apk",0,payload.length)) {
                        stream.write(payload);
                        session.fsync(stream);
                    }
                    int flags=PendingIntent.FLAG_UPDATE_CURRENT;
                    if (Build.VERSION.SDK_INT>=31) flags|=PendingIntent.FLAG_MUTABLE;
                    Intent result=new Intent(app,InstallReceiver.class);
                    session.commit(PendingIntent.getBroadcast(app,id,result,flags).getIntentSender());
                }
                app.runOnUiThread(() -> busy=false);
            } catch (Exception failure) {
                if (id!=-1) {
                    try { installer.abandonSession(id); } catch (RuntimeException ignored) {}
                }
                app.runOnUiThread(this::failed);
            }
        });
    }
    void close() { worker.shutdownNow(); }
}
