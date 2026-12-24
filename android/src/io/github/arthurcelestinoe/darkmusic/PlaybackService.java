// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

package io.github.arthurcelestinoe.darkmusic;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ServiceInfo;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.drawable.Icon;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.util.Log;

import io.github.arthurcelestinoe.DarkMusic.R;

/**
 * Keeps the app running while music plays and it is not on screen. Playback
 * itself stays in C++ (Player); this only shows its state to the system, as the
 * media notification, and passes the user's commands back.
 *
 * C++ calls the static methods, from its own thread. Everything else happens on
 * Android's main thread.
 */
public final class PlaybackService extends Service {
    private static final String TAG = "DarkMusic";
    private static final String CHANNEL = "playback";
    private static final int NOTIFICATION_ID = 1;
    // Paused for this long, the app no longer needs to stay alive.
    private static final long PAUSED_TIMEOUT_MS = 10 * 60 * 1000;

    // Same values as MediaControls::Status in C++.
    private static final int STOPPED = 0;
    private static final int LOADING = 1;
    private static final int PLAYING = 2;
    private static final int PAUSED = 3;

    // Same values as the switch in MediaControls_android.cpp.
    private static final int PLAY = 0;
    private static final int PAUSE = 1;
    private static final int NEXT = 2;
    private static final int PREVIOUS = 3;
    private static final int SEEK = 4;
    private static final int STOP = 5;

    private static final class State {
        String title = "";
        String artist = "";
        String album = "";
        int status = STOPPED;
        long position = 0;
        long duration = 0;
        boolean canGoNext = false;
    }

    // Not QtNative.runAction(): it holds back actions while the app is hidden.
    private static final Handler sMain = new Handler(Looper.getMainLooper());
    private static State sState = new State();
    private static Bitmap sCover;
    private static PlaybackService sInstance;

    private MediaSession mSession;
    private PowerManager.WakeLock mWakeLock;
    private AudioManager mAudio;
    private AudioFocusRequest mFocusRequest;
    private boolean mHasFocus = false;
    private boolean mResumeOnFocus = false;
    private boolean mListeningForNoise = false;

    private static native void onCommand(int command, long argument);

    // Called from C++.
    public static void update(Context context, String title, String artist, String album, int status,
                              long position, long duration, boolean canGoNext) {
        final State state = new State();
        state.title = title;
        state.artist = artist;
        state.album = album;
        state.status = status;
        state.position = position;
        state.duration = duration;
        state.canGoNext = canGoNext;
        final Context app = context.getApplicationContext();
        sMain.post(() -> {
            sState = state;
            if (sInstance != null) {
                sInstance.refresh();
            } else if (isActive(state)) {
                start(app);
            }
        });
    }

    // Called from C++. Empty data: no cover.
    public static void setCover(byte[] data) {
        final Bitmap cover = data.length > 0 ? BitmapFactory.decodeByteArray(data, 0, data.length) : null;
        sMain.post(() -> {
            sCover = cover;
            if (sInstance != null) {
                sInstance.refresh();
            }
        });
    }

    private static boolean isActive(State state) {
        return state.status == PLAYING || state.status == LOADING;
    }

    private static void start(Context context) {
        try {
            context.startForegroundService(new Intent(context, PlaybackService.class));
        } catch (IllegalStateException e) {
            // Not allowed from the background. The music plays, unprotected.
            Log.w(TAG, "Could not start the playback service", e);
        }
    }

    @Override
    public void onCreate() {
        super.onCreate();
        sInstance = this;
        mAudio = getSystemService(AudioManager.class);
        mWakeLock = getSystemService(PowerManager.class)
            .newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "DarkMusic:playback");
        mWakeLock.setReferenceCounted(false);

        final NotificationChannel channel = new NotificationChannel(
            CHANNEL, getString(R.string.playback_channel), NotificationManager.IMPORTANCE_LOW);
        channel.setShowBadge(false);
        getSystemService(NotificationManager.class).createNotificationChannel(channel);

        mSession = new MediaSession(this, TAG);
        mSession.setCallback(new MediaSession.Callback() {
            @Override
            public void onPlay() {
                userCommand(PLAY, 0);
            }
            @Override
            public void onPause() {
                userCommand(PAUSE, 0);
            }
            @Override
            public void onSkipToNext() {
                userCommand(NEXT, 0);
            }
            @Override
            public void onSkipToPrevious() {
                userCommand(PREVIOUS, 0);
            }
            @Override
            public void onSeekTo(long position) {
                userCommand(SEEK, position);
            }
            @Override
            public void onStop() {
                userCommand(STOP, 0);
            }
        }, sMain);

