package io.github.codalilitari.openbattleblitz;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Shader;
import android.view.View;

final class BrandView extends View {
    private final Paint paint=new Paint(Paint.ANTI_ALIAS_FLAG);
    BrandView(Context context) {
        super(context);
        setContentDescription("OpenBattleBlitz");
    }
    // Stacked, tall variant of the hand-cut desktop wordmark. A path
    // handles both the outer edge and its counters on every Android font.
    private static void contour(Path p,int x,int... xy) {
        p.moveTo(x+xy[0],xy[1]);
        for (int i=2;i<xy.length;i+=2) p.lineTo(x+xy[i],xy[i+1]);
        p.close();
    }
    private static Path word(String name) {
        Path p=new Path();
        p.setFillType(Path.FillType.EVEN_ODD);
        int x=0;
        for (char ch:name.toCharArray()) {
            switch(ch) {
                case 'B':
                    contour(p,x,0,0,26,0,33,7,33,19,28,23,34,28,34,41,27,48,0,48);
                    contour(p,x,12,9,22,9,22,19,12,19);
                    contour(p,x,12,28,23,28,23,39,12,39);
                    break;
                case 'A':
                    contour(p,x,0,48,0,8,8,0,28,0,35,7,35,48,23,48,23,33,12,33,12,48);
                    contour(p,x,12,10,23,10,23,23,12,23);
                    break;
                case 'T':
                    contour(p,x,0,0,35,0,35,11,24,11,24,48,11,48,11,11,0,11);
                    break;
                case 'L':
                    contour(p,x,0,0,13,0,13,37,32,37,32,48,0,48);
                    x-=3;
                    break;
                case 'E':
                    contour(p,x,0,0,33,0,33,10,12,10,12,19,29,19,29,29,12,29,12,38,33,38,33,48,0,48);
                    break;
                case 'I':
                    contour(p,x,0,0,13,0,13,48,0,48);
                    x-=22;
                    break;
                case 'Z':
                    contour(p,x,0,0,36,0,36,10,15,38,36,38,36,48,0,48,0,38,21,10,0,10);
                    break;
            }
            x+=39;
        }
        return p;
    }
    private final SetupCaption open=new SetupCaption();
    private final Path battle=word("BATTLE"), blitz=word("BLITZ");
    private void title(Canvas c,Path p,float y,float sx,float sy,int color,int edge) {
        c.save();
        c.translate(37,y);
        c.skew(-.12f,0);
        c.scale(sx,sy);
        paint.setColor(0xff071528);
        c.translate(4,5); c.drawPath(p,paint);
        paint.setColor(edge);
        c.translate(-3,-2); c.drawPath(p,paint);
        paint.setColor(color);
        c.translate(-1,-3); c.drawPath(p,paint);
        c.restore();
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
        c.save(); c.rotate(-5,150,185);
        paint.setColor(0xff55e9cd);
        c.drawRect(39,65,121,90,paint);
        paint.setColor(0xff081626);
        paint.setTextSize(18);
        open.draw(c,"O P E N",0,7,45,65,84,90,paint);
        title(c,battle,97,1,1.25f,0xfff5fbfc,0xff34789b);
        title(c,blitz,167,1.37f,1.5f,0xffffd04c,0xffe66042);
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
