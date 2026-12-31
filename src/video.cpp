#include "snurra/video.h"
#include "snurra/source.h"
#include "snurra/clock.h"

#include "snurra/bytes_input.h"
#include "snurra/subtitles.h"
#include "snurra/app_state.h"

#include <QFile>
#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#endif
#include <QLoggingCategory>
#include <QTransform>

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/hwcontext.h>
#if defined(Q_OS_ANDROID) && defined(CONFIG_SNURRA_VIDEO_HWDEC)
#include <libavcodec/jni.h>
#endif
/* FFmpeg's CUDA header without CUDA's own: the context is a pointer. */
#define CUDA_VERSION 0
typedef struct CUctx_st *CUcontext;
typedef struct CUstream_st *CUstream;
#include <libavutil/hwcontext_cuda.h>
#include <libavutil/pixdesc.h>
#if SNURRA_SWSCALE
#include <libswscale/swscale.h>
#endif
}

Q_LOGGING_CATEGORY(video_log, "snurra.video", QtInfoMsg)

namespace {

constexpr size_t AHEAD = 6;                 /* frames decoded ahead of the target */
constexpr int64_t JUMP_US = 1000000;        /* further ahead than this: seek, not decode through */
constexpr int WIDEST = 1280;                /* until told how wide it is shown: set_shown_width */
const AVRational MICROSECONDS{ 1, 1000000 };

/*
 * A decoded picture as RGB, at most WIDEST wide, sampled straight to that
 * size so the work is bounded by what is shown. Without libswscale, which
 * this machine's FFmpeg has no headers for and a tiny player need not
 * link: the YUV layouts decoders give -- planar 4:2:0, 4:2:2 and 4:4:4,
 * NV12/NV21, and their 10-bit kin (planar 10-bit, P010), which HEVC and
 * AV1 releases are mostly in -- in the matrix (BT.601, 709 or 2020) and
 * range (limited or full) the stream says. A 10-bit sample is read in the
 * 8-bit scale the matrix works in. Any other layout gives no picture.
 */
/* The picture's size here: at most `widest` wide, its shape kept. */
QSize shown_size(const AVFrame *from, int widest) {
	int width = from->width;
	int height = from->height;
	/* Pixels that are not square -- a DVD's 720 wide for 4:3 or 16:9,
	 * anamorphic releases -- shown at the shape they are meant. */
	const AVRational aspect = from->sample_aspect_ratio;
	if (aspect.num > 0 && aspect.den > 0 && aspect.num != aspect.den)
		width = int(std::lround(double(width) * aspect.num / aspect.den));
	if (width > widest) {
		height = int(int64_t(height) * widest / width);
		width = widest;
	}
	return QSize(width, height);
}

/*
 * Pictures already RGB, or near it: packed RGB in any byte order (screen
 * recordings, PNG, QuickTime Animation), a palette (GIF) and grey. Null for
 * any other layout, which the YUV path below then takes.
 */
QImage packed_to_rgb(const AVFrame *from, int widest) {
	const AVPixelFormat format = AVPixelFormat(from->format);
	int size = 0;          /* bytes a pixel */
	int r = 0, g = 0, b = 0;
	bool palette = false;
	bool grey = false;
	switch (format) {
	case AV_PIX_FMT_RGB24: size = 3; r = 0; g = 1; b = 2; break;
	case AV_PIX_FMT_BGR24: size = 3; r = 2; g = 1; b = 0; break;
	case AV_PIX_FMT_RGBA: case AV_PIX_FMT_RGB0: size = 4; r = 0; g = 1; b = 2; break;
	case AV_PIX_FMT_BGRA: case AV_PIX_FMT_BGR0: size = 4; r = 2; g = 1; b = 0; break;
	case AV_PIX_FMT_ARGB: case AV_PIX_FMT_0RGB: size = 4; r = 1; g = 2; b = 3; break;
	case AV_PIX_FMT_ABGR: case AV_PIX_FMT_0BGR: size = 4; r = 3; g = 2; b = 1; break;
	case AV_PIX_FMT_PAL8: size = 1; palette = true; break;
	case AV_PIX_FMT_GRAY8: size = 1; grey = true; break;
	default: return QImage();
	}
	const QSize shown = shown_size(from, widest);
	if (shown.isEmpty()) return QImage();
	QImage image(shown, QImage::Format_RGB32);
	/* Which source byte each column shown starts at, once for the frame. */
	std::vector<int> columns(static_cast<size_t>(shown.width()));
	for (int x = 0; x < shown.width(); ++x) columns[size_t(x)] = int(int64_t(x) * from->width / shown.width()) * size;
	for (int y = 0; y < shown.height(); ++y) {
		const int sy = int(int64_t(y) * from->height / shown.height());
		const uint8_t *row = from->data[0] + int64_t(sy) * from->linesize[0];
		QRgb *out = reinterpret_cast<QRgb *>(image.scanLine(y));
		for (int x = 0; x < shown.width(); ++x) {
			const uint8_t *p = row + columns[size_t(x)];
			if (palette) {
				uint32_t entry = 0;   /* 0xAARRGGBB, native order (FFmpeg's PAL8) */
				std::memcpy(&entry, from->data[1] + 4 * p[0], 4);
				out[x] = qRgb(int(entry >> 16 & 0xff), int(entry >> 8 & 0xff), int(entry & 0xff));
			} else if (grey) {
				out[x] = qRgb(p[0], p[0], p[0]);
			} else {
				out[x] = qRgb(p[r], p[g], p[b]);
			}
		}
	}
	return image;
}

/*
 * Rows [0, height) converted in bands, one a thread, at most four and no
 * more than half the cores, each band at least 64 rows: a frame's rows
 * are each the image's own, so they need no lock. One thread converted a
 * 4K film at 60 to 13 pictures a second, even with its helpers inlined
 * (2026-11-14); a phone has the cores too.
 */
/* Rows in bands on threads of their own; what they cost, every band's
 * thread's own processor time summed, in ns: the work a picture is, not
 * how long it waited. */
template <typename rows_t> int64_t in_bands(int height, const rows_t &rows) {
	std::atomic<int64_t> bands_ns{ 0 };
	const int cores = int(std::max(1u, std::thread::hardware_concurrency()));
	const int bands = std::clamp(std::min(4, cores / 2), 1, std::max(1, height / 64));
	auto timed = [&rows, &bands_ns](int from, int to) {
		const int64_t began = snurra_thread_cpu_ns();
		rows(from, to);
		bands_ns.fetch_add(snurra_thread_cpu_ns() - began, std::memory_order_relaxed);
	};
	if (bands <= 1) {
		timed(0, height);
		return bands_ns.load();
	}
	std::vector<std::thread> others;
	for (int band = 1; band < bands; ++band)
		others.emplace_back([&timed, band, bands, height] { timed(height * band / bands, height * (band + 1) / bands); });
	timed(0, height / bands);
	for (std::thread &other : others) other.join();
	return bands_ns.load();
}

QImage to_rgb(const AVFrame *from, int widest, int64_t *spent_ns = nullptr) {
	if (QImage packed = packed_to_rgb(from, widest); !packed.isNull()) return packed;
	const AVPixelFormat format = AVPixelFormat(from->format);
	int x_shift = 0;
	int y_shift = 0;
	bool interleaved = false;   /* NV12: one plane of Cb Cr pairs */
	bool swapped = false;       /* NV21: Cr Cb */
	bool full = from->color_range == AVCOL_RANGE_JPEG;
	bool wide = false;      /* 16-bit samples */
	double divisor = 1;     /* to the 8-bit scale: 10 bits low, or high (P010) */
	switch (format) {
	case AV_PIX_FMT_YUV420P10LE: wide = true; divisor = 4; x_shift = y_shift = 1; break;
	case AV_PIX_FMT_YUV422P10LE: wide = true; divisor = 4; x_shift = 1; break;
	case AV_PIX_FMT_YUV444P10LE: wide = true; divisor = 4; break;
	case AV_PIX_FMT_P010LE: wide = true; divisor = 256; x_shift = y_shift = 1; interleaved = true; break;
	case AV_PIX_FMT_YUVJ420P: full = true; [[fallthrough]];
	case AV_PIX_FMT_YUV420P:
	case AV_PIX_FMT_YUVA420P: x_shift = y_shift = 1; break;   /* the alpha plane, a fourth, unread */
	case AV_PIX_FMT_YUVJ422P: full = true; [[fallthrough]];
	case AV_PIX_FMT_YUV422P: x_shift = 1; break;
	case AV_PIX_FMT_YUVJ444P: full = true; [[fallthrough]];
	case AV_PIX_FMT_YUV444P: break;
	case AV_PIX_FMT_NV21: swapped = true; [[fallthrough]];
	case AV_PIX_FMT_NV12: x_shift = y_shift = 1; interleaved = true; break;
	default: return QImage();
	}
	double kr = 0.299;
	double kb = 0.114;
	if (from->colorspace == AVCOL_SPC_BT709) {
		kr = 0.2126;
		kb = 0.0722;
	} else if (from->colorspace == AVCOL_SPC_BT2020_NCL || from->colorspace == AVCOL_SPC_BT2020_CL) {
		kr = 0.2627;
		kb = 0.0593;
	}
	const double kg = 1 - kr - kb;
	const double y_scale = full ? 1.0 / 255 : 1.0 / 219;
	const double y_zero = full ? 0 : 16;
	const double c_scale = full ? 1.0 / 255 : 1.0 / 224;

	const QSize shown = shown_size(from, widest);
	const int width = shown.width();
	const int height = shown.height();
	if (width <= 0 || height <= 0) return QImage();
	QImage image(width, height, QImage::Format_RGB32);

	/*
	 * In whole numbers, from tables made once a frame: a sample's part in
	 * each of R, G and B, at 16 bits of fraction. The same arithmetic as
	 * the matrix written out -- r = l + 2(1 - kr) v, b = l + 2(1 - kb) u,
	 * g = (l - kr r - kb b) / kg -- to within one step of 255, where the
	 * same in doubles, a 64-bit divide and a rounding on every pixel,
	 * kept a 1080p film to 13 frames a second (measured 2026-11-13).
	 * Samples of more than 8 bits are taken to 8 first: the picture is
	 * shown at 8 bits a colour either way.
	 */
	constexpr int ONE = 1 << 16;
	int luma_part[256];
	int r_from_v[256], g_from_u[256], g_from_v[256], b_from_u[256];
	for (int i = 0; i < 256; ++i) {
		const double l = (i - y_zero) * y_scale;
		const double c = (i - 128) * c_scale;
		luma_part[i] = int(std::lround(l * 255 * ONE));
		r_from_v[i] = int(std::lround(2 * (1 - kr) * c * 255 * ONE));
		b_from_u[i] = int(std::lround(2 * (1 - kb) * c * 255 * ONE));
		/* g = l - (kr * 2(1-kr) v + kb * 2(1-kb) u) / kg */
		g_from_v[i] = int(std::lround(-kr * 2 * (1 - kr) * c / kg * 255 * ONE));
		g_from_u[i] = int(std::lround(-kb * 2 * (1 - kb) * c / kg * 255 * ONE));
	}
	/* Inlined by force: this runs for every sample of every frame, and the
	 * player is built -Os, which made each a call -- a 4K film at 60 fell
	 * from 44 pictures a second to 6 (2026-11-14). */
	auto to_byte = [](int v) __attribute__((always_inline)) {
		const int byte = (v + ONE / 2) >> 16;
		return byte < 0 ? 0 : byte > 255 ? 255 : byte;
	};
	const int shift = divisor == 256 ? 8 : divisor == 4 ? 2 : 0;
	/* qRgb, which -Os left a call (perf, 2026-11-14). */
	auto pixel = [](int r, int g, int b) __attribute__((always_inline)) {
		return QRgb(0xff000000u | (unsigned(r) << 16) | (unsigned(g) << 8) | unsigned(b));
	};
	auto sample = [wide, shift](const uint8_t *row, int i) __attribute__((always_inline)) -> int {
		if (!wide) return row[i];
		uint16_t value = 0;
		std::memcpy(&value, row + 2 * i, 2);
		return std::min(255, value >> shift);
	};
	/* Which source column each column shown is from, once for the frame. */
	std::vector<int> columns(static_cast<size_t>(width) + 1);
	for (int x = 0; x <= width; ++x) columns[size_t(x)] = int(int64_t(x) * from->width / width);

	/*
	 * Shown at half the film's width or less -- a 1080p film in a drawer
	 * 200 wide -- each pixel is the mean of the samples it covers, luma
	 * and chroma alike, before the matrix: one picked of every five or
	 * ten shimmered on fine detail (the holder, 2026-11-13: "could do with
	 * some anti-aliasing"), and stripes finer than the step came out one
	 * colour. Every sample of the film is read, so it costs what a
	 * picture the film's size would, less the matrix.
	 */
	if (from->width >= 2 * width && from->height >= 2 * height) {
		const int chroma_width = (from->width + (1 << x_shift) - 1) >> x_shift;
		/* Each column's span, luma and chroma, once: a divide a pixel --
		 * three, luma and both chroma -- kept a 4K film shown 1280 wide to
		 * 16 frames a second of 25 (2026-11-13). */
		std::vector<int> luma_from(static_cast<size_t>(width));
		std::vector<int> luma_to(static_cast<size_t>(width));
		std::vector<int> chroma_from(static_cast<size_t>(width));
		std::vector<int> chroma_to(static_cast<size_t>(width));
		std::vector<float> luma_across(static_cast<size_t>(width));     /* 1 / the columns each spans */
		std::vector<float> chroma_across(static_cast<size_t>(width));
		for (int x = 0; x < width; ++x) {
			const int x0 = columns[size_t(x)];
			const int x1 = std::max(x0 + 1, columns[size_t(x) + 1]);
			luma_from[size_t(x)] = x0;
			luma_to[size_t(x)] = x1;
			chroma_from[size_t(x)] = x0 >> x_shift;
			chroma_to[size_t(x)] = std::min(chroma_width, std::max((x0 >> x_shift) + 1, ((x1 - 1) >> x_shift) + 1));
			luma_across[size_t(x)] = 1.0f / float(x1 - x0);
			chroma_across[size_t(x)] = 1.0f / float(chroma_to[size_t(x)] - chroma_from[size_t(x)]);
		}
		const int64_t spent = in_bands(height, [&](int band_from, int band_to) {
			std::vector<int> luma_sum(static_cast<size_t>(from->width));
			std::vector<int> cb_sum(static_cast<size_t>(chroma_width));
			std::vector<int> cr_sum(static_cast<size_t>(chroma_width));
			for (int y = band_from; y < band_to; ++y) {
				const int y0 = int(int64_t(y) * from->height / height);
				const int y1 = std::max(y0 + 1, int(int64_t(y + 1) * from->height / height));
				std::fill(luma_sum.begin(), luma_sum.end(), 0);
				std::fill(cb_sum.begin(), cb_sum.end(), 0);
				std::fill(cr_sum.begin(), cr_sum.end(), 0);
				/*
				 * The 8-bit planar case -- nearly every film -- in loops with
				 * no test a sample: -Os keeps a loop-invariant test inside its
				 * loop where -O2 would hoist it, and the `wide` and
				 * `interleaved` tests read a sample cost the 4K conversion a
				 * sixth of its time (perf, 2026-11-14).
				 */
				int *const luma_into = luma_sum.data();
				const int film_width = from->width;
				if (wide)
					for (int sy = y0; sy < y1; ++sy) {
						const uint8_t *luma = from->data[0] + int64_t(sy) * from->linesize[0];
						for (int sx = 0; sx < film_width; ++sx) luma_into[sx] += sample(luma, sx);
					}
				const int c0 = y0 >> y_shift;
				const int c1 = std::max(c0 + 1, ((y1 - 1) >> y_shift) + 1);
				for (int cy = c0; cy < c1; ++cy) {
					const uint8_t *cb_row = from->data[1] + int64_t(cy) * from->linesize[1];
					const uint8_t *cr_row = interleaved ? cb_row : from->data[2] + int64_t(cy) * from->linesize[2];
					if (!wide && !interleaved) {
						int *const cb_into = cb_sum.data();
						int *const cr_into = cr_sum.data();
						for (int cx = 0; cx < chroma_width; ++cx) {
							cb_into[cx] += cb_row[cx];
							cr_into[cx] += cr_row[cx];
						}
						continue;
					}
					for (int cx = 0; cx < chroma_width; ++cx) {
						int cb = interleaved ? sample(cb_row, 2 * cx) : sample(cb_row, cx);
						int cr = interleaved ? sample(cr_row, 2 * cx + 1) : sample(cr_row, cx);
						if (swapped) std::swap(cb, cr);
						cb_sum[size_t(cx)] += cb;
						cr_sum[size_t(cx)] += cr;
					}
				}
				QRgb *out = reinterpret_cast<QRgb *>(image.scanLine(y));
				const float luma_rows = 1.0f / float(y1 - y0);
				const float chroma_rows = 1.0f / float(c1 - c0);
				for (int x = 0; x < width; ++x) {
					const int x0 = luma_from[size_t(x)];
					const int x1 = luma_to[size_t(x)];
					int l = 0;
					if (wide) {
						for (int sx = x0; sx < x1; ++sx) l += luma_sum[size_t(sx)];
					} else {
						/* 8 bits: straight from the film's rows, with no sums
						 * kept between -- a write a sample, which -Os does not
						 * vectorise, was most of what was left. */
						for (int sy = y0; sy < y1; ++sy) {
							const uint8_t *luma = from->data[0] + int64_t(sy) * from->linesize[0];
							for (int sx = x0; sx < x1; ++sx) l += luma[sx];
						}
					}
					const int cx0 = chroma_from[size_t(x)];
					const int cx1 = chroma_to[size_t(x)];
					int cb = 0;
					int cr = 0;
					for (int cx = cx0; cx < cx1; ++cx) {
						cb += cb_sum[size_t(cx)];
						cr += cr_sum[size_t(cx)];
					}
					/* A multiply: a divide a pixel was a twenty-fifth of the time. */
					const float luma_each = luma_rows * luma_across[size_t(x)];
					const float chroma_each = chroma_rows * chroma_across[size_t(x)];
					const int lv = luma_part[std::min(255, int(float(l) * luma_each + 0.5f))];
					const int cbv = std::min(255, int(float(cb) * chroma_each + 0.5f));
					const int crv = std::min(255, int(float(cr) * chroma_each + 0.5f));
					out[x] = pixel(to_byte(lv + r_from_v[crv]), to_byte(lv + g_from_u[cbv] + g_from_v[crv]), to_byte(lv + b_from_u[cbv]));
				}
			}
		});
		if (spent_ns) *spent_ns += spent;
		return image;
	}
	/*
	 * Nearer the film's width than half -- a 4K film full screen at 2560,
	 * 1080p in a window -- each pixel is the sample under it. The 8-bit
	 * planar case, nearly every film, in a loop with no test a pixel and
	 * each column's chroma found once: with the tests for wide and
	 * interleaved samples inside it, as -Os leaves them, a 4K film at 2560
	 * took 66 ms of a processor a frame, 1.6 cores at 25 (2026-12-22).
	 */
	if (!wide && !interleaved) {
		std::vector<int> chroma_columns(static_cast<size_t>(width));
		for (int x = 0; x < width; ++x) chroma_columns[size_t(x)] = columns[size_t(x)] >> x_shift;
		const int *const luma_at = columns.data();
		const int *const chroma_at = chroma_columns.data();
		const int64_t spent = in_bands(height, [&](int band_from, int band_to) {
			for (int y = band_from; y < band_to; ++y) {
				const int sy = int(int64_t(y) * from->height / height);
				const uint8_t *const luma = from->data[0] + int64_t(sy) * from->linesize[0];
				const int cy = sy >> y_shift;
				const uint8_t *const cb_row = from->data[swapped ? 2 : 1] + int64_t(cy) * from->linesize[swapped ? 2 : 1];
				const uint8_t *const cr_row = from->data[swapped ? 1 : 2] + int64_t(cy) * from->linesize[swapped ? 1 : 2];
				QRgb *const out = reinterpret_cast<QRgb *>(image.scanLine(y));
				for (int x = 0; x < width; ++x) {
					const int cx = chroma_at[x];
					const int cb = cb_row[cx];
					const int cr = cr_row[cx];
					const int l = luma_part[luma[luma_at[x]]];
					out[x] = pixel(to_byte(l + r_from_v[cr]), to_byte(l + g_from_u[cb] + g_from_v[cr]), to_byte(l + b_from_u[cb]));
				}
			}
		});
		if (spent_ns) *spent_ns += spent;
		return image;
	}
	const int64_t spent = in_bands(height, [&](int band_from, int band_to) {
		for (int y = band_from; y < band_to; ++y) {
			const int sy = int(int64_t(y) * from->height / height);
			const uint8_t *luma = from->data[0] + int64_t(sy) * from->linesize[0];
			const int cy = sy >> y_shift;
			const uint8_t *cb_row = from->data[1] + int64_t(cy) * from->linesize[1];
			const uint8_t *cr_row = interleaved ? cb_row : from->data[2] + int64_t(cy) * from->linesize[2];
			QRgb *out = reinterpret_cast<QRgb *>(image.scanLine(y));
			for (int x = 0; x < width; ++x) {
				const int sx = columns[size_t(x)];
				const int cx = sx >> x_shift;
				int cb = interleaved ? sample(cb_row, 2 * cx) : sample(cb_row, cx);
				int cr = interleaved ? sample(cr_row, 2 * cx + 1) : sample(cr_row, cx);
				if (swapped) std::swap(cb, cr);
				const int l = luma_part[sample(luma, sx)];
				out[x] = pixel(to_byte(l + r_from_v[cr]), to_byte(l + g_from_u[cb] + g_from_v[cr]), to_byte(l + b_from_u[cb]));
			}
		}
	});
	if (spent_ns) *spent_ns += spent;
	return image;
}

#if SNURRA_SWSCALE
/*
 * libswscale's conversion, where the build has it (snurra.pri): the same
 * picture at the same size as to_rgb's, its colour matrix and range as
 * the frame says them, area-averaged where it is far smaller, bilinear
 * otherwise. One a reader, its context kept while the frames stay alike.
 * Empty where libswscale takes not the frame's format: to_rgb then.
 */
struct scaler_t {
	SwsContext *context = nullptr;
	int flags = 0;
	int colorspace = -2, range = -2;
	~scaler_t() { sws_freeContext(context); }
};

QImage scaled_rgb(scaler_t &scaler, const AVFrame *from, int widest, int64_t *spent_ns) {
	const AVPixelFormat format = AVPixelFormat(from->format);
	if (!sws_isSupportedInput(format)) return QImage();
	const QSize shown = shown_size(from, widest);
	if (shown.width() <= 0 || shown.height() <= 0) return QImage();
	const int64_t began = snurra_thread_cpu_ns();
	const int flags = from->width >= 2 * shown.width() ? SWS_AREA : SWS_FAST_BILINEAR;
	SwsContext *context = sws_getCachedContext(scaler.context, from->width, from->height, format, shown.width(), shown.height(), AV_PIX_FMT_BGRA,
	                                           flags | SWS_ACCURATE_RND, nullptr, nullptr, nullptr);
	if (!context) return QImage();
	if (context != scaler.context) scaler.colorspace = scaler.range = -2;
	scaler.context = context;
	/* The matrix as to_rgb takes it: BT.709 or BT.2020 where said, else
	 * BT.601; full range where the frame says JPEG's. */
	const int colorspace = from->colorspace == AVCOL_SPC_BT709 ? SWS_CS_ITU709
	                       : (from->colorspace == AVCOL_SPC_BT2020_NCL || from->colorspace == AVCOL_SPC_BT2020_CL) ? SWS_CS_BT2020
	                                                                                                             : SWS_CS_DEFAULT;
	const bool jpeg = from->color_range == AVCOL_RANGE_JPEG || format == AV_PIX_FMT_YUVJ420P || format == AV_PIX_FMT_YUVJ422P || format == AV_PIX_FMT_YUVJ444P;
	if (colorspace != scaler.colorspace || int(jpeg) != scaler.range) {
		sws_setColorspaceDetails(context, sws_getCoefficients(colorspace), jpeg ? 1 : 0, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
		scaler.colorspace = colorspace;
		scaler.range = int(jpeg);
	}
	QImage image(shown, QImage::Format_RGB32);   /* BGRA in memory, here */
	uint8_t *into[4] = { image.bits(), nullptr, nullptr, nullptr };
	const int stride[4] = { int(image.bytesPerLine()), 0, 0, 0 };
	if (sws_scale(context, from->data, from->linesize, 0, from->height, into, stride) <= 0) return QImage();
	if (spent_ns) *spent_ns += snurra_thread_cpu_ns() - began;
	return image;
}
#endif

/*
 * The frame's planes as they are, for a view that turns them into colour
 * itself: planar YUV or NV12 in bytes, and with `deep` planar 9- to 16-bit
 * and P010, a reference to the decoder's buffers held as long as they are.
 * Null for any other layout (RGB, a palette, a picture still on the
 * graphics card): converted here then.
 */
std::shared_ptr<const snurra_video_planes> planes_of(const AVFrame *from, int rotation, bool deep) {
	const AVPixelFormat format = AVPixelFormat(from->format);
	const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get(format);
	if (!desc || from->width <= 0 || from->height <= 0) return nullptr;
	auto planes = std::make_shared<snurra_video_planes>();
	if (format == AV_PIX_FMT_NV12) {
		planes->layout = snurra_video_planes::nv12;
	} else if (format == AV_PIX_FMT_P010LE) {
		if (!deep) return nullptr;
		planes->layout = snurra_video_planes::nv12;
		planes->deep = planes->high_bits = true;
		planes->depth = 10;
	} else {
		const uint64_t refused = AV_PIX_FMT_FLAG_RGB | AV_PIX_FMT_FLAG_PAL | AV_PIX_FMT_FLAG_BE | AV_PIX_FMT_FLAG_HWACCEL | AV_PIX_FMT_FLAG_BITSTREAM;
		if ((desc->flags & refused) || !(desc->flags & AV_PIX_FMT_FLAG_PLANAR) || desc->nb_components != 3) return nullptr;
		/* 8-bit, or with `deep` 9 to 16 in two bytes, the value low. */
		const int depth = desc->comp[0].depth;
		const int step = depth > 8 ? 2 : 1;
		if (depth > 8 && (!deep || depth > 16)) return nullptr;
		for (int c = 0; c < 3; ++c)
			if (desc->comp[c].depth != depth || desc->comp[c].plane != c || desc->comp[c].step != step || desc->comp[c].shift != 0) return nullptr;
		planes->layout = snurra_video_planes::planar;
		planes->deep = depth > 8;
		planes->depth = depth;
	}
	planes->chroma_shift_x = desc->log2_chroma_w;
	planes->chroma_shift_y = desc->log2_chroma_h;
	AVFrame *kept = av_frame_clone(from);
	if (!kept) return nullptr;
	planes->keep = std::shared_ptr<void>(kept, [](void *frame) {
		AVFrame *held = static_cast<AVFrame *>(frame);
		av_frame_free(&held);
	});
	planes->width = from->width;
	planes->height = from->height;
	for (int p = 0; p < (planes->layout == snurra_video_planes::nv12 ? 2 : 3); ++p) {
		planes->data[p] = kept->data[p];
		planes->stride[p] = kept->linesize[p];
		if (!planes->data[p] || planes->stride[p] <= 0) return nullptr;   /* a bottom-up picture, say: converted */
	}
	planes->matrix = from->colorspace == AVCOL_SPC_BT709 ? snurra_video_planes::bt709
	                 : (from->colorspace == AVCOL_SPC_BT2020_NCL || from->colorspace == AVCOL_SPC_BT2020_CL) ? snurra_video_planes::bt2020
	                                                                                                       : snurra_video_planes::bt601;
	planes->full_range = from->color_range == AVCOL_RANGE_JPEG || format == AV_PIX_FMT_YUVJ420P || format == AV_PIX_FMT_YUVJ422P
	                     || format == AV_PIX_FMT_YUVJ444P;
	planes->rotation = rotation;
	QSize shown = shown_size(from, INT_MAX);
	if (rotation == 90 || rotation == 270) shown.transpose();
	planes->shown = shown;
	return planes;
}

/*
 * Decoding on the graphics card (project.md #video-on-the-card): one
 * device of each kind for the whole program, made the first time a film
 * asks and kept, as making one takes a tenth of a second and a card's
 * memory; each decoder holds a reference. CUDA (NVIDIA's NVDEC), VAAPI
 * (Intel, AMD), VDPAU, in that order; none where the build or the
 * machine has none, or $SNURRA_HWDEC=0.
 */
struct hw_device_t {
	AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;
	AVBufferRef *device = nullptr;
	AVPixelFormat format = AV_PIX_FMT_NONE;
};

AVBufferRef *shared_device(AVHWDeviceType type) {
	static std::mutex mutex;
	static AVBufferRef *made[32] = {};
	static bool tried[32] = {};
	if (int(type) < 0 || int(type) >= 32) return nullptr;
	std::lock_guard<std::mutex> lock(mutex);
	if (!tried[type]) {
		tried[type] = true;
		const int made_it = av_hwdevice_ctx_create(&made[type], type, nullptr, nullptr, 0);
		if (made_it < 0) {
			char why[AV_ERROR_MAX_STRING_SIZE] = {};
			av_strerror(made_it, why, sizeof why);
			qCDebug(video_log, "no %s device for decoding on the graphics card: %s", av_hwdevice_get_type_name(type), why);
			made[type] = nullptr;
		} else {
			qCInfo(video_log, "films decoded on the graphics card where they can be, by %s", av_hwdevice_get_type_name(type));
		}
	}
	return made[type];
}

hw_device_t hw_device_for(const AVCodec *decoder) {
#ifndef CONFIG_SNURRA_VIDEO_HWDEC
	(void)decoder;
	return {};   /* built without it (Kconfig) */
#endif
	static const bool refused = qgetenv("SNURRA_HWDEC") == "0";
	if (refused) return {};
	for (const AVHWDeviceType type : { AV_HWDEVICE_TYPE_CUDA, AV_HWDEVICE_TYPE_VAAPI, AV_HWDEVICE_TYPE_VDPAU }) {
		for (int i = 0;; ++i) {
			const AVCodecHWConfig *config = avcodec_get_hw_config(decoder, i);
			if (!config) break;
			if (config->device_type != type || !(config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) continue;
			if (AVBufferRef *device = shared_device(type)) return { type, device, config->pix_fmt };
		}
	}
	return {};
}

/*
 * What the card's decoder is asked for, in pixels a second, by the films
 * decoded on it now, against what it can do: four 4K films kept the
 * RTX 3060's NVDEC at 90 to 99% (2026-12-22), and past that it falls
 * behind however free the processors are. A film that would take it over
 * is decoded on the processors, which have room. $SNURRA_HWDEC_BUDGET in
 * millions of pixels a second; 640, three 4K films at 25, by default.
 */
std::atomic<int64_t> &card_pixels() {
	static std::atomic<int64_t> used{ 0 };
	return used;
}

bool claim_card(int64_t pixels_per_s) {
	static const int64_t budget = [] {
		bool ok = false;
		const int64_t given = qEnvironmentVariable("SNURRA_HWDEC_BUDGET").toLongLong(&ok);
		return (ok && given > 0 ? given : 640) * 1000000;
	}();
	int64_t used = card_pixels().load();
	do {
		if (used > 0 && used + pixels_per_s > budget) {
			qCInfo(video_log, "the graphics card's decoder has %lld million pixels a second of %lld already: this film's %lld on the processors",
			       (long long)(used / 1000000), (long long)(budget / 1000000), (long long)(pixels_per_s / 1000000));
			return false;
		}
	} while (!card_pixels().compare_exchange_weak(used, used + pixels_per_s));
	return true;
}

#if defined(Q_OS_ANDROID) && defined(CONFIG_SNURRA_VIDEO_HWDEC)
/* MediaCodec's decoder for `id`, as FFmpeg names them, Java's machine
 * given to FFmpeg first, as they are Java's underneath; null where the
 * kit has none for it. */
const AVCodec *mediacodec_for(AVCodecID id) {
	static const bool refused = qgetenv("SNURRA_HWDEC") == "0";
	if (refused) return nullptr;
	static const bool given = [] {
		const int set = av_jni_set_java_vm(QJniEnvironment::javaVM(), nullptr);
		if (set < 0) qCWarning(video_log, "FFmpeg was not given Java's machine: MediaCodec will not be used");
		return set >= 0;
	}();
	if (!given) return nullptr;
	QByteArray name = avcodec_get_name(id);
	if (name == "mpeg2video") name = "mpeg2";
	return avcodec_find_decoder_by_name((name + "_mediacodec").constData());
}
#endif

/* The decoder's choice of layout: the card's where it is offered -- not
 * for a profile the card cannot decode, which FFmpeg then decodes on the
 * processors -- else the first the processors' decoder gives. */
AVPixelFormat choose_format(AVCodecContext *codec, const AVPixelFormat *offered) {
	const AVPixelFormat wanted = AVPixelFormat(reinterpret_cast<intptr_t>(codec->opaque));
	for (const AVPixelFormat *format = offered; *format != AV_PIX_FMT_NONE; ++format)
		if (*format == wanted) return wanted;
	qCInfo(video_log, "%s %dx%d is not decoded on the graphics card: by the processors", avcodec_get_name(codec->codec_id), codec->width, codec->height);
	for (const AVPixelFormat *format = offered; *format != AV_PIX_FMT_NONE; ++format) {
		const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get(*format);
		if (desc && !(desc->flags & AV_PIX_FMT_FLAG_HWACCEL)) return *format;
	}
	return offered[0];
}

/*
 * A frame decoded by CUDA, left where it is for a view that copies it on
 * the card (video_gl.h): its planes' card addresses, NV12 or P010, and
 * the context they are in. Null for any other.
 */
std::shared_ptr<const snurra_video_planes> planes_on_card(const AVFrame *from, int rotation, bool deep) {
	if (from->format != AV_PIX_FMT_CUDA || !from->hw_frames_ctx || from->width <= 0 || from->height <= 0) return nullptr;
	const AVHWFramesContext *frames = reinterpret_cast<const AVHWFramesContext *>(from->hw_frames_ctx->data);
	if (!frames->device_ctx || frames->device_ctx->type != AV_HWDEVICE_TYPE_CUDA) return nullptr;
	auto planes = std::make_shared<snurra_video_planes>();
	planes->layout = snurra_video_planes::nv12;
	if (frames->sw_format == AV_PIX_FMT_P010LE) {
		if (!deep) return nullptr;
		planes->deep = planes->high_bits = true;
		planes->depth = 10;
	} else if (frames->sw_format != AV_PIX_FMT_NV12) {
		return nullptr;
	}
	AVFrame *kept = av_frame_clone(from);
	if (!kept) return nullptr;
	planes->keep = std::shared_ptr<void>(kept, [](void *frame) {
		AVFrame *held = static_cast<AVFrame *>(frame);
		av_frame_free(&held);
	});
	planes->on_card = true;
	planes->card_context = static_cast<const AVCUDADeviceContext *>(frames->device_ctx->hwctx)->cuda_ctx;
	planes->width = from->width;
	planes->height = from->height;
	for (int p = 0; p < 2; ++p) {
		planes->data[p] = kept->data[p];
		planes->stride[p] = kept->linesize[p];
		if (!planes->data[p] || planes->stride[p] <= 0) return nullptr;
	}
	planes->matrix = from->colorspace == AVCOL_SPC_BT709 ? snurra_video_planes::bt709
	                 : (from->colorspace == AVCOL_SPC_BT2020_NCL || from->colorspace == AVCOL_SPC_BT2020_CL) ? snurra_video_planes::bt2020
	                                                                                                       : snurra_video_planes::bt601;
	planes->full_range = from->color_range == AVCOL_RANGE_JPEG;
	planes->rotation = rotation;
	QSize shown = shown_size(from, INT_MAX);
	if (rotation == 90 || rotation == 270) shown.transpose();
	planes->shown = shown;
	return planes;
}

/* A subtitle stream's decoder, and the track its cues go to. */
struct subtitle_reader {
	int index = -1;
	AVCodecContext *codec = nullptr;
	std::shared_ptr<snurra_subtitles> track;
};

/* A bitmap subtitle's picture: FFmpeg's palette of 0xAARRGGBB entries
 * indexed by each pixel. */
QImage subtitle_image(const AVSubtitleRect *rect) {
	if (rect->w <= 0 || rect->h <= 0 || !rect->data[0] || !rect->data[1]) return QImage();
	QImage image(rect->w, rect->h, QImage::Format_ARGB32);
	const uint32_t *palette = reinterpret_cast<const uint32_t *>(rect->data[1]);
	const int colours = rect->nb_colors > 0 ? std::min(rect->nb_colors, 256) : 256;
	for (int y = 0; y < rect->h; ++y) {
		const uint8_t *row = rect->data[0] + int64_t(y) * rect->linesize[0];
		QRgb *out = reinterpret_cast<QRgb *>(image.scanLine(y));
		for (int x = 0; x < rect->w; ++x) out[x] = row[x] < colours ? palette[row[x]] : 0;
	}
	return image;
}

}

snurra_video::snurra_video(const QString &path) {
	m_thread = std::thread([this, path] { snurra_name_thread("snurra video"); run(path, nullptr); });
}

snurra_video::snurra_video(std::shared_ptr<snurra_bytes> bytes, const QString &name) {
	m_thread = std::thread([this, bytes, name] { snurra_name_thread("snurra video"); run(name, bytes); });
}

snurra_video::~snurra_video() {
	{
		std::lock_guard<std::mutex> lock(m_mutex);
		m_stop = true;
	}
	m_wake.notify_all();
	if (m_thread.joinable()) m_thread.join();
}

QSize snurra_video::size() const {
	std::lock_guard<std::mutex> lock(m_mutex);
	return m_size;
}

std::vector<std::shared_ptr<snurra_subtitles>> snurra_video::subtitle_tracks() const {
	std::lock_guard<std::mutex> lock(m_mutex);
	return m_subtitles;
}

int snurra_video::subtitle_default() const {
	std::lock_guard<std::mutex> lock(m_mutex);
	return m_subtitle_default;
}

void snurra_video::set_on_open(std::function<void(bool)> on_open) {
	std::lock_guard<std::mutex> lock(m_mutex);
	m_on_open = std::move(on_open);
}

/*
 * The frame for `us`. Frames the target has passed are dropped, keeping the
 * last one not after it; the floor -- the time from which the reader has
 * every frame, or will -- follows the target forward. A target behind the
 * floor is a seek, which the reader sees and makes.
 */
/*
 * How wide the picture is shown, which the frames are made at. Made far
 * wider while it stands still -- paused, then full screen or a window
 * widened -- the frame shown and those ahead were made at the old width
 * and nothing would make them again until it played: they are, now, by a
 * seek to where it stands. Playing, the next frames come at the new width
 * soon enough, and a seek would only stall it.
 */
void snurra_video::set_shown_width(int width) {
	width = std::max(64, width);
	if (width == m_widest.exchange(width, std::memory_order_relaxed)) return;
	std::unique_lock<std::mutex> lock(m_mutex);
	const bool still = std::chrono::steady_clock::now() - m_target_moved > std::chrono::milliseconds(300);
	if (!still || !m_shown.valid() || m_shown.image.isNull() || m_shown.image.width() * 3 / 2 >= width) return;
	qCDebug(video_log, "shown %d wide, its frame made %d wide, standing still: made again", width, m_shown.image.width());
	m_floor = INT64_MAX;   /* the target is behind it: a seek, to the target */
	lock.unlock();
	m_wake.notify_all();
}

void snurra_video::set_planes_wanted(bool wanted, int image_width, bool deep, bool on_card) {
	m_deep_wanted.store(deep, std::memory_order_relaxed);
	m_on_card_wanted.store(on_card && wanted && image_width == 0, std::memory_order_relaxed);
	image_width = std::max(0, image_width);
	const int was_width = m_image_width.exchange(image_width, std::memory_order_relaxed);
	const bool was = m_planes_wanted.exchange(wanted, std::memory_order_relaxed);
	if (was == wanted && (!wanted || was_width == image_width)) return;
	if (was != wanted) qCDebug(video_log, "frames given %s", wanted ? "with their planes, for a view that draws them" : "as pictures alone");
	/* Standing still, the frame shown was made the other way, or its
	 * picture too narrow for what now asks, and nothing would make it
	 * again until it played: made again, by a seek to where it stands, as
	 * set_shown_width does. */
	std::unique_lock<std::mutex> lock(m_mutex);
	const bool still = std::chrono::steady_clock::now() - m_target_moved > std::chrono::milliseconds(300);
	if (!still || !m_shown.valid()) return;
	const bool narrow = wanted && m_shown.planes && image_width > 0 && (m_shown.image.isNull() || m_shown.image.width() * 3 / 2 < image_width);
	if (bool(m_shown.planes) == wanted && !narrow) return;
	m_floor = INT64_MAX;
	lock.unlock();
	m_wake.notify_all();
}

snurra_video_frame snurra_video::frame_at(int64_t us) {
	std::unique_lock<std::mutex> lock(m_mutex);
	if (us != m_target) m_target_moved = std::chrono::steady_clock::now();
	m_target = us;
	if (us >= m_floor) {
		while (m_frames.size() >= 2 && m_frames[1].pts_us <= us) m_frames.pop_front();
		if (!m_frames.empty() && m_frames.front().pts_us <= us) m_shown = m_frames.front();
		m_floor = us;
	}
	const snurra_video_frame shown = m_shown.valid() && m_shown.pts_us <= us ? m_shown : snurra_video_frame();
	lock.unlock();
	m_wake.notify_all();
	return shown;
}

int64_t snurra_video::next_frame_after(int64_t us) const {
	std::lock_guard<std::mutex> lock(m_mutex);
	for (const snurra_video_frame &frame : m_frames)
		if (frame.pts_us > us) return frame.pts_us;
	return us + m_frame_us;
}

/* Under the lock. */
bool snurra_video::want_seek(int64_t target) const {
	if (target < m_floor) return true;
	/* Forward while on the way only for a jump: a seek decodes from the
	 * key frame before its target, and one far apart (250 frames, x264's
	 * default) took longer than the target moved on -- each new seek began
	 * again from the key frame, and the picture stalled for seconds. The
	 * target moving as the clock does is followed (run, 983da1b); moved
	 * further than that by more than JUMP_US, it is a new seek -- else a
	 * jump made while the reader was still on its way, or a film started
	 * partway in, was decoded from where it had been: 7 s of 4K frames
	 * (the holder, 2026-11-13). */
	if (m_seeking) {
		const int64_t elapsed = int64_t(std::chrono::duration_cast<std::chrono::microseconds>(
		                                        std::chrono::steady_clock::now() - m_seek_began).count());
		return target > m_seek_asked + elapsed + JUMP_US;
	}
	const int64_t reached = m_newest != INT64_MIN ? m_newest : m_floor;
	return !m_ended && target > reached + JUMP_US;
}

void snurra_video::run(const QString &path, std::shared_ptr<snurra_bytes> bytes) {
	snurra_bytes_input input;   /* before the format, so it goes after it */
	AVFormatContext *format = nullptr;
	AVCodecContext *codec = nullptr;
	AVPacket *packet = av_packet_alloc();
	AVFrame *frame = av_frame_alloc();
	AVFrame *pending = nullptr;   /* while seeking: the last frame not after the target */
	int stream_index = -1;
	int64_t origin_us = 0;
	AVStream *stream = nullptr;
	std::vector<subtitle_reader> subtitles;
	int rotation = 0;   /* degrees clockwise the picture is turned to be shown */
	int64_t card_claim = 0;   /* the card decoder's pixels a second this film holds */

	auto opened = [this](bool has_video) {
		/* Said under the lock the callback is set under: set after the
		 * copy and before the store, it was neither called nor told by
		 * has_video(), and a film had sound and no picture. Now one of
		 * them is; both, and its drawer is built once (build_video_drawer). */
		std::function<void(bool)> on_open;
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			m_has_video.store(has_video, std::memory_order_release);
			m_opened.store(true, std::memory_order_release);
			on_open = m_on_open;
		}
		if (on_open) on_open(has_video);
	};

	/* Every subtitle stream FFmpeg can decode, named by its language and
	 * title; bitmap and text alike. */
	auto open_subtitles = [&] {
		std::vector<std::shared_ptr<snurra_subtitles>> tracks;
		int marked = -1;
		for (unsigned i = 0; i < format->nb_streams; ++i) {
			AVStream *in = format->streams[i];
			if (in->codecpar->codec_type != AVMEDIA_TYPE_SUBTITLE) continue;
			const AVCodec *decoder = avcodec_find_decoder(in->codecpar->codec_id);
			if (!decoder) continue;
			AVCodecContext *context = avcodec_alloc_context3(decoder);
			if (!context) continue;
			context->pkt_timebase = in->time_base;
			if (avcodec_parameters_to_context(context, in->codecpar) < 0 || avcodec_open2(context, decoder, nullptr) < 0) {
				avcodec_free_context(&context);
				continue;
			}
			QStringList said;
			if (const AVDictionaryEntry *language = av_dict_get(in->metadata, "language", nullptr, 0))
				said << QString::fromUtf8(language->value);
			if (const AVDictionaryEntry *title = av_dict_get(in->metadata, "title", nullptr, 0))
				said << QString::fromUtf8(title->value);
			if (said.isEmpty()) said << QStringLiteral("track %1").arg(tracks.size() + 1);
			auto track = std::make_shared<snurra_subtitles>(said.join(QStringLiteral(", ")));
			if (marked < 0 && (in->disposition & (AV_DISPOSITION_DEFAULT | AV_DISPOSITION_FORCED))) marked = int(tracks.size());
			tracks.push_back(track);
			subtitles.push_back({ int(i), context, track });
		}
		std::lock_guard<std::mutex> lock(m_mutex);
		m_subtitles = std::move(tracks);
		m_subtitle_default = marked;
	};

	auto open = [&]() -> bool {
		if (bytes) {
			format = input.open(bytes, path, [this] {
				std::lock_guard<std::mutex> lock(m_mutex);
				return m_stop.load();
			});
			if (!format) return false;
		} else {
			/* A URL's waits -- the opening, then each read -- are given
			 * up for a close. */
			format = avformat_alloc_context();
			if (!format) return false;
			format->interrupt_callback.opaque = this;
			format->interrupt_callback.callback = [](void *opaque) -> int {
				snurra_video *self = static_cast<snurra_video *>(opaque);
				std::lock_guard<std::mutex> lock(self->m_mutex);
				return self->m_stop ? 1 : 0;
			};
			if (snurra_avformat_open(&format, path) < 0) return false;
			if (avformat_find_stream_info(format, nullptr) < 0) return false;
		}
		const AVCodec *decoder = nullptr;
		stream_index = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, &decoder, 0);
		/* A cover image is not a picture to play. */
		if (stream_index < 0 || !decoder || (format->streams[stream_index]->disposition & AV_DISPOSITION_ATTACHED_PIC))
			return false;
		stream = format->streams[stream_index];
		/* The sound's zero, which the deck counts from; the picture's own
		 * where there is no sound. */
		const int audio = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
		const AVStream *zero = audio >= 0 && format->streams[audio]->start_time != AV_NOPTS_VALUE ? format->streams[audio]
		                                                                                          : stream;
		if (zero->start_time != AV_NOPTS_VALUE) origin_us = av_rescale_q(zero->start_time, zero->time_base, MICROSECONDS);
		codec = avcodec_alloc_context3(decoder);
		if (!codec || avcodec_parameters_to_context(codec, stream->codecpar) < 0) return false;
		codec->thread_count = 0;   /* as many as FFmpeg finds useful */
		const AVRational guessed = av_guess_frame_rate(format, stream, nullptr);
		const double per_s = guessed.num > 0 && guessed.den > 0 ? av_q2d(guessed) : 30.0;
		const int64_t pixels_per_s = int64_t(double(codec->width) * double(codec->height) * std::clamp(per_s, 1.0, 240.0));
		if (const hw_device_t hw = hw_device_for(decoder); hw.device && claim_card(pixels_per_s)) {
			card_claim = pixels_per_s;
			codec->hw_device_ctx = av_buffer_ref(hw.device);
			/* No surfaces asked beyond the decoder's own: with any, NVDEC
			 * refused a 4K VP9 film (2026-12-22); the frames held ahead and
			 * shown fit in its pool, 500 of 500 made in 20 s. */
			codec->opaque = reinterpret_cast<void *>(intptr_t(hw.format));
			codec->get_format = choose_format;
		}
#if defined(Q_OS_ANDROID) && defined(CONFIG_SNURRA_VIDEO_HWDEC)
		/* On Android the card's decoder is MediaCodec, which FFmpeg gives
		 * as decoders of their own, their frames copied back as NV12 or
		 * planar YUV; tried first, within the card's budget, and the
		 * processors' decoder where it will not open. */
		if (const AVCodec *phone = mediacodec_for(stream->codecpar->codec_id); phone && card_claim == 0 && claim_card(pixels_per_s)) {
			AVCodecContext *tried = avcodec_alloc_context3(phone);
			if (tried && avcodec_parameters_to_context(tried, stream->codecpar) >= 0 && avcodec_open2(tried, phone, nullptr) >= 0) {
				avcodec_free_context(&codec);
				codec = tried;
				decoder = phone;
				card_claim = pixels_per_s;
				qCInfo(video_log, "%s %dx%d decoded by MediaCodec, %s", avcodec_get_name(stream->codecpar->codec_id), codec->width, codec->height,
				       phone->name);
			} else {
				avcodec_free_context(&tried);
				card_pixels().fetch_sub(pixels_per_s);
				qCInfo(video_log, "%s %dx%d: MediaCodec's %s would not open; by the processors", avcodec_get_name(stream->codecpar->codec_id),
				       codec->width, codec->height, phone->name);
			}
		}
		if (codec->codec != decoder || !avcodec_is_open(codec))
#endif
		if (avcodec_open2(codec, decoder, nullptr) < 0) return false;
		/* A phone's video, recorded upright, is stored sideways with a
		 * matrix saying how to turn it; turned here as ffmpeg's own
		 * player does, by the quarter turn nearest. */
		if (const AVPacketSideData *matrix = av_packet_side_data_get(stream->codecpar->coded_side_data,
		                                                              stream->codecpar->nb_coded_side_data,
		                                                              AV_PKT_DATA_DISPLAYMATRIX);
		    matrix && matrix->size >= 9 * sizeof(int32_t)) {
			const double turn = -av_display_rotation_get(reinterpret_cast<const int32_t *>(matrix->data));
			if (!std::isnan(turn)) rotation = ((int(std::lround(turn / 90)) % 4 + 4) % 4) * 90;
		}
		/* The picture's length: its stream's, else the file's. */
		int64_t length = 0;
		if (stream->duration != AV_NOPTS_VALUE && stream->duration > 0)
			length = av_rescale_q(stream->duration, stream->time_base, MICROSECONDS);
		else if (format->duration != AV_NOPTS_VALUE && format->duration > 0)
			length = av_rescale_q(format->duration, AV_TIME_BASE_Q, MICROSECONDS);
		m_length_us.store(length, std::memory_order_release);
		open_subtitles();
		const AVRational rate = av_guess_frame_rate(format, stream, nullptr);
		std::lock_guard<std::mutex> lock(m_mutex);
		if (rate.num > 0 && rate.den > 0) m_frame_us = av_rescale_q(1, av_inv_q(rate), MICROSECONDS);
		/* The shape shown: square pixels, turned as the file says. */
		QSize shown(codec->width, codec->height);
		const AVRational aspect = av_guess_sample_aspect_ratio(format, stream, nullptr);
		if (aspect.num > 0 && aspect.den > 0 && aspect.num != aspect.den)
			shown.setWidth(int(std::lround(double(codec->width) * aspect.num / aspect.den)));
		if (rotation == 90 || rotation == 270) shown.transpose();
		m_size = shown;
		return codec->width > 0 && codec->height > 0;
	};

