package io.github.codalilitari.openbattleblitz;

import android.graphics.Bitmap;

final class RuntimeBridge {
    static { System.loadLibrary("blitz"); }
    static final int HD=1, PANELS=2, SMOOTH=4, TOUCH=8, FIGHT=16, MENU=32, QUIT=64,
                     AUTOMATIC=128, CHECK=256, READY=512, VERSUS=1024, PAIR=2048, PICKING=4096, LIVE_ROUND=8192;
    interface Progress { void report(int percent); }

    static native int installed(String dir);
    static native void install(String dir,String zip,boolean picture,boolean audio,Progress progress);
    static native long open(String dir);
    static native void close(long p);
    static native void focus(long p,boolean on,boolean audio,long time);
    static native void input(long p,int kind,int x,int y,long time);
    static native int step(long p,long time);
    static native void draw(long p,Bitmap bitmap);
    static native byte[] setupInk();
    static native byte[] touchInk(long p);
    static native void panel(boolean right,Bitmap bitmap);
    static native void mix(long p,short[] samples);
    static native void updateText(long p,String status);
    static native boolean automatic(long p);
}
