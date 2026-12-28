package io.github.codalilitari.openbattleblitz;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.media.AudioManager;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class BattleActivity extends Activity {
    private static final int ZIP=21, NAVY=0xff081729, MINT=0xff50e4ce, WHITE=0xffeffafa;
    private final ExecutorService tasks=Executors.newSingleThreadExecutor();
    private File data;
    private Updates updates;
    private GameSurface game;
    private LinearLayout card;
    private TextView message;
    private Switch picture,sound;
    private ProgressBar progress;
    private Button choose, play;
    private boolean busy, resumed;
    private int installed;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        setVolumeControlStream(AudioManager.STREAM_MUSIC);
        data=new File(getFilesDir(),"blitz");
        updates=new Updates(this);
        immersive();
        home();
        if (saved!=null) {
            picture.setChecked(saved.getBoolean("picture",true));
            sound.setChecked(saved.getBoolean("sound",true));
        }
    }
    @Override protected void onSaveInstanceState(Bundle state) {
        state.putBoolean("picture",picture.isChecked());
        state.putBoolean("sound",sound.isChecked());
        super.onSaveInstanceState(state);
    }
    private void immersive() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_FULLSCREEN |
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }
    @Override public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) immersive();
        if (game!=null) game.foreground(resumed && hasFocus);
    }
    @Override protected void onResume() {
        super.onResume();
        resumed=true;
        if (game!=null) game.foreground(hasWindowFocus());
        updates.resume();
    }
    @Override protected void onPause() {
        resumed=false;
        if (game!=null) game.foreground(false);
        super.onPause();
    }
    @Override protected void onDestroy() {
        if (game!=null) game.dispose();
        tasks.shutdownNow();
        updates.close();
        super.onDestroy();
    }
    @Override public void onBackPressed() {
        if (game!=null) game.back();
        else if (!busy) super.onBackPressed();
    }

    private int dp(int value) { return Math.round(getResources().getDisplayMetrics().density*value); }
    private LinearLayout.LayoutParams line(int height) {
        return new LinearLayout.LayoutParams(-1,height<0?height:dp(height));
    }
    private TextView label(String text,int size,int color,boolean bold) {
        TextView v=new TextView(this);
        v.setText(bold?SetupCaption.style(text):text);
        v.setTextColor(color);
        v.setTextSize(size);
        if (bold) v.setTypeface(Typeface.DEFAULT_BOLD);
        card.addView(v,line(-2));
        return v;
    }
    private Switch option(String tag,String name,boolean on) {
        Switch v=new Switch(this);
        v.setText(SetupCaption.style(name));
        v.setTag(tag);
        v.setTextColor(WHITE);
        v.setTextSize(15);
        v.setChecked(on);
        v.setPadding(dp(4),0,dp(6),0);
        v.setTrackTintList(android.content.res.ColorStateList.valueOf(0xff346074));
        v.setThumbTintList(new android.content.res.ColorStateList(
            new int[][]{new int[]{android.R.attr.state_checked},new int[]{}},new int[]{MINT,0xffbfccd7}));
        card.addView(v,line(48));
        return v;
    }
    private Button action(String tag,String name,int fill,int color) {
        Button b=new Button(this);
        b.setAllCaps(false);
        b.setText(SetupCaption.style(name));
        b.setTag(tag);
        b.setTextSize(15);
        b.setTextColor(color);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        GradientDrawable shape=new GradientDrawable();
        shape.setColor(fill);
        shape.setCornerRadius(dp(6));
        b.setBackground(new android.graphics.drawable.RippleDrawable(
            android.content.res.ColorStateList.valueOf(0x66467689),shape,null));
        LinearLayout.LayoutParams row=line(48);
        row.topMargin=dp(6);
        b.setOnFocusChangeListener((v,on)->shape.setStroke(on?dp(3):0,0xffffffff));
        card.addView(b,row);
        return b;
    }
    private void home() {
        installed=RuntimeBridge.installed(data.getPath());
        boolean ready=(installed&4)!=0;
        boolean repair=(installed&8)!=0;
        LinearLayout layout=new LinearLayout(this);
        layout.setBackgroundColor(NAVY);
        layout.addView(new BrandView(this),new LinearLayout.LayoutParams(0,-1,4));
        ScrollView scroll=new ScrollView(this);
        scroll.setFillViewport(true);
        layout.addView(scroll,new LinearLayout.LayoutParams(0,-1,6));
        card=new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setGravity(Gravity.CENTER_VERTICAL);
        card.setPadding(dp(24),dp(16),dp(24),dp(16));
        scroll.addView(card,new ScrollView.LayoutParams(-1,-2));
        label(ready?"READY TO PLAY":repair?"REPAIR SETUP":"FIRST RUN",13,MINT,true);
        label(ready?"Choose your look":"Bring your original ZIP",23,WHITE,true);
        message=label(ready?"Tap buttons or use a controller. Open … for settings.":
                "Select ttbattleblitz.zip. Your files stay on this device.",14,0xffafcedb,false);
        message.setPadding(0,dp(6),0,dp(6));
        message.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        picture=option("hd_picture","HD picture   /   Ink 2x",!ready || (installed&1)!=0);
        sound=option("hd_audio","HD sound   /   44.1 kHz",!ready || (installed&2)!=0);
        progress=new ProgressBar(this,null,android.R.attr.progressBarStyleHorizontal);
        progress.setVisibility(View.GONE);
        card.addView(progress,line(12));
        play=action("play","PLAY",0xffffce45,NAVY);
        play.setVisibility(ready?View.VISIBLE:View.GONE);
        play.setOnClickListener(v -> prepare(null));
        choose=action("choose",ready?"IMPORT ANOTHER ZIP":"CHOOSE ZIP AND PLAY",ready?0xff173b55:0xffffce45,ready?MINT:NAVY);
        choose.setOnClickListener(v -> {
            Intent picker=new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                .setType("*/*").putExtra(Intent.EXTRA_MIME_TYPES,
                    new String[]{"application/zip","application/x-zip-compressed","application/octet-stream"});
            try { startActivityForResult(picker,ZIP); }
            catch (android.content.ActivityNotFoundException e) { error("No document picker available."); }
        });
        setContentView(layout);
        (ready?play:choose).requestFocus();
    }
    @Override protected void onActivityResult(int code,int result,Intent intent) {
        super.onActivityResult(code,result,intent);
        if (code==ZIP && result==RESULT_OK && intent!=null && intent.getData()!=null)
            prepare(intent.getData());
    }

    private void lock(boolean on) {
        busy=on;
        for (View v:new View[]{choose,play,picture,sound}) v.setEnabled(!on);
        progress.setVisibility(on?View.VISIBLE:View.GONE);
        progress.setProgress(0);
    }
    private void error(String text) {
        lock(false);
        message.setTextColor(0xffffab9f);
        message.setText(text);
    }
    static void copy(InputStream input,File output,long limit) throws IOException {
        if (input==null) throw new IOException("Could not read this file.");
        try (InputStream in=input; FileOutputStream out=new FileOutputStream(output)) {
            byte[] buffer=new byte[65536];
            int n;
            while ((n=in.read(buffer))!=-1) {
                if (Thread.currentThread().isInterrupted()) throw new IOException("Copy interrupted.");
                if ((limit-=n)<0) throw new IOException("File too large. Choose the original game ZIP.");
                out.write(buffer,0,n);
            }
        }
    }
    private void prepare(Uri uri) {
        if (busy) return;
        lock(true);
        message.setTextColor(MINT);
        message.setText("Checking game files…");
        final boolean hd=picture.isChecked(), audio=sound.isChecked();
        final boolean rebuild=uri!=null || installed!=(4|(hd?1:0)|(audio?2:0));
        tasks.execute(() -> {
            File archive=null;
            try {
                if (rebuild) {
                    File recipes=new File(data,"recipes");
                    if (!recipes.mkdirs() && !recipes.isDirectory()) throw new IOException("Cannot write app storage.");
                    if (audio) copy(getAssets().open("recipes/hd-v1.obr"),new File(recipes,"hd-v1.obr"),5L<<20);
                    if (uri!=null) {
                        archive=File.createTempFile("import-",".zip",getCacheDir());
                        copy(getContentResolver().openInputStream(uri),archive,64L<<20);
                    }
                    RuntimeBridge.install(data.getPath(),archive!=null?archive.getPath():null,hd,audio,percent -> {
                        if (Thread.currentThread().isInterrupted()) throw new IllegalStateException("Setup stopped.");
                        runOnUiThread(() -> {
                            progress.setProgress(percent);
                            message.setText(percent<23?"Verifying originals…":percent<93?"Building packs on this device…":"Validating packs…");
                        });
                    });
                }
                long handle=RuntimeBridge.open(data.getPath());
                runOnUiThread(() -> {
                    if (isDestroyed() || isFinishing()) { RuntimeBridge.close(handle); return; }
                    lock(false);
                    game=new GameSurface(this,handle);
                    setContentView(game);
                    game.requestFocus();
                    game.foreground(resumed && hasWindowFocus());
                });
            } catch (IOException | RuntimeException problem) {
                runOnUiThread(() -> error("Setup failed. "+problem.getMessage()));
            } finally {
                if (archive!=null) archive.delete();
            }
        });
    }
    void playerError(Exception problem) {
        endSession();
        error("Playback stopped. "+problem.getMessage());
    }
    void endSession() {
        if (game!=null) { game.dispose(); game=null; }
        if (!isFinishing() && !isDestroyed()) home();
    }
    void check(boolean manual) { updates.check(manual); }
    void status(String value) { if (game!=null) game.update(value); }
}
