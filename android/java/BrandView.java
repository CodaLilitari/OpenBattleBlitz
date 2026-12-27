package io.github.codalilitari.openbattleblitz;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Shader;
import android.graphics.Typeface;
import android.view.View;

final class BrandView extends View {
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
    BrandView(Context context) {
        super(context);
        setContentDescription("OpenBattleBlitz");
    }
    private void label(Canvas c,String text,float size,float x,float y,int color) {
        paint.setTextSize(size);
        paint.setColor(color);
        c.drawText(text,x,y,paint);
    }
    @Override protected void onDraw(Canvas c) {
        int w=getWidth(), h=getHeight();
        if (w==0 || h==0) return;
        float scale=Math.min(w/300f,h/370f);
        paint.setShader(new LinearGradient(0,0,w,h,0xff0c1d36,0xff106877,Shader.TileMode.CLAMP));
        c.drawRect(0,0,w,h,paint);
        paint.setShader(null);
        c.save();
        c.translate((w-300*scale)/2,(h-370*scale)/2);
        c.scale(scale,scale);
        paint.setColor(0x3120dac3);
        for (int i=-150;i<510;i+=11) for (int y=-60;y<420;y+=11)
            c.drawCircle(i,y,1.8f,paint);
        Path bolt=new Path();
        bolt.moveTo(210,0); bolt.lineTo(92,123); bolt.lineTo(147,123);
        bolt.lineTo(29,349); bolt.lineTo(245,143); bolt.lineTo(159,143); bolt.close();
        paint.setColor(0xff159491); c.drawPath(bolt,paint);
        c.save(); c.rotate(-6,150,185);
        paint.setTypeface(Typeface.create("sans-serif-black",Typeface.BOLD_ITALIC));
        paint.setColor(0xff55e9cd);
        c.drawRect(36,68,135,96,paint);
        label(c,"O P E N",19,49,89,0xff081626);
        label(c,"BATTLE",63,31,162,0xff07192e);
        label(c,"BATTLE",63,27,156,0xfff5fbfc);
        label(c,"BLITZ",76,39,232,0xff07192e);
        label(c,"BLITZ",76,35,226,0xffffd04c);
        c.restore();
        for (int i=-8;i<19;++i) {
            int x=i*28,y=290+Math.abs(i*53%76);
            paint.setColor(0xff09192e);
            c.drawRect(x,y,x+30,720,paint);
            c.drawRect(x+3,y-9,x+12,y,paint);
            for (int j=0;j<3;++j) for (int k=0;k<6;k++) {
                paint.setColor((i*j+k)%6==1?0xffffcc5a:0xff1b4960);
                c.drawRect(x+4+7*j,y+6+8*k,x+7+7*j,y+10+8*k,paint);
            }
        }
        c.restore();
    }
}
