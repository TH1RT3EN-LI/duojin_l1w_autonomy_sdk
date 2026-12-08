package com.duojin.l1wremote;

import android.app.Activity;
import android.graphics.ImageFormat;
import android.media.Image;
import android.media.ImageReader;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.SystemClock;
import android.util.Log;

import androidx.media3.common.MediaItem;
import androidx.media3.common.PlaybackException;
import androidx.media3.common.Player;
import androidx.media3.common.util.UnstableApi;
import androidx.media3.exoplayer.DefaultLoadControl;
import androidx.media3.exoplayer.ExoPlayer;
import androidx.media3.exoplayer.analytics.AnalyticsListener;
import androidx.media3.exoplayer.rtsp.RtspMediaSource;


import java.nio.ByteBuffer;
import java.util.concurrent.atomic.AtomicLong;

/** Media3 owns RTSP and MediaCodec; Qt consumes the latest decoded image. */
@UnstableApi
public final class NativeRtspPlayer {
    private static final String TAG = "PawVideo";
    private static final Handler playback = createPlaybackHandler();
    private static final AtomicLong requestedToken = new AtomicLong();
    private static NativeRtspPlayer current;

    private static Handler createPlaybackHandler() {
        HandlerThread thread = new HandlerThread("paw-rtsp-playback");
        thread.start();
        return new Handler(thread.getLooper());
    }
    private static native void nativeFrame(long token, int width, int height,
            ByteBuffer y, int yRow, int yPixel,
            ByteBuffer u, int uRow, int uPixel,
            ByteBuffer v, int vRow, int vPixel);

    private final long token;
    private final String url;
    private final Handler retry = new Handler(playback.getLooper());
    private HandlerThread imageThread;
    private ImageReader reader;
    private ExoPlayer player;
    private volatile boolean released;
    private long count;
    private long lastReport;

    private NativeRtspPlayer(String url, long token) {
        this.url = url;
        this.token = token;
    }

    private void open(Activity activity) {
        imageThread = new HandlerThread("paw-video-frames");
        imageThread.start();
        reader = ImageReader.newInstance(1280, 720, ImageFormat.YUV_420_888, 3);
        reader.setOnImageAvailableListener(this::onImage, new Handler(imageThread.getLooper()));
        DefaultLoadControl control = new DefaultLoadControl.Builder()
                .setBufferDurationsMs(250, 1000, 100, 250).build();
        player = new ExoPlayer.Builder(activity).setLooper(playback.getLooper()).setLoadControl(control).build();
        player.addAnalyticsListener(new AnalyticsListener() {
            @Override public void onVideoDecoderInitialized(EventTime event, String name,
                    long initializedTimestampMs, long initializationDurationMs) {
                Log.i(TAG, "decoder=" + name);
            }
        });
        player.addListener(new Player.Listener() {
            @Override public void onPlaybackStateChanged(int state) {
                if (state == Player.STATE_ENDED && !released)
                    retry.postDelayed(NativeRtspPlayer.this::prepare, 400);
            }
            @Override public void onPlayerError(PlaybackException error) {
                Log.w(TAG, "RTSP playback failed; retrying", error);
                // On-demand publishers can initially advertise an SDP before
                // SPS/PPS arrive. Retry while their short idle grace is active.
                retry.postDelayed(NativeRtspPlayer.this::prepare, 400);
            }
        });
        player.setVideoSurface(reader.getSurface());
        prepare();
    }

    private void prepare() {
        if (released || requestedToken.get() != token) return;
        player.setMediaSource(new RtspMediaSource.Factory().setForceUseRtpTcp(true)
                .createMediaSource(MediaItem.fromUri(url)));
        player.prepare();
        player.play();
    }

    private void onImage(ImageReader source) {
        Image image;
        try { image = source.acquireLatestImage(); }
        catch (IllegalStateException error) { return; }
        if (image == null) return;
        try {
            if (released) return;
            Image.Plane[] planes = image.getPlanes();
            if (planes.length != 3) return;
            nativeFrame(token, image.getWidth(), image.getHeight(),
                    planes[0].getBuffer().slice(), planes[0].getRowStride(), planes[0].getPixelStride(),
                    planes[1].getBuffer().slice(), planes[1].getRowStride(), planes[1].getPixelStride(),
                    planes[2].getBuffer().slice(), planes[2].getRowStride(), planes[2].getPixelStride());
            long now = SystemClock.elapsedRealtime();
            if (++count == 1 || now - lastReport >= 5000) {
                Log.i(TAG, "received_frames=" + count + " image=" + image.getWidth() + "x" + image.getHeight());
                lastReport = now;
            }
        } finally { image.close(); }
    }

    private void release() {
        released = true;
        retry.removeCallbacksAndMessages(null);
        if (player != null) { player.clearVideoSurface(); player.release(); player = null; }
        if (imageThread != null) {
            final ImageReader closingReader = reader;
            final HandlerThread closingThread = imageThread;
            if (closingReader != null) closingReader.setOnImageAvailableListener(null, null);
            new Handler(closingThread.getLooper()).post(() -> {
                if (closingReader != null) closingReader.close();
                closingThread.quitSafely();
            });
            reader = null;
            imageThread = null;
        }
    }

    public static void start(String url, long token) {
        Activity activity = GameActivity.currentActivity();
        if (activity == null) return;
        requestedToken.set(token);
        playback.post(() -> {
            if (requestedToken.get() != token) return;
            if (current != null) current.release();
            current = new NativeRtspPlayer(url, token);
            try { current.open(activity); }
            catch (RuntimeException error) {
                Log.e(TAG, "Media3 startup failed", error);
                current.release();
                current = null;
            }
        });
    }

    public static void stop(long token) {
        requestedToken.compareAndSet(token, 0);
        playback.post(() -> {
            if (current != null && current.token == token) { current.release(); current = null; }
        });
    }
}