	auto read_subtitle = [&](subtitle_reader &reader, AVPacket *from) {
		AVSubtitle subtitle{};
		int got = 0;
		if (avcodec_decode_subtitle2(reader.codec, &subtitle, &got, from) < 0 || !got) return;
		const AVStream *in = format->streams[reader.index];
		int64_t at = subtitle.pts != AV_NOPTS_VALUE ? subtitle.pts
		             : from->pts != AV_NOPTS_VALUE ? av_rescale_q(from->pts, in->time_base, MICROSECONDS) : AV_NOPTS_VALUE;
		if (at == AV_NOPTS_VALUE) {
			avsubtitle_free(&subtitle);
			return;
		}
		snurra_cue cue;
		cue.start_us = at + int64_t(subtitle.start_display_time) * 1000 - origin_us;
		/* The end: the subtitle's own, else the packet's length, else the
		 * next cue's start (Blu-ray's, which clear with an empty one). */
		if (subtitle.end_display_time > subtitle.start_display_time && subtitle.end_display_time != UINT32_MAX)
			cue.end_us = at + int64_t(subtitle.end_display_time) * 1000 - origin_us;
		else if (from->duration > 0)
			cue.end_us = cue.start_us + av_rescale_q(from->duration, in->time_base, MICROSECONDS);
		QSize frame;
		{
			std::lock_guard<std::mutex> lock(m_mutex);
			frame = m_size;
		}
		if (reader.codec->width > 0 && reader.codec->height > 0) frame = QSize(reader.codec->width, reader.codec->height);
		for (unsigned i = 0; i < subtitle.num_rects; ++i) {
			const AVSubtitleRect *rect = subtitle.rects[i];
			if (rect->type == SUBTITLE_BITMAP && cue.image.isNull() && !frame.isEmpty()) {
				cue.image = subtitle_image(rect);
				cue.place = QRectF(double(rect->x) / frame.width(), double(rect->y) / frame.height(),
				                   double(rect->w) / frame.width(), double(rect->h) / frame.height());
			} else if (rect->type == SUBTITLE_ASS && rect->ass) {
				for (auto &line : snurra_ass_text(QString::fromUtf8(rect->ass), &cue.top)) cue.lines.push_back(std::move(line));
			} else if (rect->type == SUBTITLE_TEXT && rect->text) {
				for (const QString &line : QString::fromUtf8(rect->text).split(QLatin1Char('\n')))
					cue.lines.push_back({ snurra_subtitle_span{ line } });
			}
		}
		avsubtitle_free(&subtitle);
		reader.track->add(std::move(cue));
	};

