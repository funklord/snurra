package se.vibes.snurra;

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

/*
 * Music that goes on with another app in front or the screen off, and is
 * a player to the phone (app/now_playing.h): a foreground service while
 * something plays, without which Android freezes the app and its sound
 * with it; a media session, for the lock screen, a headset's buttons and
 * the notification; the audio focus, so a call or another player pauses
 * it and a call's end starts it again; and a pause when headphones are
 * pulled out, rather than the room hearing the rest.
 *
 * Everything here is on the main thread; ask() is snurra's, which takes
 * it to its own.
 */
public class snurra_session extends Service {
	/* What is asked: 0 pause, 1 play, 2 next, 3 previous, 4 seek. */
	static native void asked(int what, long at_ms);

	/* False where the program is not there to ask: this process was started
	 * for the service alone, by the notification of one that has ended. It
	 * was called all the same, and the app ended in an UnsatisfiedLinkError
	 * (the Fold3, 2026-12-19, twice at each of two restarts). */
	private static boolean ask(int what, long at_ms) {
		if (!program_here) {
			android.util.Log.i("snurra", "asked " + what + " with the program gone; nothing to ask it of");
			return false;
		}
		asked(what, at_ms);
		return true;
	}

	private static final String CHANNEL = "playing";
	private static final int ID = 1;
	private static final Handler main = new Handler(Looper.getMainLooper());

	/* As last said. */
	private static boolean playing, can_step;
	private static volatile boolean program_here;   /* it has spoken (say), so its library is loaded */
	private static String title = "", artist = "";
	private static long position_ms, duration_ms, said_at;
	private static float rate = 1;
	private static snurra_session here;
	private static boolean starting;

	private MediaSession session;
	private AudioManager audio;
	private AudioFocusRequest focus;
	private boolean has_focus, again;   /* again: paused by a call, to go on after it */
	private boolean watching;
	private final BroadcastReceiver noisy = new BroadcastReceiver() {
		@Override public void onReceive(Context context, Intent intent) { ask(0, 0); }
	};

	static void say(Context context, boolean plays, String name, String by, long at_ms, long long_ms, float speed, boolean steps) {
		final long now = android.os.SystemClock.elapsedRealtime();
		final Context app = context.getApplicationContext();
		program_here = true;
		main.post(() -> {
			playing = plays;
			title = name;
			artist = by;
			position_ms = at_ms;
			duration_ms = long_ms;
			rate = speed;
			can_step = steps;
			said_at = now;
			if (here != null) {
				here.show();
			} else if (plays && !starting) {
				try {
					app.startForegroundService(new Intent(app, snurra_session.class));
					starting = true;
				} catch (RuntimeException refused) {
					/* Started by a controller with another app in front:
					 * Android allows no service then. It plays as before. */
				}
			}
		});
	}

	/* The program ends: its notification with it, now, since the process may
	 * be gone before the main thread comes round. */
	static void end() {
		program_here = false;
		final snurra_session service = here;
		if (service != null) {
			service.stopForeground(STOP_FOREGROUND_REMOVE);
			((NotificationManager) service.getSystemService(NOTIFICATION_SERVICE)).cancel(ID);
		}
		main.post(() -> {
			playing = false;
			if (here != null) here.stopSelf();
		});
	}

	@Override public IBinder onBind(Intent intent) { return null; }

	@Override public void onCreate() {
		super.onCreate();
		here = this;
		starting = false;
		audio = (AudioManager) getSystemService(AUDIO_SERVICE);
		final NotificationChannel channel = new NotificationChannel(CHANNEL, "Playing", NotificationManager.IMPORTANCE_LOW);
		channel.setShowBadge(false);
		((NotificationManager) getSystemService(NOTIFICATION_SERVICE)).createNotificationChannel(channel);
		session = new MediaSession(this, "snurra");
		session.setCallback(new MediaSession.Callback() {
			@Override public void onPlay() { ask(1, 0); }
			@Override public void onPause() { hold(); }
			@Override public void onStop() { hold(); }
			@Override public void onSkipToNext() { ask(2, 0); }
			@Override public void onSkipToPrevious() { ask(3, 0); }
			@Override public void onSeekTo(long at) { ask(4, at); }
		});
		session.setActive(true);
	}

	@Override public int onStartCommand(Intent intent, int flags, int id) {
		final String what = intent == null ? null : intent.getAction();
		/* In front first, whatever was asked: Android ends an app that
		 * starts such a service and does not say so within seconds. */
		in_front();
		if (!program_here) {
			stopForeground(STOP_FOREGROUND_REMOVE);
			stopSelf();
			return START_NOT_STICKY;
		}
		if (what != null) ask(Integer.parseInt(what), 0);
		else show();
		return START_NOT_STICKY;
	}

