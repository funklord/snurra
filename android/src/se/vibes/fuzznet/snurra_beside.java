package se.vibes.fuzznet;

import android.content.Context;
import android.content.pm.ApplicationInfo;
import android.content.pm.PackageManager;
import android.content.pm.ProviderInfo;
import android.net.Uri;
import android.os.Bundle;
import android.util.Log;

import java.io.Closeable;
import java.io.IOException;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/*
 * The person's other fuzznet apps on this phone, for the page that joins
 * their hosts (app/estate_page.cpp). In fuzznet's package for what its
 * FuzznetHere (a copy of fuzznet's android/FuzznetHere.java) keeps to it:
 * which apps are this person's, by their signatures. Only asked from here:
 * snurra offers them nothing, and declares no provider of its own.
 */
public class snurra_beside {
	private static final ExecutorService worker = Executors.newSingleThreadExecutor();
	private static Closeable held;   /* the worker's alone */

	/* The first one's name as the phone shows it; empty for none. */
	public static String app(Context context) {
		final PackageManager pm = context.getPackageManager();
		for (Uri other : FuzznetHere.others(context)) {
			final ProviderInfo by = pm.resolveContentProvider(other.getAuthority(), 0);
			if (by == null) continue;
			final ApplicationInfo app = by.applicationInfo;
			return pm.getApplicationLabel(app).toString();
		}
		return "";
	}

	/* A code to join it by, empty where it gives none. It waits while that
	 * app's node starts: not for the window's thread. */
	public static String code(Context context) {
		for (Uri other : FuzznetHere.others(context)) {
			try {
				final Bundle got = context.getContentResolver().call(other, "code", null, null);
				final String code = got == null ? null : got.getString("code");
				if (code != null && code.startsWith("FZI1:")) {
					/* Held anew: one updated since ended the hold there
					 * was, and Android would freeze it again. */
					hold(context, false);
					hold(context, true);
					return code;
				}
				Log.w("snurra", other.getAuthority() + " gave no code to join by");
			} catch (RuntimeException refused) {
				Log.w("snurra", other.getAuthority() + " gave no code to join by: " + refused);
			}
		}
		return "";
	}

	/* They are kept awake while snurra is in front, or Android freezes them
	 * and the two nodes cannot speak; and let go. */
	public static void hold(Context context, boolean wanted) {
		worker.execute(() -> {
			try {
				if (wanted && held == null) held = FuzznetHere.hold(context);
				else if (!wanted && held != null) {
					held.close();
					held = null;
				}
			} catch (IOException | RuntimeException gone) {
				held = null;
			}
		});
	}
}
