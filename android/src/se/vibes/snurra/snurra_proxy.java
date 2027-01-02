package se.vibes.snurra;

import java.io.ByteArrayOutputStream;
import java.io.Closeable;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.Collections;
import java.util.HashSet;
import java.util.Set;

/*
 * The way to an https address for the kit's FFmpeg, which has no OpenSSL
 * (src/bytes_input.cpp): an http proxy on this phone that it reads through.
 * Asked for http://host:443/path, it goes there over Android's own TLS, the
 * certificate and the name checked, and hands back what comes. The seeking,
 * the playlists and a radio's titles stay FFmpeg's.
 *
 * Only what the app itself asked for is fetched: a request must carry the
 * word made here, or any other app on the phone could go through it.
 */
public final class snurra_proxy {
	private static final int MOST_HEAD = 65536;
	private static final String WORD_HEADER = "x-snurra-word:";
	private static snurra_proxy the_one;

	private final ServerSocket door;
	private final String word;
	private final int timeout_ms;
	/* "host:port" of those reached over TLS: the rest as they are, a server
	 * that points from https to http among them. */
	private final Set<String> secure = Collections.synchronizedSet(new HashSet<>());

	private snurra_proxy(String word, int timeout_ms) throws IOException {
		this.word = word;
		this.timeout_ms = timeout_ms;
		door = new ServerSocket(0, 16, InetAddress.getByName("127.0.0.1"));
		final Thread doorman = new Thread(this::take, "snurra proxy");
		doorman.setDaemon(true);
		doorman.start();
	}

	/* Its port, begun the first time; -1 where it cannot be. */
	public static synchronized int port(String word, int timeout_ms) {
		try {
			if (the_one == null) the_one = new snurra_proxy(word, timeout_ms);
			return the_one.door.getLocalPort();
		} catch (IOException | RuntimeException why) {
			return -1;
		}
	}

	/* That `host:port` is one of TLS. */
	public static synchronized void secure(String authority) {
		if (the_one != null) the_one.secure.add(authority.toLowerCase());
	}

	private void take() {
		for (;;) {
			try {
				final Socket near = door.accept();
				final Thread one = new Thread(() -> serve(near), "snurra proxied");
				one.setDaemon(true);
				one.start();
			} catch (IOException | RuntimeException gone) {
				if (door.isClosed()) return;
			}
		}
	}

	/* A head as it comes, its blank line with it; empty at the end. */
	private static String head(InputStream in) throws IOException {
		final ByteArrayOutputStream said = new ByteArrayOutputStream();
		for (int tail = 0; tail != 0x0d0a0d0a;) {
			final int one = in.read();
			if (one < 0) return "";
			said.write(one);
			tail = tail << 8 | one;
			if (said.size() > MOST_HEAD) throw new IOException("too long a head");
		}
		return said.toString("ISO-8859-1");
	}

