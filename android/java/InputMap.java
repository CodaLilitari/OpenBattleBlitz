package io.github.codalilitari.openbattleblitz;

import java.util.HashMap;

/** One coordinate system for the rendered stage, touch routing and hit tests. */
final class InputMap {
    final int width,height,top,left;
    final float dpadX,padY,r,punchX,kickX,powerX,powerY,pauseX,settingsX,topY;
    final Half[] halves=new Half[2];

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
        powerX=(punchX+kickX)*.5f;
        powerY=padY-2.16f*r;
        for (int i=0;i<2;++i) halves[i]=new Half(w,top+height,height,i);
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

    static final class Half {
        final float r,left,y,z,x,c,cy;
        Half(int width,int bottom,int height,int side) {
            r=Math.min(width/20.5f,height*.064f);
            float end=(side+1)*width*.5f;
            left=side*width*.5f+2.4f*r;
            y=bottom-2.2f*r;
            x=end-1.43f*r;
            z=x-2.51f*r;
            c=(x+z)*.5f;
            cy=y-2.1f*r;
        }
    }
    boolean onStick(float x,float y,boolean pair) {
        if (!pair) return onStick(x,y);
        for (Half m:halves) if (near(x,y,m.left,m.y,2.2f*m.r/r)) return true;
        return false;
    }
    int pairedButton(float x,float y) {
        if (near(x,y,pauseX,topY,1)) return 64;
        if (near(x,y,settingsX,topY,1)) return 256;
        for (int i=0;i<2;++i) {
            Half h=halves[i];
            float scale=h.r/r;
            int shift=i*10;
            if (near(x,y,h.z,h.y,1.18f*scale)) return 16<<shift;
            if (near(x,y,h.x,h.y,1.18f*scale)) return 32<<shift;
            if (near(x,y,h.c,h.cy,1.18f*scale)) return 512<<shift;
            if (near(x,y,h.left,h.y,2.2f*scale)) return direction(x-h.left,y-h.y,h.r)<<shift;
        }
        return 0;
    }
    private static int direction(float dx,float dy,float r) {
        int horizontal=Math.abs(dx)<Math.max(.36f*r,.45f*Math.abs(dy))?0:dx<0?1:2;
        int vertical=Math.abs(dy)<Math.max(.36f*r,.45f*Math.abs(dx))?0:dy<0?8:4;
        return horizontal | vertical;
    }

    // Keep aliases and hardware devices independent. Keys and the analog
    // axes (slot -1) can all contribute to the same direction.
    static final class Devices {
        private final HashMap<Integer,HashMap<Integer,Integer>> held=new HashMap<>();
        // A released key does not release ownership of a seat. Only an
        // actual disconnect or a focus reset frees that controller.
        private final Integer[] seats=new Integer[2];
        void set(int id,int slot,int bits) {
            if (bits!=0) {
                if (!Integer.valueOf(id).equals(seats[0]) && !Integer.valueOf(id).equals(seats[1])) {
                    if (seats[0]==null) seats[0]=id;
                    else if (seats[1]==null) seats[1]=id;
                }
                held.computeIfAbsent(id,k->new HashMap<>()).put(slot,bits);
            }
            else {
                HashMap<Integer,Integer> pad=held.get(id);
                if (pad!=null) {
                    pad.remove(slot);
                    if (pad.isEmpty()) held.remove(id);
                }
            }
        }
        void remove(int id) {
            held.remove(id);
            for (int i=0;i<2;++i) if (Integer.valueOf(id).equals(seats[i])) seats[i]=null;
        }
        void clear() { held.clear(); seats[0]=seats[1]=null; }
        int state(boolean paired) {
            if (!paired) return state();
            int bits=0;
            for (int i=0;i<2;++i) {
                HashMap<Integer,Integer> pad=held.get(seats[i]);
                if (pad!=null) for (int value:pad.values()) bits|=value<<(10*i);
            }
            return bits;
        }
        int state() {
            int bits=0;
            for (HashMap<Integer,Integer> pad:held.values())
                for (int value:pad.values()) bits|=value;
            return bits;
        }
    }
    int button(float x,float y) { return button(x,y,false); }
    int button(float x,float y,boolean versus) {
        if (versus && near(x,y,powerX,powerY,1.14f)) return 512;
        if (near(x,y,settingsX,topY,1)) return 256;
        if (near(x,y,pauseX,topY,1)) return 64;
        if (near(x,y,punchX,padY,1.18f)) return 16;
        if (near(x,y,kickX,padY,1.18f)) return 32;
        if (onStick(x,y)) return direction(x-dpadX,y-padY,r);
        return 0;
    }
}
