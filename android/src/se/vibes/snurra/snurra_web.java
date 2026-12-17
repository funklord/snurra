package se.vibes.snurra;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/*
 * One page fetched through Android's own HTTPS (src/lrclib.cpp), which has
 * the phone's certificates, where Qt would need an OpenSSL carried along.
 * Not to be called from Android's main thread.
 */
public final class snurra_web {
	private snurra_web() {
	}

	/* The status, 0 for no answer; its Retry-After in seconds; the body;
	 * and why there is none. */
	public static String[] get(String address, String agent, int timeout_ms, int most_bytes) {
		HttpURLConnection connection = null;
		try {
			connection = (HttpURLConnection) new URL(address).openConnection();
			connection.setConnectTimeout(timeout_ms);
			connection.setReadTimeout(timeout_ms);
			connection.setRequestProperty("User-Agent", agent);
			final int status = connection.getResponseCode();
			final String later = String.valueOf(Math.max(0, connection.getHeaderFieldInt("Retry-After", 0)));
			final ByteArrayOutputStream body = new ByteArrayOutputStream();
			try (InputStream in = status >= 400 ? connection.getErrorStream() : connection.getInputStream()) {
				final byte[] piece = new byte[16384];
				for (int got; in != null && (got = in.read(piece)) > 0;) {
					body.write(piece, 0, got);
					if (body.size() > most_bytes) return new String[] { "0", "0", "", "too long an answer" };
				}
			}
			return new String[] { String.valueOf(status), later, body.toString("UTF-8"), "" };
		} catch (IOException | RuntimeException why) {
			final String said = why.getLocalizedMessage();
			return new String[] { "0", "0", "", said == null ? why.toString() : said };
		} finally {
			if (connection != null) connection.disconnect();
		}
	}
}
