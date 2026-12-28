package io.github.codalilitari.openbattleblitz;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.View;
import android.widget.CompoundButton;
import java.io.File;

public final class Smoke extends Instrumentation {
    private boolean privateGame;
    private String peerPort;
    @Override public void onCreate(Bundle arguments) {
        super.onCreate(arguments);
        privateGame=arguments!=null && "yes".equals(arguments.getString("localGame"));
        peerPort=privateGame?arguments.getString("loopbackPort"):null;
        start();
    }
    private static void require(boolean good, String reason) {
        if (!good) throw new AssertionError(reason);
    }
    // Below the fork of a Y the only ink should be its central stem.
    // In the atlas the next glyph is Z with a full-width horizontal cap.
    private static void checkLetterEdges() {
        Bitmap frame=Bitmap.createBitmap(64,144,Bitmap.Config.ARGB_8888);
        Canvas canvas=new Canvas(frame);
        Paint brush=new Paint(Paint.ANTI_ALIAS_FLAG);
        brush.setColor(0xffffffff);
        SetupCaption caption=new SetupCaption();
        for (int size=56;size<=90;size++) {
            frame.eraseColor(0);
            brush.setTextSize(size);
            float center=96+(brush.ascent()+brush.descent())*.5f;
            float width=size*.56f;
            caption.draw(canvas,"Y",0,1,0,0,96,144,brush);
            boolean stem=false;
            for (int y=(int)(center+size*.21f);y<frame.getHeight();y++)
                for (int x=0;x<frame.getWidth();x++) {
                    int a=frame.getPixel(x,y)>>>24;
                    if (a==0) continue;
                    require(x>width*.21f && x<width*.79f,"adjacent glyph at size "+size);
                    if (a>=192) stem=true;
                }
            require(stem,"missing setup glyph at size "+size);
        }
        frame.recycle();
    }

    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            Intent intent = new Intent(getTargetContext(), BattleActivity.class);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            Activity app = startActivitySync(intent);
            final View root = app.getWindow().getDecorView();
            for (int i=0;i<100 && root.findViewWithTag("choose")==null;++i) SystemClock.sleep(100);
            waitForIdleSync();
            runOnMainSync(() -> {
                View choose = root.findViewWithTag("choose");
                require(choose!=null && choose.isEnabled() && choose.isShown(), "first run");
                for (String tag:new String[]{"hd_picture","hd_audio"}) {
                    CompoundButton toggle=root.findViewWithTag(tag);
                    require(toggle!=null && toggle.isChecked(), "default "+tag);
                    toggle.performClick();
                    require(!toggle.isChecked(), "opt out "+tag);
                    toggle.performClick();
                }
            });
            waitForIdleSync();
            SystemClock.sleep(350); // allow Switch and focus animations to settle
            final android.graphics.Bitmap frame=android.graphics.Bitmap.createBitmap(
                root.getWidth(),root.getHeight(),android.graphics.Bitmap.Config.ARGB_8888);
            runOnMainSync(() -> root.draw(new android.graphics.Canvas(frame)));
            try (java.io.FileOutputStream out=new java.io.FileOutputStream(
                    new File(app.getExternalFilesDir(null),"setup-preview.png"))) {
                require(frame.compress(android.graphics.Bitmap.CompressFormat.PNG,100,out),"setup preview");
            }
            frame.recycle();
            File data = new File(app.getFilesDir(),"blitz");
            File bad = new File(app.getCacheDir(),"invalid.zip");
            File copied=new File(app.getCacheDir(),"test-recipe");
            BattleActivity.copy(app.getAssets().open("recipes/hd-v1.obr"),copied,5L<<20);
            require(copied.length()==4532505, "recipe missing");
            copied.delete();
            require(!new File(data,"active.txt").exists(), "setup activated without originals");
            require(bad.createNewFile(), "empty fixture");
            try {
                RuntimeBridge.install(data.getPath(),bad.getPath(),true,true,null);
                throw new AssertionError("accepted invalid archive");
            } catch (IllegalStateException expected) {
                require(!new File(data,"active.txt").exists(), "partial installation");
            } finally { bad.delete(); }
            try {
                long handle=RuntimeBridge.open(data.getPath());
                RuntimeBridge.close(handle);
                throw new AssertionError("launched without data");
            } catch (IllegalStateException expected) { /* expected */ }
            checkLetterEdges();
            Controls.main(new String[0]);
            if (privateGame) {
                new LocalPlay(this,(BattleActivity)app).run(peerPort);
                result.putString("game","OBB_LOCAL_OK");
            }
            runOnMainSync(app::finish);
            result.putString("result","OBB_SMOKE_OK");
            finish(Activity.RESULT_OK,result);
        } catch (Throwable error) {
            result.putString("error",android.util.Log.getStackTraceString(error));
            finish(Activity.RESULT_CANCELED,result);
        }
    }
}