	/*
	 * A seek reads on from the key frame before its target, so a cue that
	 * began before that -- the line on screen at the target -- would not
	 * be seen until read again. So after a seek, a second reader of the
	 * file, every stream but the subtitles discarded, reads their packets
	 * from PREROLL before the target up to it, or up to where the
	 * picture's reader stands in the file, whichever comes first: sparse
	 * subtitles would otherwise have it read on through the film for the
	 * next one. A file only: a host's bytes may not be here yet.
	 */
	AVFormatContext *preroll = nullptr;
	std::vector<subtitle_reader> preroll_readers;
	bool preroll_failed = false;
	/* Inside one read too: with the other streams discarded, a single
	 * av_read_frame reads on to the next subtitle packet, however far. */
	struct preroll_bound {
		AVFormatContext *format = nullptr;
		int64_t stand = INT64_MAX;
		snurra_video *video = nullptr;
	} bound;
	bound.video = this;
	auto preroll_subtitles = [&](int64_t target) {
		constexpr int64_t PREROLL = 10 * int64_t(1000000);
		if (subtitles.empty() || bytes || preroll_failed || snurra_is_url(path)) return;
		if (!preroll) {
			preroll_failed = true;
			preroll = avformat_alloc_context();
			if (!preroll) return;
			bound.format = preroll;
			preroll->interrupt_callback.opaque = &bound;
			preroll->interrupt_callback.callback = [](void *opaque) -> int {
				const preroll_bound *at = static_cast<const preroll_bound *>(opaque);
				if (at->format->pb && avio_tell(at->format->pb) > at->stand) return 1;
				std::lock_guard<std::mutex> lock(at->video->m_mutex);
				return at->video->m_stop ? 1 : 0;
			};
			if (snurra_avformat_open(&preroll, path) < 0) return;
			if (avformat_find_stream_info(preroll, nullptr) < 0 || preroll->nb_streams != format->nb_streams) return;
			for (unsigned i = 0; i < preroll->nb_streams; ++i) preroll->streams[i]->discard = AVDISCARD_ALL;
			for (const subtitle_reader &reader : subtitles) {
				AVStream *in = preroll->streams[reader.index];
				in->discard = AVDISCARD_DEFAULT;
				const AVCodec *decoder = avcodec_find_decoder(in->codecpar->codec_id);
				AVCodecContext *context = decoder ? avcodec_alloc_context3(decoder) : nullptr;
				if (!context) return;
				context->pkt_timebase = in->time_base;
				preroll_readers.push_back({ reader.index, context, reader.track });
				if (avcodec_parameters_to_context(context, in->codecpar) < 0 || avcodec_open2(context, decoder, nullptr) < 0) return;
			}
			preroll_failed = false;
		}
		for (subtitle_reader &reader : preroll_readers) avcodec_flush_buffers(reader.codec);
		const int64_t from = std::max<int64_t>(0, target + origin_us - PREROLL);
		if (av_seek_frame(preroll, -1, av_rescale_q(from, MICROSECONDS, AV_TIME_BASE_Q), AVSEEK_FLAG_BACKWARD) < 0) return;
		bound.stand = avio_tell(format->pb) + (1 << 20);
		AVPacket *read = av_packet_alloc();
		while (read && av_read_frame(preroll, read) >= 0) {
			const AVStream *in = preroll->streams[read->stream_index];
			const bool past = read->pts != AV_NOPTS_VALUE
			                  && av_rescale_q(read->pts, in->time_base, MICROSECONDS) > target + origin_us;
			if (!past)
				for (subtitle_reader &reader : preroll_readers)
					if (read->stream_index == reader.index) read_subtitle(reader, read);
			av_packet_unref(read);
			if (past) break;
		}
		av_packet_free(&read);
		bound.stand = INT64_MAX;
	};

#if SNURRA_SWSCALE
	scaler_t scaler;   /* before push, which uses it, and after nothing it outlives */
#endif
	bool planes_refused = false;   /* said once: a layout the planes do not carry */
	AVFrame *fetched = av_frame_alloc();   /* a frame decoded on the card, copied back */
	bool fetch_failed = false;
	auto push = [&](AVFrame *from, int64_t pts_us) {
		/* Decoded on the card: copied back, as NV12 (or P010), only the
		 * frames kept -- not those a seek decodes through. */
		/* Or left there, for a view that takes it so and no picture beside. */
		if (m_on_card_wanted.load(std::memory_order_relaxed) && m_planes_wanted.load(std::memory_order_relaxed)) {
			if (format && stream) from->sample_aspect_ratio = av_guess_sample_aspect_ratio(format, stream, from);
			if (auto planes = planes_on_card(from, rotation, m_deep_wanted.load(std::memory_order_relaxed))) {
				snurra_video_frame next{ QImage(), pts_us, std::move(planes) };
				if (m_converted.fetch_add(1, std::memory_order_relaxed) % 250 == 249)
					qCDebug(video_log, "%lld frames made, the last left on the graphics card, %dx%d", (long long)m_converted.load(), from->width, from->height);
				std::lock_guard<std::mutex> lock(m_mutex);
				m_frames.push_back(std::move(next));
				m_newest = pts_us;
				return;
			}
		}
		if (const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get(AVPixelFormat(from->format)); desc && (desc->flags & AV_PIX_FMT_FLAG_HWACCEL)) {
			av_frame_unref(fetched);
			const int copied = av_hwframe_transfer_data(fetched, from, 0);
			if (copied < 0 || av_frame_copy_props(fetched, from) < 0) {
				if (!fetch_failed) {
					char why[AV_ERROR_MAX_STRING_SIZE] = {};
					av_strerror(copied, why, sizeof why);
					qCWarning(video_log, "a frame decoded on the graphics card could not be copied back: %s", why);
				}
				fetch_failed = true;
				return;
			}
			from = fetched;
		}
		/* The shape as the opening took it (m_size): the container's word
		 * over the codec's, as FFmpeg chooses -- an MKV's display size with
		 * a codec that says 1:1 was made squeezed in a drawer sized right. */
		if (format && stream) from->sample_aspect_ratio = av_guess_sample_aspect_ratio(format, stream, from);
		/*
		 * At the width shown (to_rgb averages where that is far smaller).
		 */
		/* Turned a quarter, its stored width is its shown height: the width
		 * asked of it is the shown width's share of that, else a phone's
		 * upright 1080x1920, full screen at 1920, was made 341x607. */
		int widest = m_widest.load(std::memory_order_relaxed);
		if ((rotation == 90 || rotation == 270) && from->height > 0)
			widest = int(std::lround(double(widest) * from->width / from->height));
		/* Its own thread's turning, and every band's converting. */
		int64_t banded = 0;
		snurra_video_frame next{ QImage(), pts_us, nullptr };
		/* For a view drawing the planes itself: those, and a picture only
		 * as wide as the others showing it ask (none at 0). */
		if (m_planes_wanted.load(std::memory_order_relaxed)) {
			next.planes = planes_of(from, rotation, m_deep_wanted.load(std::memory_order_relaxed));
			if (next.planes) {
				widest = m_image_width.load(std::memory_order_relaxed);
				if ((rotation == 90 || rotation == 270) && from->height > 0 && widest > 0)
					widest = int(std::lround(double(widest) * from->width / from->height));
			} else if (!planes_refused) {
				planes_refused = true;
				qCInfo(video_log, "pictures in %s are not given as planes: converted here", av_get_pix_fmt_name(AVPixelFormat(from->format)));
			}
		}
		if (widest > 0) {
#if SNURRA_SWSCALE
			/* $SNURRA_OWN_CONVERSION: snurra's own, to measure or compare it. */
			static const bool own = qEnvironmentVariableIsSet("SNURRA_OWN_CONVERSION");
			if (!own) next.image = scaled_rgb(scaler, from, widest, &banded);
#endif
			if (next.image.isNull()) next.image = to_rgb(from, widest, &banded);
		}
		const int64_t began_ns = snurra_thread_cpu_ns();
		if (rotation != 0 && !next.image.isNull()) next.image = next.image.transformed(QTransform().rotate(rotation));
		m_convert_ns.fetch_add(banded + snurra_thread_cpu_ns() - began_ns, std::memory_order_relaxed);
		if (m_converted.fetch_add(1, std::memory_order_relaxed) % 250 == 249)
			qCDebug(video_log, "%lld frames made, %.2f ms of a processor each, the last %dx%d from %dx%d%s", (long long)m_converted.load(),
			        double(m_convert_ns.load()) / 1e6 / double(m_converted.load()), next.image.width(), next.image.height(), from->width, from->height,
			        next.planes ? ", with its planes" : "");
		std::lock_guard<std::mutex> lock(m_mutex);
		m_frames.push_back(std::move(next));
		m_newest = pts_us;
	};