        mFocusRequest = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
            .setAudioAttributes(new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_MEDIA)
                .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC)
                .build())
            .setOnAudioFocusChangeListener(this::onFocusChange, sMain)
            .build();
    }

    @Override
    public int onStartCommand(Intent intent, int flags, int startId) {
        // Android demands this after every startForegroundService(), even if
        // playback has stopped in the meantime.
        final Notification notification = buildNotification();
        if (Build.VERSION.SDK_INT >= 29) {
            startForeground(NOTIFICATION_ID, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
        } else {
            startForeground(NOTIFICATION_ID, notification);
        }
        if (intent != null && intent.getAction() != null) {
            userCommand(Integer.parseInt(intent.getAction()), 0); // a notification button
        }
        refresh();
        return START_NOT_STICKY;
    }

    @Override
    public IBinder onBind(Intent intent) {
        return null;
    }

    // Swiped away from the recent apps: the user is done with it.
    @Override
    public void onTaskRemoved(Intent rootIntent) {
        shutDown();
    }

    @Override
    public void onDestroy() {
        sMain.removeCallbacks(mPausedTimeout);
        stopListeningForNoise();
        mAudio.abandonAudioFocusRequest(mFocusRequest);
        mWakeLock.release();
        mSession.release();
        sInstance = null;
        super.onDestroy();
    }

    private final Runnable mPausedTimeout = this::shutDown;

    private void shutDown() {
        sInstance = null; // from now on an update starts a new one
        stopForeground(STOP_FOREGROUND_REMOVE);
        stopSelf();
    }

    private void refresh() {
        final State state = sState;
        if (state.status == STOPPED) {
            shutDown();
            return;
        }

        sMain.removeCallbacks(mPausedTimeout);
        if (isActive(state)) {
            // Playing audio keeps the CPU awake by itself, but the gap between
            // two tracks does not.
            mWakeLock.acquire();
            mResumeOnFocus = false;
            listenForNoise();
            if (!mHasFocus) {
                mHasFocus = mAudio.requestAudioFocus(mFocusRequest) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
                if (!mHasFocus) {
                    onCommand(PAUSE, 0); // e.g. during a call
                }
            }
        } else {
            mWakeLock.release();
            stopListeningForNoise();
            sMain.postDelayed(mPausedTimeout, PAUSED_TIMEOUT_MS);
        }

        mSession.setMetadata(new MediaMetadata.Builder()
            .putString(MediaMetadata.METADATA_KEY_TITLE, state.title)
            .putString(MediaMetadata.METADATA_KEY_ARTIST, state.artist)
            .putString(MediaMetadata.METADATA_KEY_ALBUM, state.album)
            .putLong(MediaMetadata.METADATA_KEY_DURATION, state.duration)
            .putBitmap(MediaMetadata.METADATA_KEY_ALBUM_ART, sCover)
            .build());
        long actions = PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE | PlaybackState.ACTION_PLAY_PAUSE
            | PlaybackState.ACTION_SKIP_TO_PREVIOUS | PlaybackState.ACTION_SEEK_TO | PlaybackState.ACTION_STOP;
        if (state.canGoNext) {
            actions |= PlaybackState.ACTION_SKIP_TO_NEXT;
        }
        final int playbackState = state.status == PLAYING ? PlaybackState.STATE_PLAYING
            : state.status == LOADING ? PlaybackState.STATE_BUFFERING
            : PlaybackState.STATE_PAUSED;
        mSession.setPlaybackState(new PlaybackState.Builder()
            .setActions(actions)
            .setState(playbackState, state.position, state.status == PLAYING ? 1f : 0f)
            .build());
        mSession.setActive(true);

        getSystemService(NotificationManager.class).notify(NOTIFICATION_ID, buildNotification());
    }

    private Notification buildNotification() {
        final State state = sState;
        final Intent open = getPackageManager().getLaunchIntentForPackage(getPackageName());
        final boolean active = isActive(state);
        final Notification.Builder builder = new Notification.Builder(this, CHANNEL)
            .setSmallIcon(R.drawable.ic_notification)
            .setContentTitle(state.title)
            .setContentText(state.artist)
            .setLargeIcon(sCover)
            .setVisibility(Notification.VISIBILITY_PUBLIC)
            .setOngoing(active)
            .setShowWhen(false)
            .setContentIntent(PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE))
            .addAction(action(PREVIOUS, android.R.drawable.ic_media_previous, R.string.previous))
            .addAction(active ? action(PAUSE, android.R.drawable.ic_media_pause, R.string.pause)
                              : action(PLAY, android.R.drawable.ic_media_play, R.string.play));
        if (state.canGoNext) {
            builder.addAction(action(NEXT, android.R.drawable.ic_media_next, R.string.next));
        }
        final Notification.MediaStyle style = new Notification.MediaStyle().setMediaSession(mSession.getSessionToken());
        if (state.canGoNext) {
            style.setShowActionsInCompactView(0, 1, 2);
        } else {
            style.setShowActionsInCompactView(0, 1);
        }
        return builder.setStyle(style).build();
    }

    private Notification.Action action(int command, int icon, int title) {
        final Intent intent = new Intent(this, PlaybackService.class).setAction(Integer.toString(command));
        final PendingIntent pending = PendingIntent.getForegroundService(this, command, intent, PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Action.Builder(Icon.createWithResource(this, icon), getString(title), pending).build();
    }

    private void userCommand(int command, long argument) {
        mResumeOnFocus = false; // the user decides now
        onCommand(command, argument);
    }

    private void onFocusChange(int change) {
        switch (change) {
        case AudioManager.AUDIOFOCUS_GAIN:
            mHasFocus = true;
            if (mResumeOnFocus) {
                mResumeOnFocus = false;
                onCommand(PLAY, 0);
            }
            break;
        case AudioManager.AUDIOFOCUS_LOSS:
            mHasFocus = false;
            mResumeOnFocus = false;
            onCommand(PAUSE, 0);
            break;
        case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT: // a call, a voice message
            mResumeOnFocus = mResumeOnFocus || isActive(sState);
            onCommand(PAUSE, 0);
            break;
        default: // AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK: Android lowers the volume
            break;
        }
    }

    // Headphones unplugged: do not go on through the speaker.
    private final BroadcastReceiver mNoiseReceiver = new BroadcastReceiver() {
        @Override
        public void onReceive(Context context, Intent intent) {
            if (AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction())) {
                userCommand(PAUSE, 0);
            }
        }
    };

    private void listenForNoise() {
        if (!mListeningForNoise) {
            mListeningForNoise = true;
            registerReceiver(mNoiseReceiver, new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY));
        }
    }

    private void stopListeningForNoise() {
        if (mListeningForNoise) {
            mListeningForNoise = false;
            unregisterReceiver(mNoiseReceiver);
        }
    }
}
