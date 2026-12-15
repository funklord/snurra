package se.vibes.snurra;

import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.Settings;

/*
 * Whether snurra may read every file in shared storage, and the settings
 * page that grants it (app/storage_access.cpp).
 *
 * READ_MEDIA_AUDIO and _VIDEO show an app only the files Android's media
 * store calls audio or video, by name: a tracker module, WavPack, TTA,
 * CAF, E-AC-3 or a DVD's VOB is not listed and cannot be opened (measured
 * on API 34, 2026-12-15). All files access is the one grant that reaches
 * them, and Android gives it only from its own settings page.
 */
public final class snurra_storage {
	private snurra_storage() {
	}

	public static boolean all_files() {
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) return true;
		return Environment.isExternalStorageManager();
	}

	public static boolean ask_all_files(Context context) {
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) return false;
		try {
			Intent intent = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
			                           Uri.parse("package:" + context.getPackageName()));
			intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
			context.startActivity(intent);
			return true;
		} catch (RuntimeException page_missing) {
			/* Some builds have only the list of every app's grant. */
			try {
				Intent intent = new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION);
				intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
				context.startActivity(intent);
				return true;
			} catch (RuntimeException none) {
				return false;
			}
		}
	}
}