	if (!open()) {
		opened(false);
	} else {
		opened(true);
		int64_t seek_target = 0;
		bool draining = false;
		std::deque<AVPacket *> queued;   /* read ahead to a seek's key frame, not yet decoded */
		for (;;) {
			{
				std::unique_lock<std::mutex> lock(m_mutex);
				m_wake.wait(lock, [this] {
					return m_stop || want_seek(m_target) || (!m_ended && m_frames.size() < AHEAD);
				});
				if (m_stop) break;
				if (want_seek(m_target)) {
					seek_target = m_target;
					m_frames.clear();
					m_floor = seek_target;
					m_newest = INT64_MIN;
					m_ended = false;
					m_seeking = true;
					m_seek_asked = seek_target;
					m_seek_began = std::chrono::steady_clock::now();
					draining = false;
					lock.unlock();
					av_frame_free(&pending);
					const int64_t ts = av_rescale_q(seek_target + origin_us, MICROSECONDS, stream->time_base);
					for (AVPacket *stale : queued) av_packet_free(&stale);
					queued.clear();
					av_seek_frame(format, stream_index, ts, AVSEEK_FLAG_BACKWARD);
					avcodec_flush_buffers(codec);
					for (subtitle_reader &reader : subtitles) avcodec_flush_buffers(reader.codec);
					preroll_subtitles(seek_target);
					/*
					 * A seek lands on an indexed key frame, and a file may index
					 * few: YouTube's 4K WebM landed 30 s before a target 1.8 s
					 * past a key frame, and decoding all of it took 7.4 s of a
					 * jump (the holder, 2026-11-13: "jumping takes a long time
					 * to load video"). So read on to the target without
					 * decoding -- packets are cheap -- keeping those from the
					 * last key frame on, and decode from there.
					 */
					std::vector<AVPacket *> from_key;
					auto drop_kept = [&from_key] {
						for (AVPacket *kept : from_key) av_packet_free(&kept);
						from_key.clear();
					};
					for (;;) {
						if (m_stop) break;
						if (av_read_frame(format, packet) < 0) break;
						if (packet->stream_index != stream_index) {
							for (subtitle_reader &reader : subtitles)
								if (packet->stream_index == reader.index) read_subtitle(reader, packet);
							av_packet_unref(packet);
							continue;
						}
						const bool key = packet->flags & AV_PKT_FLAG_KEY;
						const int64_t at = packet->pts != AV_NOPTS_VALUE ? packet->pts : packet->dts;
						const bool past = at != AV_NOPTS_VALUE
						                  && av_rescale_q(at, stream->time_base, MICROSECONDS) - origin_us > seek_target;
						if (key && !past) drop_kept();
						from_key.push_back(av_packet_clone(packet));
						av_packet_unref(packet);
						if (past) break;
					}
					/* Fed one at a time, as from the file: a decoder takes no
					 * more until its frames are taken. */
					for (AVPacket *kept : from_key) queued.push_back(kept);
					from_key.clear();
				}
			}

			/* One packet in, every frame it gives out: those read ahead to a
			 * seek's key frame first. */
			if (!draining && !queued.empty()) {
				AVPacket *next = queued.front();
				queued.pop_front();
				avcodec_send_packet(codec, next);
				av_packet_free(&next);
			} else if (!draining) {
				const int read = av_read_frame(format, packet);
				if (read < 0) {
					draining = true;
					avcodec_send_packet(codec, nullptr);
				} else {
					if (packet->stream_index == stream_index) avcodec_send_packet(codec, packet);
					else
						for (subtitle_reader &reader : subtitles)
							if (packet->stream_index == reader.index) read_subtitle(reader, packet);
					av_packet_unref(packet);
				}
			}
			for (;;) {
				const int got = avcodec_receive_frame(codec, frame);
				if (got == AVERROR_EOF) {
					if (pending) push(pending, av_rescale_q(pending->best_effort_timestamp, stream->time_base, MICROSECONDS) - origin_us);
					av_frame_free(&pending);
					std::lock_guard<std::mutex> lock(m_mutex);
					m_ended = true;
					m_seeking = false;   /* at the end: nothing more to be on the way to */
					break;
				}
				if (got < 0) break;   /* wants more input */
				m_decoded.fetch_add(1, std::memory_order_relaxed);
				if (frame->best_effort_timestamp == AV_NOPTS_VALUE) {
					av_frame_unref(frame);
					continue;
				}
				const int64_t pts_us = av_rescale_q(frame->best_effort_timestamp, stream->time_base, MICROSECONDS) - origin_us;
				bool seeking = false;
				int64_t now = seek_target;
				{
					std::lock_guard<std::mutex> lock(m_mutex);
					seeking = m_seeking;
					now = std::max(seek_target, m_target);
				}
				if (seeking) {
					/* Up to the target, only the last frame is kept: the one
					 * a screen shows at the target -- the target as it is now,
					 * not as it was asked. Playing, it moves on while the
					 * reader decodes from the key frame, and stopping at the
					 * old one showed a frame already behind the sound and
					 * then every frame since, as fast as they decoded: a
					 * jitter at each skip (the holder, 2026-11-13). */
					if (pts_us <= now) {
						av_frame_free(&pending);
						pending = av_frame_clone(frame);
						av_frame_unref(frame);
						continue;
					}
					if (pending) push(pending, av_rescale_q(pending->best_effort_timestamp, stream->time_base, MICROSECONDS) - origin_us);
					av_frame_free(&pending);
					std::lock_guard<std::mutex> lock(m_mutex);
					m_seeking = false;
				}
				push(frame, pts_us);
				av_frame_unref(frame);
			}
		}
		for (AVPacket *left : queued) av_packet_free(&left);
	}

	card_pixels().fetch_sub(card_claim);
	av_frame_free(&pending);
	av_frame_free(&frame);
	av_frame_free(&fetched);
	av_packet_free(&packet);
	avcodec_free_context(&codec);
	for (subtitle_reader &reader : subtitles) avcodec_free_context(&reader.codec);
	for (subtitle_reader &reader : preroll_readers) avcodec_free_context(&reader.codec);
	avformat_close_input(&preroll);
	avformat_close_input(&format);
}
