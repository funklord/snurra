package se.vibes.snurra;

import android.app.Activity;
import android.content.Context;
import android.view.KeyEvent;
import android.view.Window;

import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Proxy;

/*
 * Takes Back before Qt does (app/back_key.cpp), after bbq-predictor's
 * BackKey.java (its 7fb8a3d and the android-build skill, 2026-12-11).
 *
 * Qt hands Back to its own thread and keeps Android's waiting for the
 * answer. Its own thread may be waiting for Android's at that moment, to
 * be given the surface of a drop-down it has just opened, and then neither
 * goes on: Back 0 to 200 ms after the tap froze the app for good.
 *
 * A wrapper round the window's callback rather than an activity of our
 * own, because a home-screen icon names its activity. The manifest turns
 * enableOnBackInvokedCallback off, so that a swipe arrives here as a key.
 */
public final class snurra_back {
	private snurra_back() {
	}

	/* Must not wait for Qt's thread. */
	private static native void pressed();

	public static void take(Context context) {
		if (!(context instanceof Activity)) return;
		final Activity activity = (Activity) context;
		activity.runOnUiThread(() -> {
			final Window window = activity.getWindow();
			final Window.Callback theirs = window.getCallback();
			window.setCallback((Window.Callback) Proxy.newProxyInstance(
			        snurra_back.class.getClassLoader(), new Class<?>[] { Window.Callback.class },
			        (proxy, method, arguments) -> {
				        if (method.getName().equals("dispatchKeyEvent") && taken((KeyEvent) arguments[0])) return true;
				        try {
					        return method.invoke(theirs, arguments);
				        } catch (InvocationTargetException e) {
					        throw e.getCause();
				        }
			        }));
		});
	}

	private static boolean taken(KeyEvent event) {
		if (event.getKeyCode() != KeyEvent.KEYCODE_BACK) return false;
		if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled()) pressed();
		return true;
	}
}
