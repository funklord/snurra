#ifndef SNURRA_FLAC_FILE_H
#define SNURRA_FLAC_FILE_H

#include <QString>

#include <cstdint>
#include <memory>

struct snurra_flac_encoding;

/*
 * Stereo sound into a FLAC file, 24 bits, as it comes: a render's
 * (render.h) and a recording's (recording.h); in 16, stems (stem_sum.h). One thread's at a time.
 */
class snurra_flac_file {
public:
	snurra_flac_file();
	~snurra_flac_file();

	/* `as_it_comes`: each piece handed to the disk as it is made, so what
	 * is written so far plays though the program never came to finish()
	 * -- a recording's; a render made in one go has no use for it. False
	 * with the reason in error(), as the others. */
	bool open(const QString &path, int rate, bool as_it_comes = false, int bits = 24);
	/* Interleaved; past full scale, cut at it, as an output is. */
	bool write(const float *sound, int frames);
	/* The last of it, and the length in its header. Closed either way. */
	bool finish();

	int64_t frames() const { return m_frames; }
	QString error() const { return m_error; }

private:
	bool send(int frames);
	bool failed(const QString &what, int code);
	std::unique_ptr<snurra_flac_encoding> m_out;
	int64_t m_frames = 0;
	QString m_error;
};

#endif