	private void serve(Socket near) {
		Socket far = null;
		try {
			near.setSoTimeout(timeout_ms);
			final InputStream asked = near.getInputStream();
			final OutputStream answer = near.getOutputStream();
			final String[] lines = head(asked).split("\r\n");
			final String[] first = lines[0].split(" ");
			if (first.length != 3) return;
			boolean ours = false;
			for (String line : lines) ours |= line.toLowerCase().startsWith(WORD_HEADER) && line.substring(WORD_HEADER.length()).trim().equals(word);
			if (!ours) {
				refuse(answer, "403 Not for you");
				return;
			}
			/* Split here, and not by URI: that refuses a "|" in an address, and
			 * says no host where there is a "_" in it. Both are met. */
			final String rest = first[1].replaceFirst("^(?i)http://", "");
			final int slash = rest.replace('?', '/').indexOf('/');
			final String authority = (slash < 0 ? rest : rest.substring(0, slash)).replaceFirst("^.*@", "");
			final String after = slash < 0 ? "/" : rest.substring(slash);
			final int colon = authority.indexOf(':', authority.lastIndexOf(']') + 1);
			final String host = colon < 0 ? authority : authority.substring(0, colon);
			final int port = colon < 0 ? 80 : Integer.parseInt(authority.substring(colon + 1));
			final boolean safe = secure.contains((host + ":" + port).toLowerCase());
			try {
				far = new Socket();
				far.connect(new InetSocketAddress(host.replaceAll("^\\[|\\]$", ""), port), timeout_ms);
				if (safe) far = snurra_tls.safe(far, host, port, timeout_ms);
			} catch (IOException | RuntimeException why) {
				android_log(host + ": " + why);
				refuse(answer, "502 Not reached");
				return;
			}
			far.setSoTimeout(timeout_ms);

			/* Its path alone, one answer to a connection, and the server's own
			 * name without the port a browser would not say. */
			final String path = after.startsWith("/") ? after : "/" + after;
			final StringBuilder request = new StringBuilder(first[0] + " " + path + " HTTP/1.1\r\n");
			for (int i = 1; i < lines.length; ++i) {
				final String name = lines[i].toLowerCase();
				if (name.startsWith(WORD_HEADER) || name.startsWith("connection:") || name.startsWith("proxy-") || name.startsWith("host:") || lines[i].isEmpty()) continue;
				request.append(lines[i]).append("\r\n");
			}
			request.append("Host: ").append(host).append(port == (safe ? 443 : 80) ? "" : ":" + port).append("\r\nConnection: close\r\n\r\n");
			final OutputStream out = far.getOutputStream();
			out.write(request.toString().getBytes(StandardCharsets.ISO_8859_1));
			out.flush();

			/* Where it points on to, as an address to be asked for here. */
			final InputStream in = far.getInputStream();
			final StringBuilder said = new StringBuilder();
			for (String line : head(in).split("\r\n")) {
				String told = line;
				if (line.toLowerCase().startsWith("location:")) told = "Location: " + plain(line.substring(9).trim());
				else if (line.toLowerCase().startsWith("connection:")) continue;
				if (!told.isEmpty()) said.append(told).append("\r\n");
			}
			if (said.length() == 0) {
				refuse(answer, "502 No answer");
				return;
			}
			answer.write((said + "Connection: close\r\n\r\n").getBytes(StandardCharsets.ISO_8859_1));
			answer.flush();

			/* FFmpeg says nothing more, and hangs up when it has had enough: a
			 * radio's silence is not that, so the far end may be as quiet as
			 * the near end lets it. */
			watch(near, asked, far);
			far.setSoTimeout(0);
			final byte[] piece = new byte[16384];
			for (int got; (got = in.read(piece)) > 0;) {
				answer.write(piece, 0, got);
				answer.flush();
			}
		} catch (IOException | RuntimeException ended) {
			/* One end gone, or words that are no request: both let go of. */
		} finally {
			close(near);
			close(far);
		}
	}

	/* The near end hung up: the far one is let go of, whatever it waits for. */
	private static void watch(Socket near, InputStream asked, Socket far) throws IOException {
		near.setSoTimeout(0);
		final Thread one = new Thread(() -> {
			try {
				while (asked.read() >= 0) {
					/* Nothing more is asked on this connection. */
				}
			} catch (IOException gone) {
				/* Gone already. */
			}
			close(far);
		}, "snurra proxy watch");
		one.setDaemon(true);
		one.start();
	}

	/* An https address as the http one that means it here. */
	private String plain(String address) {
		if (!address.regionMatches(true, 0, "https://", 0, 8)) return address;
		final String rest = address.substring(8);
		final int end = rest.replace('?', '/').replace('#', '/').indexOf('/');
		String authority = end < 0 ? rest : rest.substring(0, end);
		final String path = end < 0 ? "/" : rest.substring(end);
		if (!authority.substring(authority.lastIndexOf(']') + 1).contains(":")) authority += ":443";
		secure.add(authority.substring(authority.lastIndexOf('@') + 1).toLowerCase());
		return "http://" + authority + path;
	}

	private static void refuse(OutputStream answer, String why) throws IOException {
		answer.write(("HTTP/1.1 " + why + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n").getBytes(StandardCharsets.ISO_8859_1));
		answer.flush();
	}

	private static void android_log(String what) {
		System.err.println("snurra proxy: " + what);   /* logcat's, on a phone */
	}

	private static void close(Closeable one) {
		try {
			if (one != null) one.close();
		} catch (IOException gone) {
			/* Gone already. */
		}
	}
}
