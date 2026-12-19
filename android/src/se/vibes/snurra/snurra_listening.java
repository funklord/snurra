package se.vibes.snurra;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;

/*
 * The microphone with the screen off or another app in front (app/listening.h):
 * Android gives an app out of sight silence from it, unless a foreground
 * service of that kind was started while it was in sight. So there is one
 * for as long as LISTEN is on, and its notification says so and stops it.
 * Apart from what plays (snurra_session): a phone rating a room plays
 * nothing.
 */
public class snurra_listening extends Service {
	static native void stopped();

	private static final String CHANNEL = "listening";
	private static final int ID = 2;
	private static final Handler main = new Handler(Looper.getMainLooper());
	private static boolean wanted;
	private static snurra_listening here;

	static void set(Context context, boolean on) {
		final Context app = context.getApplicationContext();
		main.post(() -> {
			wanted = on;
			if (!on) {
				if (here != null) here.stopSelf();
				return;
			}
			if (here != null) return;
			try {
				app.startForegroundService(new Intent(app, snurra_listening.class));
			} catch (RuntimeException refused) {
				/* Out of sight already: it listens while it is in sight. */
				android.util.Log.w("snurra", "no service for the microphone: " + refused);
			}
		});
	}

	/* Asked for by the program in this process, whose library is loaded then:
	 * the notification of one that ended starts the service alone. */
	private static boolean here_listening() { return wanted; }

	@Override public IBinder onBind(Intent intent) { return null; }

	@Override public void onCreate() {
		super.onCreate();
		here = this;
		final NotificationChannel channel = new NotificationChannel(CHANNEL, "Listening", NotificationManager.IMPORTANCE_LOW);
		channel.setShowBadge(false);
		((NotificationManager) getSystemService(NOTIFICATION_SERVICE)).createNotificationChannel(channel);
	}

	@Override public int onStartCommand(Intent intent, int flags, int id) {
		/* In front first: Android ends an app that starts such a service
		 * and does not say so within seconds. */
		try {
			if (Build.VERSION.SDK_INT >= 30) startForeground(ID, notification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_MICROPHONE);
			else startForeground(ID, notification());
		} catch (RuntimeException refused) {
			android.util.Log.w("snurra", "the microphone's service may not run: " + refused);
			stopSelf();
			return START_NOT_STICKY;
		}
		if (intent != null && "stop".equals(intent.getAction())) {
			if (here_listening()) stopped();
			stopSelf();
		} else if (!wanted) {
			stopSelf();   /* turned off again before it came */
		}
		return START_NOT_STICKY;
	}

	/* Swept from the recent apps: nothing listens on unseen. */
	@Override public void onTaskRemoved(Intent root) {
		if (here_listening()) stopped();
		stopSelf();
	}

	@Override public void onDestroy() {
		here = null;
		super.onDestroy();
	}

	private Notification notification() {
		final PendingIntent stop = PendingIntent.getForegroundService(this, 0, new Intent(this, snurra_listening.class).setAction("stop"),
			PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
		final Notification.Builder made = new Notification.Builder(this, CHANNEL)
			.setSmallIcon(R.drawable.playing)
			.setContentTitle("Listening to the microphone")
			.setContentText("Nothing is recorded")
			.setOngoing(true)
			.setVisibility(Notification.VISIBILITY_PUBLIC)
			.addAction(new Notification.Action.Builder(android.graphics.drawable.Icon.createWithResource(this, android.R.drawable.ic_media_pause), "Stop", stop).build());
		final Intent open = getPackageManager().getLaunchIntentForPackage(getPackageName());
		if (open != null) made.setContentIntent(PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE));
		return made.build();
	}
}
