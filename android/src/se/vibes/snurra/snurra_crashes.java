package se.vibes.snurra;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.net.Uri;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.PrintWriter;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/*
 * What a crash in Java said, into Download/snurra-crashes.txt (project.md
 * #hang-watch): Android's own record of it, which hang_watch.cpp writes, has
 * that it crashed and not why. A provider only because Android makes those
 * before anything else of an app, a service started alone included; it
 * provides nothing. Nothing is sent anywhere.
 */
public final class snurra_crashes extends ContentProvider {
	private static final String WHERE = "/storage/emulated/0/Download/snurra-crashes.txt";
	private static final long MOST_BYTES = 512 * 1024;

	@Override
	public boolean onCreate() {
		final Thread.UncaughtExceptionHandler then = Thread.getDefaultUncaughtExceptionHandler();
		Thread.setDefaultUncaughtExceptionHandler((thread, why) -> {
			final File file = new File(WHERE);
			try (PrintWriter out = new PrintWriter(new FileOutputStream(file, file.length() < MOST_BYTES))) {
				out.println(new SimpleDateFormat("yyyy-MM-dd HH:mm:ss", Locale.ROOT).format(new Date()) + " crashed in thread " + thread.getName());
				why.printStackTrace(out);
				out.println();
			} catch (IOException | RuntimeException unwritten) {
				Log.w("snurra.crashes", "the crash was not written to " + WHERE + ": " + unwritten);
			}
			if (then != null) then.uncaughtException(thread, why);
		});
		return true;
	}

	@Override public String getType(Uri uri) { return null; }
	@Override public Cursor query(Uri uri, String[] columns, String where, String[] with, String order) { return null; }
	@Override public Uri insert(Uri uri, ContentValues values) { return null; }
	@Override public int delete(Uri uri, String where, String[] with) { return 0; }
	@Override public int update(Uri uri, ContentValues values, String where, String[] with) { return 0; }
}
