package io.github.codalilitari.openbattleblitz;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.KeyEvent;
import android.view.PixelCopy;
import android.view.View;
import android.view.ViewGroup;
import android.widget.CompoundButton;
import java.io.File;
import java.io.FileOutputStream;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.function.BooleanSupplier;

/** Optional private emulator check. No source game, real picker or game
 * capture is used by the public CI run or included in the release APK. */
final class LocalPlay {
    private final Instrumentation test;
    private final BattleActivity app;
    private final File home, external;
    LocalPlay(Instrumentation test,BattleActivity app) {
        this.test=test;
        this.app=app;
        home=new File(app.getFilesDir(),"blitz");
        external=app.getExternalFilesDir(null);
    }
    private void require(boolean ok,String message) {
        if (!ok) throw new AssertionError(message);
    }
    private void waitFor(String reason,BooleanSupplier condition) {
        long until=SystemClock.uptimeMillis()+240000;
        boolean[] found={false};
        while (SystemClock.uptimeMillis()<until) {
            test.runOnMainSync(() -> found[0]=condition.getAsBoolean());
            if (found[0]) return;
            SystemClock.sleep(180);
        }
        throw new AssertionError(reason);
    }
    private View content() {
        ViewGroup parent=app.findViewById(android.R.id.content);
        return parent.getChildAt(0);
    }
    private void key(int code) {
        test.runOnMainSync(() -> {
            content().dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_DOWN,code));
            content().dispatchKeyEvent(new KeyEvent(KeyEvent.ACTION_UP,code));
        });
    }
    private void capture(GameSurface view,String name) throws Exception {
        // Copy only the app's game surface.
        Bitmap frame=Bitmap.createBitmap(view.getWidth(),view.getHeight(),Bitmap.Config.ARGB_8888);
        CountDownLatch latch=new CountDownLatch(1);
        int[] status={-1};
        test.runOnMainSync(() -> PixelCopy.request(view,frame,(code)-> {
            status[0]=code;
            latch.countDown();
        },new Handler(Looper.getMainLooper())));
        require(latch.await(30,TimeUnit.SECONDS) && status[0]==PixelCopy.SUCCESS,"stage copy "+status[0]);
        java.util.HashSet<Integer> colors=new java.util.HashSet<>();
        for (int y=0;y<frame.getHeight();y+=6)
            for (int x=0;x<frame.getWidth();x+=6) colors.add(frame.getPixel(x,y));
        require(colors.size()>12,"empty stage");
        try (FileOutputStream out=new FileOutputStream(new File(external,name+".png"))) {
            require(frame.compress(Bitmap.CompressFormat.PNG,100,out),"stage capture");
        }
        frame.recycle();
    }
    void run() throws Exception {
        File archive=new File(external,"local-test.zip");
        require(archive.isFile(),"supply local-test.zip in the disposable test device");
        Intent result=new Intent().setData(Uri.fromFile(archive));
        // Start at the result of a successful document selection.
        test.runOnMainSync(() -> app.onActivityResult(21,Activity.RESULT_OK,result));
        waitFor("stage after install",() -> content() instanceof GameSurface && content().getWidth()>0);
        require(RuntimeBridge.installed(home.getPath())==7,"both packs should be installed");
        GameSurface[] view={null};
        test.runOnMainSync(() -> view[0]=(GameSurface)content());
        java.lang.reflect.Field field=GameSurface.class.getDeclaredField("state");
        field.setAccessible(true);
        BooleanSupplier menu=() -> {
            try { return (field.getInt(view[0])&RuntimeBridge.MENU)!=0; }
            catch (IllegalAccessException e) { throw new AssertionError(e); }
        };
        waitFor("first frame",() -> {
            try { return (field.getInt(view[0])&RuntimeBridge.HD)!=0; }
            catch (IllegalAccessException e) { throw new AssertionError(e); }
        });
        SystemClock.sleep(4500);
        capture(view[0],"local-stage");
        key(KeyEvent.KEYCODE_BUTTON_THUMBR);
        waitFor("controller menu",menu);
        SystemClock.sleep(1100);
        capture(view[0],"local-settings");
        test.runOnMainSync(app::onBackPressed);
        waitFor("resume",() -> !menu.getAsBoolean());
        test.runOnMainSync(app::onBackPressed);
        waitFor("system menu",menu);
        key(KeyEvent.KEYCODE_DPAD_UP);
        key(KeyEvent.KEYCODE_BUTTON_A);
        key(KeyEvent.KEYCODE_BUTTON_A);
        waitFor("return to setup",() -> !(content() instanceof GameSurface));
        test.runOnMainSync(() -> {
            View root=content();
            for (String tag:new String[]{"hd_picture","hd_audio"}) {
                CompoundButton toggle=root.findViewWithTag(tag);
                if (toggle.isChecked()) toggle.performClick();
            }
            root.findViewWithTag("play").performClick();
        });
        waitFor("second launch",() -> content() instanceof GameSurface);
        require(RuntimeBridge.installed(home.getPath())==4,"both packs should be off");
    }
}
