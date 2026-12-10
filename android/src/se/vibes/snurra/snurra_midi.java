package se.vibes.snurra;

import android.content.Context;
import android.media.midi.MidiDevice;
import android.media.midi.MidiDeviceInfo;
import android.media.midi.MidiInputPort;
import android.media.midi.MidiManager;
import android.media.midi.MidiOutputPort;
import android.media.midi.MidiReceiver;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;

import java.io.IOException;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/*
 * The controllers plugged into an Android device (midi.h): every MIDI
 * device that sends, opened as it is found, its bytes handed on as they
 * come with the name of the port they came from. Everything here runs on
 * the main thread but received(), which is each port's own.
 */
public class snurra_midi {
	static native void received(String port, byte[] data);

	private static class opened {
		MidiDevice device;
		MidiInputPort lights;   /* none where it takes nothing */
		final List<MidiOutputPort> ports = new ArrayList<>();
	}

	private static MidiManager manager;
	private static MidiManager.DeviceCallback callback;
	private static final Map<Integer, opened> devices = new HashMap<>();

	/* False where the device has no MIDI at all. */
	static boolean open(Context context) {
		manager = (MidiManager) context.getSystemService(Context.MIDI_SERVICE);
		if (manager == null) return false;
		final Handler main = new Handler(Looper.getMainLooper());
		main.post(() -> {
			if (callback != null) return;
			callback = new MidiManager.DeviceCallback() {
				@Override public void onDeviceAdded(MidiDeviceInfo info) { add(info, main); }
				@Override public void onDeviceRemoved(MidiDeviceInfo info) { remove(info.getId()); }
			};
			manager.registerDeviceCallback(callback, main);
			for (MidiDeviceInfo info : manager.getDevices()) add(info, main);
		});
		return true;
	}

	static void close() {
		new Handler(Looper.getMainLooper()).post(() -> {
			if (callback == null) return;
			manager.unregisterDeviceCallback(callback);
			callback = null;
			for (Integer id : new ArrayList<>(devices.keySet())) remove(id);
		});
	}

	/* To every controller that takes messages: its lights. */
	static void send(byte[] data) {
		new Handler(Looper.getMainLooper()).post(() -> {
			for (opened one : devices.values()) {
				if (one.lights == null) continue;
				try {
					one.lights.send(data, 0, data.length);
				} catch (IOException gone) {
					/* Pulled out: onDeviceRemoved is on its way. */
				}
			}
		});
	}

	private static void add(MidiDeviceInfo info, Handler main) {
		if (info.getOutputPortCount() == 0 || devices.containsKey(info.getId())) return;
		final opened one = new opened();
		devices.put(info.getId(), one);
		manager.openDevice(info, device -> {
			if (device == null) {
				devices.remove(info.getId());
				return;
			}
			if (devices.get(info.getId()) != one) {
				/* Gone, or closed, while it opened. */
				shut(device);
				return;
			}
			one.device = device;
			for (MidiDeviceInfo.PortInfo port : info.getPorts()) {
				if (port.getType() != MidiDeviceInfo.PortInfo.TYPE_OUTPUT) continue;
				final MidiOutputPort sends = device.openOutputPort(port.getPortNumber());
				if (sends == null) continue;
				final String name = name_of(info, port);
				sends.connect(new MidiReceiver() {
					@Override public void onSend(byte[] bytes, int offset, int count, long timestamp) {
						final byte[] data = new byte[count];
						System.arraycopy(bytes, offset, data, 0, count);
						received(name, data);
					}
				});
				one.ports.add(sends);
			}
			if (info.getInputPortCount() > 0) one.lights = device.openInputPort(0);
			/* No bytes: one is here, and is to be shown its lights. */
			received(name_of(info, info.getPorts()[0]), new byte[0]);
		}, main);
	}

	private static void remove(int id) {
		final opened one = devices.remove(id);
		if (one == null || one.device == null) return;
		for (MidiOutputPort port : one.ports) {
			try {
				port.close();
			} catch (IOException already) {
			}
		}
		if (one.lights != null) {
			try {
				one.lights.close();
			} catch (IOException already) {
			}
		}
		shut(one.device);
	}

	private static void shut(MidiDevice device) {
		try {
			device.close();
		} catch (IOException already) {
		}
	}

	/* "device:port", as the desktop's are: what a binding names, so the
	 * same each time it is plugged in. */
	private static String name_of(MidiDeviceInfo info, MidiDeviceInfo.PortInfo port) {
		final Bundle about = info.getProperties();
		String device = about.getString(MidiDeviceInfo.PROPERTY_NAME);
		if (device == null || device.isEmpty()) device = about.getString(MidiDeviceInfo.PROPERTY_PRODUCT);
		if (device == null || device.isEmpty()) device = "controller";
		final String name = port.getName();
		return device + ":" + (name == null || name.isEmpty() ? String.valueOf(port.getPortNumber()) : name);
	}
}
