package se.vibes.snurra;

import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;

import java.io.File;

/*
 * A file another app gives snurra to play -- a file manager's, a
 * message's, one shared (app/opened.cpp): where it is on the phone, when
 * that can be told and read, since snurra keeps a tune's beats and cues by
 * its path; else the content it was given as.
 */
public class snurra_opened {
	/* { path or content:..., name }, or null where `intent` gives none. */
	static String[] given(Context context, Intent intent) {
		if (intent == null) return null;
		Uri uri = null;
		if (Intent.ACTION_VIEW.equals(intent.getAction())) uri = intent.getData();
		else if (Intent.ACTION_SEND.equals(intent.getAction())) uri = intent.getParcelableExtra(Intent.EXTRA_STREAM);
		if (uri == null) return null;
		/* Taken once: not again when the window is made anew. */
		intent.setAction(Intent.ACTION_MAIN);
		if ("file".equals(uri.getScheme())) return new String[] { uri.getPath(), new File(uri.getPath()).getName() };
		if (!ContentResolver.SCHEME_CONTENT.equals(uri.getScheme())) return new String[] { uri.toString(), "" };
		String name = column(context, uri, OpenableColumns.DISPLAY_NAME);
		final String path = path_of(context, uri);
		if (path != null && new File(path).canRead()) return new String[] { path, name == null ? new File(path).getName() : name };
		return new String[] { uri.toString(), name == null ? "" : name };
	}

	private static String path_of(Context context, Uri uri) {
		/* The phone's own storage as its file manager names it:
		 * "primary:Music/set.mp3". */
		if ("com.android.externalstorage.documents".equals(uri.getAuthority()) && DocumentsContract.isDocumentUri(context, uri)) {
			final String[] parts = DocumentsContract.getDocumentId(uri).split(":", 2);
			if (parts.length < 2) return null;
			return "primary".equals(parts[0]) ? Environment.getExternalStorageDirectory() + "/" + parts[1] : "/storage/" + parts[0] + "/" + parts[1];
		}
		return column(context, uri, "_data");
	}

	private static String column(Context context, Uri uri, String name) {
		try (Cursor found = context.getContentResolver().query(uri, new String[] { name }, null, null, null)) {
			if (found == null || !found.moveToFirst()) return null;
			final int at = found.getColumnIndex(name);
			return at < 0 ? null : found.getString(at);
		} catch (RuntimeException not_told) {
			return null;
		}
	}
}
