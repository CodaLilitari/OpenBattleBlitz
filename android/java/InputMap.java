package io.github.codalilitari.openbattleblitz;

import java.util.HashMap;

/** One coordinate system for the rendered stage, touch routing and hit tests. */
final class InputMap {
    final int width,height,top,left;
    final float dpadX,padY,r,punchX,kickX,pauseX,settingsX,topY;

    InputMap(int w,int h) {
        width=Math.max(1,Math.min(w,h*3/2));
        height=Math.max(1,Math.min(h,w*2/3));
        left=(w-width)/2;
        top=(h-height)/2;
        r=height*.076f;
        dpadX=Math.max(2.3f*r,left*.5f);
        padY=top+height-2.5f*r;
        kickX=w-1.5f*r;
        punchX=kickX-2.4f*r;
        topY=top+1.15f*r;
        pauseX=1.3f*r;
        settingsX=w-pauseX;
    }
    int stageX(float x) { return x<left || x>=left+width ? -1 : (int)((x-left)*600/width); }
    int stageY(float y) { return y<top || y>=top+height ? -1 : (int)((y-top)*400/height); }
    boolean near(float x,float y,float cx,float cy,float size) {
        float a=x-cx,b=y-cy;
        return a*a+b*b<=r*r*size*size;
    }
    // Touching the neutral center must still acquire the direction pad.
    boolean onStick(float x,float y) { return near(x,y,dpadX,padY,2.2f); }

    // Keep aliases and hardware devices independent. Keys and the analog
    // axes (slot -1) can all contribute to the same direction.
    static final class Devices {
        private final HashMap<Integer,HashMap<Integer,Integer>> held=new HashMap<>();
        void set(int id,int slot,int bits) {
            if (bits!=0) held.computeIfAbsent(id,k->new HashMap<>()).put(slot,bits);
            else {
                HashMap<Integer,Integer> pad=held.get(id);
                if (pad!=null) {
                    pad.remove(slot);
                    if (pad.isEmpty()) held.remove(id);
                }
            }
        }
        void remove(int id) { held.remove(id); }
        void clear() { held.clear(); }
        int state() {
            int bits=0;
            for (HashMap<Integer,Integer> pad:held.values())
                for (int value:pad.values()) bits|=value;
            return bits;
        }
    }
    int button(float x,float y) {
        if (near(x,y,settingsX,topY,1)) return 256;
        if (near(x,y,pauseX,topY,1)) return 64;
        if (near(x,y,punchX,padY,1.18f)) return 16;
        if (near(x,y,kickX,padY,1.18f)) return 32;
        if (onStick(x,y)) {
            float dx=x-dpadX,dy=y-padY;
            int horizontal=Math.abs(dx)<Math.max(.36f*r,.45f*Math.abs(dy))?0:dx<0?1:2;
            int vertical=Math.abs(dy)<Math.max(.36f*r,.45f*Math.abs(dx))?0:dy<0?8:4;
            return horizontal | vertical;
        }
        return 0;
    }
}
