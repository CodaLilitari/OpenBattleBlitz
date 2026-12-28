package io.github.codalilitari.openbattleblitz;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.PixelFormat;
import android.graphics.Rect;
import android.graphics.RectF;
import java.nio.ByteBuffer;
import android.os.SystemClock;
import android.hardware.input.InputManager;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

import java.util.concurrent.ConcurrentLinkedQueue;
import static io.github.codalilitari.openbattleblitz.RuntimeBridge.*;

final class GameSurface extends SurfaceView implements SurfaceHolder.Callback, InputManager.InputDeviceListener {
    private final BattleActivity host;
    private final long player;
    private final ConcurrentLinkedQueue<Runnable> queue=new ConcurrentLinkedQueue<>();
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Bitmap[] stage={bitmap(600,400),bitmap(1200,800)};
    private final Bitmap[] margins={bitmap(96,400),bitmap(96,400)};
    private static final String TOUCH_KEYS="ZXCP12I";
    private final Bitmap ink=Bitmap.createBitmap(28,56*TOUCH_KEYS.length(),Bitmap.Config.ALPHA_8);
    private final Rect source=new Rect();
    private final RectF target=new RectF();
    private final InputMap.Devices pads=new InputMap.Devices();
    private final InputManager devices;
    private volatile int state;
    private volatile boolean running;
    private Thread worker;
    private boolean visible, surface, closed;
    private int pointing=-1, screen;
    private volatile int lastMask;
    private volatile String status;
    private boolean auto;
    private static Bitmap bitmap(int w,int h) { return Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888); }

    GameSurface(BattleActivity host,long player) {
        super(host);
        this.host=host;
        this.player=player;
        devices=host.getSystemService(InputManager.class);
        RuntimeBridge.panel(false,margins[0]);
        RuntimeBridge.panel(true,margins[1]);
        ink.copyPixelsFromBuffer(ByteBuffer.wrap(RuntimeBridge.touchInk(player)));
        setKeepScreenOn(true);
        setFocusableInTouchMode(true);
        // Older SurfaceView defaults can quantize the composed frame to RGB565.
        getHolder().setFormat(PixelFormat.RGBA_8888);
        getHolder().addCallback(this);
        auto=RuntimeBridge.automatic(player);
        if (auto) host.check(false);
    }
    int presentedState() { return state; }
    void update(String s) { status=s; }
    @Override public void onInputDeviceAdded(int id) {}
    @Override public void onInputDeviceChanged(int id) {}
    @Override public void onInputDeviceRemoved(int id) {
        pads.remove(id);
        sendPad(SystemClock.uptimeMillis());
    }
    public void surfaceCreated(SurfaceHolder h) { surface=true; reconcile(); }
    public void surfaceChanged(SurfaceHolder h,int format,int w,int height) {}
    public void surfaceDestroyed(SurfaceHolder h) { surface=false; reconcile(); }
    void foreground(boolean on) { visible=on; reconcile(); }
    void dispose() {
        if (closed) return;
        closed=true; reconcile();
        RuntimeBridge.close(player);
    }
    private void reconcile() {
        if (surface && visible && !closed) {
            if (worker!=null) return;
            devices.registerInputDeviceListener(this,null);
            running=true;
            worker=new Thread(this::loop,"Blitz stage");
            worker.start();
        } else if (worker!=null) {
            running=false;
            GameAudio.finish(worker);
            worker=null;
            devices.unregisterInputDeviceListener(this);
            pads.clear(); pointing=-1;
            screen=lastMask=0;
            queue.clear();
        }
    }

    private void loop() {
        GameAudio audio=new GameAudio(player);
        try {
            boolean real=audio.prepare();
            RuntimeBridge.focus(player,true,real,SystemClock.uptimeMillis());
            if (real) audio.begin();
            String last=null;
            while (running) {
                if (real && !audio.alive()) {
                    audio.stop();
                    real=false;
                    RuntimeBridge.focus(player,true,false,SystemClock.uptimeMillis());
                }
                Runnable e;
                while ((e=queue.poll())!=null) e.run();
                if (status!=null && !status.equals(last)) {
                    last=status;
                    RuntimeBridge.updateText(player,last);
                }
                int flags=step(player,SystemClock.uptimeMillis());
                if ((flags&READY)==0) { SystemClock.sleep(2); continue; }
                if ((flags&QUIT)!=0) { post(host::endSession); break; }
                boolean next=(flags&AUTOMATIC)!=0;
                if ((flags&CHECK)!=0) post(() -> host.check(true));
                else if (next && !auto) post(() -> host.check(false));
                auto=next;
                Bitmap image=stage[flags&HD];
                RuntimeBridge.draw(player,image);
                Canvas c=getHolder().lockCanvas();
                if (c!=null) {
                    try { present(c,image,flags); }
                    finally { getHolder().unlockCanvasAndPost(c); }
                    // Route input against the last posted frame.
                    boolean seatsChanged=((state^flags)&PAIR)!=0;
                    state=flags;
                    if (seatsChanged) post(() -> {
                        screen=0;
                        sendPad(SystemClock.uptimeMillis());
                    });
                }
            }
        } catch (RuntimeException problem) {
            if (running) post(() -> host.playerError(problem));
        } finally {
            audio.stop();
            RuntimeBridge.focus(player,false,false,SystemClock.uptimeMillis());
        }
    }

    private void present(Canvas c,Bitmap frame,int flags) {
        int w=c.getWidth(), h=c.getHeight();
        InputMap m=new InputMap(w,h);
        c.drawColor(Color.BLACK);
        paint.setAlpha(255);
        paint.setFilterBitmap((flags&SMOOTH)!=0);
        if ((flags&PANELS)!=0 && m.left>0) {
            c.drawBitmap(margins[0],null,new Rect(0,m.top,m.left,m.top+m.height),paint);
            c.drawBitmap(margins[1],null,new Rect(m.left+m.width,m.top,w,m.top+m.height),paint);
        }
        c.drawBitmap(frame,null,new Rect(m.left,m.top,m.left+m.width,m.top+m.height),paint);
        paint.setFilterBitmap(true);
        if ((flags&MENU)==0) {
            if ((flags&TOUCH)!=0 && (flags&FIGHT)!=0) {
                button(c,m.pauseX,m.topY,.83f*m.r,"II",64);
                if ((flags&PAIR)!=0) {
                    for (int i=0;i<2;++i) {
                        InputMap.Half p=m.halves[i];
                        int shift=i*10;
                        directions(c,p.left,p.y,p.r,shift);
                        button(c,p.z,p.y,p.r,"Z",16<<shift);
                        button(c,p.x,p.y,p.r,"X",32<<shift);
                        button(c,p.c,p.cy,p.r,"C",512<<shift);
                        paint.setColor(i==0?0xffe6f249:0xffff4856);
                        letters(c,p.left,p.y,.76f*p.r,i==0?"P1":"P2");
                    }
                } else {
                    directions(c,m.dpadX,m.padY,m.r,0);
                    button(c,m.punchX,m.padY,1.07f*m.r,"Z",16);
                    button(c,m.kickX,m.padY,1.07f*m.r,"X",32);
                    if ((flags&VERSUS)!=0) button(c,m.powerX,m.powerY,m.r,"C",512);
                }
            }
            button(c,m.settingsX,m.topY,.83f*m.r,"...",256);
        }
    }
    private void directions(Canvas c,float x,float y,float r,int shift) {
        button(c,x-r,y,.88f*r,"<",1<<shift);
        button(c,x+r,y,.88f*r,">",2<<shift);
        button(c,x,y+r,.88f*r,"v",4<<shift);
        button(c,x,y-r,.88f*r,"^",8<<shift);
    }
    private void letters(Canvas c,float x,float y,float h,String text) {
        float advance=.59f*h;
        x-=(text.length()-1)*advance/2;
        for (int j=0;j<text.length();++j,x+=advance) {
            int top=56*TOUCH_KEYS.indexOf(text.charAt(j));
            source.set(0,top,28,top+56);
            target.set(x-.25f*h,y-.5f*h,x+.25f*h,y+.5f*h);
            c.drawBitmap(ink,source,target,paint);
        }
    }
    private void button(Canvas c,float x,float y,float r,String label,int bit) {
        boolean pressed=(lastMask&bit)!=0;
        paint.setStyle(Paint.Style.FILL);
        paint.setColor(pressed?0xfffbff67:0x9c0c1005);
        c.drawCircle(x,y,r,paint);
        paint.setColor(pressed?0xff040503:0xe5f6fae0);
        paint.setStyle(Paint.Style.STROKE);
        paint.setStrokeWidth(r*.065f);
        c.drawCircle(x,y,r,paint);
        paint.setStyle(Paint.Style.FILL);
        if (label.equals("...")) {
            for (int i=-1;i<=1;++i) c.drawCircle(x+i*r*.4f,y,.102f*r,paint);
        } else if (label.equals("<") || label.equals(">") || label.equals("v") || label.equals("^")) {
            int dx=label.equals("<")?-1:label.equals(">")?1:0;
            int dy=label.equals("^")?-1:label.equals("v")?1:0;
            paint.setStrokeWidth(.15f*r);
            for (int sign=-1;sign<=1;sign+=2)
                c.drawLine(x+(.26f*dx)*r,y+(.26f*dy)*r,
                           x+(-.17f*dx+sign*.33f*dy)*r,y+(-.17f*dy+sign*.33f*dx)*r,paint);
        } else letters(c,x,y,r,label);
    }

    private void event(int kind,int a,int b,long time) {
        if (running) queue.add(() -> RuntimeBridge.input(player,kind,a,b,time));
    }
    private void sendPad(long now) {
        int mask=pads.state((state&PAIR)!=0)|screen;
        if (mask!=lastMask) { event(3,mask,0,now); lastMask=mask; }
    }
    void back() {
        int key=(state&MENU)!=0?53:240;
        event(4,key,1,SystemClock.uptimeMillis());
        event(4,key,0,SystemClock.uptimeMillis());
    }
    @Override public boolean onTouchEvent(MotionEvent e) {
        InputMap m=new InputMap(getWidth(),getHeight());
        int change=e.getActionMasked(), index=e.getActionIndex();
        long time=e.getEventTime();
        if (change==MotionEvent.ACTION_CANCEL) {
            if (pointing!=-1) event(2,-1,-1,time);
            pointing=-1; screen=0; sendPad(time); return true;
        }
        boolean end=change==MotionEvent.ACTION_UP || change==MotionEvent.ACTION_POINTER_UP;
        boolean begin=change==MotionEvent.ACTION_DOWN || change==MotionEvent.ACTION_POINTER_DOWN;
        int flags=state;
        screen=0;
        for (int i=0;i<e.getPointerCount();++i) {
            boolean up=i==index && end;
            float x=e.getX(i),y=e.getY(i);
            int id=e.getPointerId(i);
            boolean pair=(flags&PAIR)!=0;
            int button=pair?m.pairedButton(x,y):m.button(x,y,(flags&VERSUS)!=0);
            if ((flags&MENU)!=0) button=0;
            else if ((flags&TOUCH)==0 || (flags&FIGHT)==0) button&=256;
            boolean neutral=(flags&(MENU|TOUCH|FIGHT))==(TOUCH|FIGHT) && m.onStick(x,y,pair);
            if (begin && i==index && pointing<0 && button==0 && !neutral) pointing=id;
            if (id==pointing) {
                int sx=m.stageX(x), sy=m.stageY(y);
                if (sx<0 || sy<0) sx=sy=-1;
                event(0,sx,sy,time);
                if (begin && i==index) event(1,sx,sy,time);
                if (up) { event(2,sx,sy,time); pointing=-1; }
            } else if (!up) screen|=button;
        }
        sendPad(time);
        return true;
    }

    static int padBit(int key) {
        switch (key) {
        case KeyEvent.KEYCODE_DPAD_LEFT: return 1;
        case KeyEvent.KEYCODE_DPAD_RIGHT: return 2;
        case KeyEvent.KEYCODE_DPAD_DOWN: case KeyEvent.KEYCODE_BUTTON_L1: case KeyEvent.KEYCODE_BUTTON_R1: return 4;
        case KeyEvent.KEYCODE_DPAD_UP: return 8;
        case KeyEvent.KEYCODE_DPAD_CENTER: case KeyEvent.KEYCODE_BUTTON_A: case KeyEvent.KEYCODE_BUTTON_X: return 16;
        case KeyEvent.KEYCODE_BUTTON_B: case KeyEvent.KEYCODE_BUTTON_Y: return 32;
        case KeyEvent.KEYCODE_BUTTON_START: return 64;
        case KeyEvent.KEYCODE_BUTTON_SELECT: return 128;
        case KeyEvent.KEYCODE_BUTTON_THUMBR: return 256;
        case KeyEvent.KEYCODE_BUTTON_L2: case KeyEvent.KEYCODE_BUTTON_R2: return 512;
        default: return 0;
        }
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        boolean down=e.getAction()==KeyEvent.ACTION_DOWN;
        if (!down && e.getAction()!=KeyEvent.ACTION_UP) return super.dispatchKeyEvent(e);
        int key=e.getKeyCode();
        boolean pad=e.isFromSource(InputDevice.SOURCE_GAMEPAD) || e.isFromSource(InputDevice.SOURCE_JOYSTICK);
        if (padBit(key)!=0 && (pad || key<KeyEvent.KEYCODE_DPAD_UP ||
                key>KeyEvent.KEYCODE_DPAD_RIGHT || !e.isFromSource(InputDevice.SOURCE_KEYBOARD))) {
            pads.set(e.getDeviceId(),key,down?padBit(key):0);
            sendPad(e.getEventTime());
            return true;
        }
        int code;
        if (key>=KeyEvent.KEYCODE_A && key<=KeyEvent.KEYCODE_Z) {
            int[] letters={0,11,8,2,14,3,5,4,34,38,40,37,46,45,31,35,12,15,1,17,32,9,13,7,16,6};
            code=letters[key-KeyEvent.KEYCODE_A];
        } else if (key>=KeyEvent.KEYCODE_0 && key<=KeyEvent.KEYCODE_9) {
            int[] digits={29,18,19,20,21,23,22,26,28,25};
            code=digits[key-KeyEvent.KEYCODE_0];
        } else switch (key) {
        case KeyEvent.KEYCODE_F8: code=241; break;
        case KeyEvent.KEYCODE_PERIOD: code=47; break;
        case KeyEvent.KEYCODE_MINUS: code=27; break;
        case KeyEvent.KEYCODE_DEL: code=51; break;
        case KeyEvent.KEYCODE_DPAD_LEFT: code=123; break;
        case KeyEvent.KEYCODE_DPAD_RIGHT: code=124; break;
        case KeyEvent.KEYCODE_DPAD_DOWN: code=125; break;
        case KeyEvent.KEYCODE_DPAD_UP: code=126; break;
        case KeyEvent.KEYCODE_ENTER: code=36; break;
        case KeyEvent.KEYCODE_TAB: code=48; break;
        case KeyEvent.KEYCODE_SPACE: code=49; break;
        case KeyEvent.KEYCODE_ESCAPE: code=53; break;
        case KeyEvent.KEYCODE_F10: case KeyEvent.KEYCODE_MENU: code=240; break;
        default: return super.dispatchKeyEvent(e);
        }
        if (e.getRepeatCount()==0) event(4,code,down?1:0,e.getEventTime());
        return true;
    }
    @Override public boolean onGenericMotionEvent(MotionEvent e) {
        if (!e.isFromSource(InputDevice.SOURCE_JOYSTICK)) return super.onGenericMotionEvent(e);
        float x=e.getAxisValue(MotionEvent.AXIS_X), y=e.getAxisValue(MotionEvent.AXIS_Y);
        float hx=e.getAxisValue(MotionEvent.AXIS_HAT_X), hy=e.getAxisValue(MotionEvent.AXIS_HAT_Y);
        int stick=(x<-.31f || hx<0?1:0)|(x>.31f || hx>0?2:0)|(y>.31f || hy>0?4:0)|(y<-.31f || hy<0?8:0);
        if (e.getAxisValue(MotionEvent.AXIS_LTRIGGER)>.5f || e.getAxisValue(MotionEvent.AXIS_RTRIGGER)>.5f ||
            e.getAxisValue(MotionEvent.AXIS_GAS)>.5f || e.getAxisValue(MotionEvent.AXIS_BRAKE)>.5f) stick|=512;
        pads.set(e.getDeviceId(),-1,stick);
        sendPad(e.getEventTime());
        return true;
    }
}
