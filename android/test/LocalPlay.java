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
import android.view.MotionEvent;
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
    private void tap(GameSurface view,int x,int y) {
        test.runOnMainSync(() -> {
            InputMap m=new InputMap(view.getWidth(),view.getHeight());
            long start=SystemClock.uptimeMillis();
            for (int action:new int[]{MotionEvent.ACTION_DOWN,MotionEvent.ACTION_UP}) {
                MotionEvent e=MotionEvent.obtain(start,start+action,action,
                        m.left+m.width*x/600f,m.top+m.height*y/400f,0);
                try { view.dispatchTouchEvent(e); } finally { e.recycle(); }
            }
        });
    }
    private void power(GameSurface view,boolean pair,int seat) {
        test.runOnMainSync(() -> {
            InputMap m=new InputMap(view.getWidth(),view.getHeight());
            float x=pair?m.halves[seat].c:m.powerX;
            float y=pair?m.halves[seat].cy:m.powerY;
            long now=SystemClock.uptimeMillis();
            for (int a:new int[]{MotionEvent.ACTION_DOWN,MotionEvent.ACTION_UP}) {
                MotionEvent e=MotionEvent.obtain(now,now+a,a,x,y,0);
                try { view.dispatchTouchEvent(e); } finally { e.recycle(); }
            }
        });
    }
    private int at(Bitmap image,InputMap m,int x,int y) {
        return image.getPixel(m.left+m.width*x/600,m.top+m.height*y/400);
    }
    // Locate the lettering in the two seat labels. A single fixed pixel
    // can land inside a transparent counter at non-integer screen scales.
    private boolean label(Bitmap frame,InputMap m,int x,int y,int width,boolean left) {
        int count=0;
        for (int j=y;j<y+12;++j) for (int i=x;i<x+width;++i) {
            int c=at(frame,m,i,j), r=c>>16&255, g=c>>8&255, b=c&255;
            if (left ? r>130 && g>155 && b<130 : r>165 && g<105 && b<135) ++count;
        }
        return count>=5;
    }
    private boolean rendered(Bitmap frame,boolean settings,String name) {
        InputMap m=new InputMap(frame.getWidth(),frame.getHeight());
        // P1 is locked on Blackfire, P2 is hovering over Terra.
        if (name.equals("local-roster") && (!label(frame,m,348,319,16,true) ||
                !label(frame,m,480,319,16,false) || at(frame,m,182,204)!=0xff000000 ||
                at(frame,m,375,204)!=0xff280005)) return false;
        if ((name.equals("local-versus") || name.equals("local-online")) &&
                (!label(frame,m,81,2,16,true) || !label(frame,m,481,2,38,false))) return false;
        // The movie fires a white burst on the first live tick. Ignore
        // that frame even if the HUD and virtual controls have full color.
        if (name.equals("local-versus") || name.equals("local-online")) {
            int drawn=0;
            for (int y=110;y<250;y+=10) for (int x=90;x<510;x+=12)
                if ((at(frame,m,x,y)&0xffffff)!=0xffffff) ++drawn;
            if (drawn<300) return false;
        }
        boolean panel=at(frame,m,399,51)==0xffbace00 && at(frame,m,100,24)==0xffbace00 &&
                at(frame,m,300,78)==0xfffbff67;
        if (settings || panel) return settings && panel;
        // Exclude gutters, buttons and introductory blank frames. More than
        // 32 red levels catches a 16-bit RGB565 surface in the final picture.
        int w=m.width*3/4,h=m.height*3/4;
        int[] center=new int[w*h];
        frame.getPixels(center,0,w,m.left+m.width/8,m.top+m.height/8,w,h);
        boolean[] seen=new boolean[256];
        int count=0;
        for (int y=0;y<h;y+=5) for (int x=0;x<w;x+=5) {
            int r=(center[y*w+x]>>16)&255;
            if (!seen[r]) { seen[r]=true; ++count; }
        }
        return count>32;
    }
    private void capture(GameSurface view,String name,boolean settings) throws Exception {
        // The compositor can return an earlier buffer even after posting.
        // Copy only this surface and wait for the requested picture.
        Bitmap frame=Bitmap.createBitmap(view.getWidth(),view.getHeight(),Bitmap.Config.ARGB_8888);
        long until=SystemClock.uptimeMillis()+120000;
        while (true) {
            CountDownLatch latch=new CountDownLatch(1);
            int[] status={-1};
            test.runOnMainSync(() -> PixelCopy.request(view,frame,(code)-> {
                status[0]=code;
                latch.countDown();
            },new Handler(Looper.getMainLooper())));
            require(latch.await(30,TimeUnit.SECONDS),"stage copy timeout");
            if (status[0]==PixelCopy.SUCCESS && rendered(frame,settings,name)) break;
            require(SystemClock.uptimeMillis()<until,"missing full-color "+name+" status "+status[0]);
            SystemClock.sleep(440);
        }
        try (FileOutputStream out=new FileOutputStream(new File(external,name+".png"))) {
            require(frame.compress(Bitmap.CompressFormat.PNG,100,out),"stage capture");
        }
        frame.recycle();
    }
    private void digits(String text) {
        for (char c:text.toCharArray()) key(c=='.'?KeyEvent.KEYCODE_PERIOD:KeyEvent.KEYCODE_0+c-'0');
    }
    private void versus(GameSurface view,String peerPort) throws Exception {
        key(KeyEvent.KEYCODE_F8);
        waitFor("versus modes",() -> (view.presentedState()&RuntimeBridge.VERSUS)!=0);
        tap(view,110,126);
        waitFor("two seats",() -> (view.presentedState()&RuntimeBridge.PAIR)!=0);
        tap(view,381,340); tap(view,220,218); tap(view,463,340);
        capture(view,"local-roster",false);
        tap(view,395,218);
        waitFor("two touch controllers",() -> (view.presentedState()&RuntimeBridge.LIVE_ROUND)!=0);
        capture(view,"local-versus",false);
        power(view,true,0);
        power(view,true,1);
        key(KeyEvent.KEYCODE_P);
        waitFor("pause local match",() -> (view.presentedState()&RuntimeBridge.MENU)!=0);
        tap(view,290,266);
        waitFor("leave local match",() -> (view.presentedState()&RuntimeBridge.PAIR)==0);
        if (peerPort!=null) {
            require(peerPort.matches("[0-9]{1,5}"),"local port");
            // Optional loopback peer from bb_room_tests --mobile-host.
            // Only for a disposable emulator with a matching adb reverse.
            tap(view,480,190);
            digits("127.0.0.1");
            tap(view,417,101); digits("424256");
            tap(view,444,138); digits(peerPort);
            tap(view,288,357);
            waitFor("loopback guest selection",() -> (view.presentedState()&RuntimeBridge.PICKING)!=0);
            tap(view,381,340); tap(view,395,218);
            waitFor("online live",() -> (view.presentedState()&RuntimeBridge.LIVE_ROUND)!=0);
            power(view,false,0);
            capture(view,"local-online",false);
            SystemClock.sleep(5000);
            key(KeyEvent.KEYCODE_ESCAPE);
            waitFor("online leave prompt",() -> (view.presentedState()&RuntimeBridge.MENU)!=0);
            tap(view,285,265);
        }
        key(KeyEvent.KEYCODE_ESCAPE);
        waitFor("solo resumed",() -> (view.presentedState()&RuntimeBridge.VERSUS)==0);
    }
    void run(String peerPort) throws Exception {
        File archive=new File(external,"local-test.zip");
        require(archive.isFile(),"supply local-test.zip in the disposable test device");
        Intent result=new Intent().setData(Uri.fromFile(archive));
        // Start at the result of a successful document selection.
        test.runOnMainSync(() -> app.onActivityResult(21,Activity.RESULT_OK,result));
        waitFor("stage after install",() -> content() instanceof GameSurface && content().getWidth()>0);
        require(RuntimeBridge.installed(home.getPath())==7,"both packs should be installed");
        GameSurface[] view={null};
        test.runOnMainSync(() -> view[0]=(GameSurface)content());
        BooleanSupplier menu=() -> (view[0].presentedState()&RuntimeBridge.MENU)!=0;
        waitFor("first frame",() -> (view[0].presentedState()&RuntimeBridge.HD)!=0);
        capture(view[0],"local-stage",false);
        versus(view[0],peerPort);
        key(KeyEvent.KEYCODE_BUTTON_THUMBR);
        waitFor("controller menu",menu);
        capture(view[0],"local-settings",true);
        tap(view[0],310,236); // side panels
        waitFor("touch to black",() -> (view[0].presentedState()&RuntimeBridge.PANELS)==0);
        tap(view[0],310,236);
        waitFor("touch to skyline",() -> (view[0].presentedState()&RuntimeBridge.PANELS)!=0);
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
        test.runOnMainSync(() -> view[0]=(GameSurface)content());
        waitFor("original presentation",() ->
                (view[0].presentedState()&(RuntimeBridge.READY|RuntimeBridge.HD))==RuntimeBridge.READY);
        capture(view[0],"local-original",false);
    }
}
