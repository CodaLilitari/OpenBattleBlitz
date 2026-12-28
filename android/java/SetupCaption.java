package io.github.codalilitari.openbattleblitz;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;
import android.text.SpannableString;
import android.text.Spanned;
import android.text.style.ReplacementSpan;
import java.nio.ByteBuffer;

/** Setup runs before the movie can supply lettering. Keep the real label
 * on the native control for accessibility, wrapping and text scaling. */
final class SetupCaption extends ReplacementSpan {
    private static final int PITCH=32, HEIGHT=56;
    private static final Bitmap sheet=load();
    private final Rect src=new Rect();
    private final RectF dst=new RectF();

    private static Bitmap load() {
        Bitmap result=Bitmap.createBitmap(PITCH,HEIGHT*('Z'-' '+1),Bitmap.Config.ALPHA_8);
        byte[] ink=RuntimeBridge.setupInk();
        if (ink==null || result.getByteCount()!=ink.length) return null;
        result.copyPixelsFromBuffer(ByteBuffer.wrap(ink));
        return result;
    }

    static CharSequence style(String text) {
        if (sheet==null) return text;
        SpannableString shown=new SpannableString(text);
        for (int start=0; start<text.length();) {
            int end=text.indexOf(' ',start);
            if (end<0) end=text.length();
            if (start<end)
                shown.setSpan(new SetupCaption(),start,end,Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
            start=end+1;
        }
        return shown;
    }

    // The one-stem letters leave extra space in a fixed advance.
    // The player's HUD keeps fixed cells for alignment. These phrases
    // do not have a neighbouring score or a control column.
    private static float advance(char c) {
        return c=='I' || c=='i' || c=='1' || c=='.' ? .36f : .56f;
    }

    @Override public int getSize(Paint p,CharSequence text,int start,int end,Paint.FontMetricsInt fm) {
        if (fm!=null) p.getFontMetricsInt(fm);
        float width=0;
        for (int i=start;i<end;i++) width+=advance(text.charAt(i));
        return Math.round(width*p.getTextSize());
    }

    @Override public void draw(Canvas canvas,CharSequence text,int start,int end,
                               float x,int top,int y,int bottom,Paint p) {
        if (sheet==null) return;
        float h=p.getTextSize()*.93f, width=p.getTextSize()*.56f;
        float cy=y+(p.descent()+p.ascent())*.5f;
        boolean filter=p.isFilterBitmap();
        p.setFilterBitmap(true);
        for (int i=start;i<end;i++) {
            int code=Character.toUpperCase(text.charAt(i));
            float step=advance(text.charAt(i))*p.getTextSize();
            float left=x+(step-width)*.5f;
            x+=step;
            if (code<' ' || code>'Z') continue;
            int v=(code-' ')*HEIGHT;
            src.set(0,v,PITCH,v+HEIGHT);
            dst.set(left,cy-.5f*h,left+width,cy+.5f*h);
            canvas.drawBitmap(sheet,src,dst,p);
        }
        p.setFilterBitmap(filter);
    }
}
