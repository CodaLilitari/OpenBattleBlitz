package io.github.codalilitari.openbattleblitz;

import android.media.AudioAttributes;
import android.media.AudioFormat;
import android.media.AudioTrack;
import android.os.Process;
import android.os.SystemClock;

/** A single consumer. A failed device switches the VM to its silent timing path. */
final class GameAudio {
    private final long player;
    private AudioTrack track;
    private Thread worker;
    private volatile boolean running;
    GameAudio(long player) { this.player=player; }
    boolean prepare() {
        try {
            int min=AudioTrack.getMinBufferSize(44100,AudioFormat.CHANNEL_OUT_STEREO,AudioFormat.ENCODING_PCM_16BIT);
            if (min<=0) return false;
            track=new AudioTrack.Builder()
                .setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME)
                        .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
                .setAudioFormat(new AudioFormat.Builder().setSampleRate(44100)
                        .setChannelMask(AudioFormat.CHANNEL_OUT_STEREO).setEncoding(AudioFormat.ENCODING_PCM_16BIT).build())
                .setBufferSizeInBytes(Math.max(min,8192)).build();
            track.play();
            running=true;
            return true;
        } catch (RuntimeException failure) {
            stop();
            return false;
        }
    }
    void begin() {
        worker=new Thread(() -> {
            try {
                Process.setThreadPriority(Process.THREAD_PRIORITY_AUDIO);
                short[] block=new short[2048];
                while (running) {
                    RuntimeBridge.mix(player,block);
                    int pos=0;
                    while (running && pos<block.length) {
                        int n=track.write(block,pos,block.length-pos,AudioTrack.WRITE_NON_BLOCKING);
                        if (n<0) return;
                        if (n==0) SystemClock.sleep(2);
                        pos+=n;
                    }
                }
            } finally { running=false; }
        },"Blitz audio");
        worker.start();
    }
    boolean alive() { return running; }
    static void finish(Thread thread) {
        boolean interrupted=false;
        while (thread!=null && thread.isAlive()) {
            try { thread.join(); } catch (InterruptedException e) { interrupted=true; }
        }
        if (interrupted) Thread.currentThread().interrupt();
    }
    void stop() {
        running=false;
        finish(worker);
        if (track!=null) { track.release(); track=null; }
    }
}
