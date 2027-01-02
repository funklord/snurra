package se.vibes.snurra;

import java.io.Closeable;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;

import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;

/*
 * A server reached over Android's own TLS (src/broadcast.cpp), where the
 * kit's FFmpeg would need an OpenSSL carried along: a port on this phone
 * that takes one connection, and hands what comes either way on to the
 * server, whose certificate and name are checked first. Made at once: the
 * server is gone to on a thread of its own, so that whoever waits for it
 * can let go at any moment, by close().
 */
public final class snurra_tls implements Closeable {
	private final ServerSocket door;
	private volatile Socket near, far;
	private volatile boolean closed;
	private volatile String failed = "";

	public snurra_tls(String host, int port, int timeout_ms) throws IOException {
		door = new ServerSocket(0, 1, InetAddress.getByName("127.0.0.1"));
		door.setSoTimeout(timeout_ms);
		new Thread(() -> go(host, port, timeout_ms), "snurra tls").start();
	}

	public int port() {
		return door.getLocalPort();
	}

	/* Why the server was not reached; empty where it was. */
	public String why() {
		return failed;
	}

	/* TLS over `plain`, connected, its certificate and name checked. */
	static SSLSocket safe(Socket plain, String host, int port, int timeout_ms) throws IOException {
		final SSLSocket safe = (SSLSocket) ((SSLSocketFactory) SSLSocketFactory.getDefault()).createSocket(plain, host, port, true);
		final SSLParameters checked = safe.getSSLParameters();
		checked.setEndpointIdentificationAlgorithm("HTTPS");   /* the name too, which a bare socket takes as it comes */
		safe.setSSLParameters(checked);
		safe.setSoTimeout(timeout_ms);
		safe.startHandshake();
		return safe;
	}

	private void go(String host, int port, int timeout_ms) {
		try {
			near = door.accept();
			door.close();
			final Socket plain = new Socket();
			far = plain;
			if (closed) throw new IOException("let go of");
			plain.connect(new InetSocketAddress(host, port), timeout_ms);
			final SSLSocket safe = safe(plain, host, port, timeout_ms);
			far = safe;
			safe.setSoTimeout(0);
			final Thread back = new Thread(() -> pass(safe, near), "snurra tls back");
			back.start();
			pass(near, safe);
		} catch (IOException | RuntimeException why) {
			final String said = why.getLocalizedMessage();
			if (!closed) failed = said == null ? why.toString() : said;
			close();
		}
	}

	private void pass(Socket from, Socket to) {
		try {
			final InputStream in = from.getInputStream();
			final OutputStream out = to.getOutputStream();
			final byte[] piece = new byte[16384];
			for (int got; (got = in.read(piece)) > 0;) {
				out.write(piece, 0, got);
				out.flush();
			}
		} catch (IOException ended) {
			/* One end gone: both are let go of, and FFmpeg says it was lost. */
		}
		close();
	}

	@Override
	public void close() {
		closed = true;
		for (Closeable one : new Closeable[] { door, near, far }) {
			try {
				if (one != null) one.close();
			} catch (IOException gone) {
				/* Gone already. */
			}
		}
	}
}