	/* Swept from the recent apps: the app goes, and this with it. */
	@Override public void onTaskRemoved(Intent root) {
		ask(0, 0);
		stopSelf();
	}

	@Override public void onDestroy() {
		here = null;
		let_go();
		session.release();
		super.onDestroy();
	}

	private void in_front() {
		if (Build.VERSION.SDK_INT >= 29) startForeground(ID, notification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PLAYBACK);
		else startForeground(ID, notification());
	}

	private void show() {
		final long now = android.os.SystemClock.elapsedRealtime();
		session.setMetadata(new MediaMetadata.Builder()
			.putString(MediaMetadata.METADATA_KEY_TITLE, title)
			.putString(MediaMetadata.METADATA_KEY_ARTIST, artist)
			.putLong(MediaMetadata.METADATA_KEY_DURATION, duration_ms > 0 ? duration_ms : -1)
			.build());
		long can = PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PAUSE | PlaybackState.ACTION_PLAY_PAUSE | PlaybackState.ACTION_STOP;
		if (duration_ms > 0) can |= PlaybackState.ACTION_SEEK_TO;
		if (can_step) can |= PlaybackState.ACTION_SKIP_TO_NEXT | PlaybackState.ACTION_SKIP_TO_PREVIOUS;
		session.setPlaybackState(new PlaybackState.Builder()
			.setActions(can)
			.setState(playing ? PlaybackState.STATE_PLAYING : PlaybackState.STATE_PAUSED, position_ms, playing ? rate : 0, said_at)
			.build());
		if (playing || again) {
			/* Paused by a call it waits in front too: frozen, it would not
			 * hear the call end. */
			in_front();
		}
		if (playing) {
			if (!watching) {
				registerReceiver(noisy, new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY));
				watching = true;
			}
			take_focus();
		} else if (!again) {
			/* The notification stays to play again from, and can be swept
			 * away; the app may be frozen now, with nothing to play. */
			if (Build.VERSION.SDK_INT >= 24) stopForeground(STOP_FOREGROUND_DETACH);
			((NotificationManager) getSystemService(NOTIFICATION_SERVICE)).notify(ID, notification());
			let_go();
		}
	}

	/* Paused by hand: a call's end does not start it again. */
	private void hold() {
		final boolean waiting = again;
		again = false;
		ask(0, 0);
		if (waiting && !playing) show();
	}

	private void take_focus() {
		again = false;
		if (has_focus) return;
		if (focus == null) {
			focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
				.setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA)
					.setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build())
				.setOnAudioFocusChangeListener(this::focus_changed, main)
				.build();
		}
		has_focus = audio.requestAudioFocus(focus) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED;
		if (!has_focus) ask(0, 0);   /* in a call: not over it */
	}

	private void focus_changed(int change) {
		switch (change) {
		case AudioManager.AUDIOFOCUS_GAIN:
			if (again) ask(1, 0);
			break;
		case AudioManager.AUDIOFOCUS_LOSS_TRANSIENT:
			/* Twice for one call, as it rings and as it is answered. */
			again = again || playing;
			ask(0, 0);
			break;
		case AudioManager.AUDIOFOCUS_LOSS:
			has_focus = false;
			again = false;
			ask(0, 0);
			break;
		default:
			break;   /* a notification's sound: Android turns us down itself */
		}
	}

	private void let_go() {
		if (has_focus) audio.abandonAudioFocusRequest(focus);
		has_focus = false;
		if (watching) unregisterReceiver(noisy);
		watching = false;
	}

	private Notification.Action action(int icon, String name, int what) {
		final Intent intent = new Intent(this, snurra_session.class).setAction(String.valueOf(what));
		return new Notification.Action.Builder(android.graphics.drawable.Icon.createWithResource(this, icon), name,
			PendingIntent.getForegroundService(this, what, intent, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE)).build();
	}

	private Notification notification() {
		final Notification.Builder made = new Notification.Builder(this, CHANNEL)
			.setSmallIcon(R.drawable.playing)
			.setContentTitle(title)
			.setContentText(artist)
			.setOngoing(playing)
			.setVisibility(Notification.VISIBILITY_PUBLIC)
			.setCategory(Notification.CATEGORY_TRANSPORT);
		final Intent open = getPackageManager().getLaunchIntentForPackage(getPackageName());
		if (open != null) made.setContentIntent(PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE));
		int at = 0;
		if (can_step) {
			made.addAction(action(android.R.drawable.ic_media_previous, "Previous", 3));
			at = 1;
		}
		made.addAction(playing ? action(android.R.drawable.ic_media_pause, "Pause", 0) : action(android.R.drawable.ic_media_play, "Play", 1));
		if (can_step) made.addAction(action(android.R.drawable.ic_media_next, "Next", 2));
		made.setStyle(new Notification.MediaStyle().setMediaSession(session.getSessionToken()).setShowActionsInCompactView(at));
		return made.build();
	}
}
