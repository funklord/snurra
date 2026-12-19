package se.vibes.snurra;

import android.app.ActivityManager;
import android.app.ApplicationExitInfo;
import android.content.Context;
import android.os.Build;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.List;
import java.util.Locale;

/*
 * How this app ended the last times, as Android 11 and later keep it and tell
 * the app alone: a crash, a hang Android ended, memory run out. Each once
 * into a folder that can be taken off the phone (app/hang_watch.cpp), with
 * Android's own trace of it: text for a hang, a tombstone (protobuf) for a
 * crash in native code. Nothing is sent anywhere.
 */
public final class snurra_exits {
	private static final String TAG = "snurra.exits";
	private static final int MOST_TRACE = 8 * 1024 * 1024;

	private snurra_exits() {
	}

	private static String named(int reason) {
		switch (reason) {
		case ApplicationExitInfo.REASON_ANR: return "hang";
		case ApplicationExitInfo.REASON_CRASH: return "crash-java";
		case ApplicationExitInfo.REASON_CRASH_NATIVE: return "crash";
		case ApplicationExitInfo.REASON_SIGNALED: return "signal";
		case ApplicationExitInfo.REASON_LOW_MEMORY: return "low-memory";
		case ApplicationExitInfo.REASON_EXCESSIVE_RESOURCE_USAGE: return "excessive";
		case ApplicationExitInfo.REASON_EXIT_SELF: return "exit";
		case ApplicationExitInfo.REASON_USER_REQUESTED: return "closed";
		default: return "reason-" + reason;
		}
	}

	/* Those that ended after `since` (ms); the newest's time, or `since`. */
	public static long write(Context context, String folder, long since) {
		if (Build.VERSION.SDK_INT < 30) return since;
		long newest = since;
		try {
			final List<ApplicationExitInfo> all = context.getSystemService(ActivityManager.class).getHistoricalProcessExitReasons(context.getPackageName(), 0, 0);
			for (int i = all.size() - 1; i >= 0; --i) {
				final ApplicationExitInfo one = all.get(i);
				if (one.getTimestamp() <= since) continue;
				newest = Math.max(newest, one.getTimestamp());
				final String when = new SimpleDateFormat("yyyy-MM-dd_HH-mm-ss", Locale.ROOT).format(new Date(one.getTimestamp()));
				final String line = when + " ended: " + named(one.getReason()) + ", status " + one.getStatus() + ", importance " + one.getImportance()
					+ ", " + one.getPss() / 1024 + " MB" + (one.getDescription() == null ? "" : ", " + one.getDescription()) + "\n";
				try (OutputStream out = new FileOutputStream(new File(folder, "snurra-exits.txt"), true)) {
					out.write(line.getBytes(StandardCharsets.UTF_8));
				}
				try (InputStream trace = one.getTraceInputStream()) {
					if (trace == null) continue;
					try (OutputStream out = new FileOutputStream(new File(folder, "snurra-" + named(one.getReason()) + "-" + when + ".trace"))) {
						final byte[] piece = new byte[65536];
						int written = 0;
						for (int got; (got = trace.read(piece)) > 0 && written < MOST_TRACE; written += got) out.write(piece, 0, got);
					}
				}
			}
		} catch (IOException | RuntimeException why) {
			Log.w(TAG, "how the app ended before could not be written to " + folder + ": " + why);
		}
		return newest;
	}
}
