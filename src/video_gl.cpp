#include "snurra/video_gl.h"
#include "snurra/clock.h"

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <atomic>
#include <dlfcn.h>
#include <type_traits>

Q_LOGGING_CATEGORY(video_gl_log, "snurra.video.gl", QtInfoMsg)

namespace {
/* 16-bit textures of one and two channels: desktop OpenGL's, not ES 2's. */
bool &deep_ok() {
	static bool ok = false;
	return ok;
}
}


namespace {

/*
 * The CUDA driver's calls for copying a frame decoded on the card into a
 * texture on it (project.md #video-on-the-card), loaded from libcuda --
 * the driver's own library, beside NVIDIA's OpenGL -- when first asked,
 * so nothing is linked to it and a machine without it is no different.
 * Declared here as CUDA's header has them; it is not installed.
 */
struct cuda_api_t {
	typedef int result_t;
	typedef unsigned long long device_ptr_t;
	struct copy_t {   /* CUDA_MEMCPY2D */
		size_t src_x_bytes, src_y;
		int src_type;
		const void *src_host;
		device_ptr_t src_device;
		void *src_array;
		size_t src_pitch;
		size_t dst_x_bytes, dst_y;
		int dst_type;
		void *dst_host;
		device_ptr_t dst_device;
		void *dst_array;
		size_t dst_pitch;
		size_t width_bytes, height;
	};
	enum { memory_device = 2, memory_array = 3, register_write_discard = 2 };
	result_t (*push)(void *context);
	result_t (*pop)(void **context);
	result_t (*register_image)(void **resource, unsigned texture, unsigned target, unsigned flags);
	result_t (*unregister)(void *resource);
	result_t (*map)(unsigned count, void **resources, void *stream);
	result_t (*unmap)(unsigned count, void **resources, void *stream);
	result_t (*mapped_array)(void **array, void *resource, unsigned index, unsigned level);
	result_t (*copy)(const copy_t *copy);
	result_t (*error_name)(result_t error, const char **name);
};

const cuda_api_t *cuda_api() {
	static const cuda_api_t *api = []() -> const cuda_api_t * {
		if (qgetenv("SNURRA_CARD_COPY") == "0") {
			qCInfo(video_gl_log, "frames decoded on the card are copied back: $SNURRA_CARD_COPY=0");
			return nullptr;
		}
		void *library = dlopen("libcuda.so.1", RTLD_NOW | RTLD_LOCAL);
		if (!library) {
			qCDebug(video_gl_log, "no CUDA driver to copy frames on the card: %s", dlerror());
			return nullptr;
		}
		static cuda_api_t loaded{};
		auto get = [library](auto &into, const char *name) {
			into = reinterpret_cast<std::remove_reference_t<decltype(into)>>(dlsym(library, name));
			if (!into) qCWarning(video_gl_log, "the CUDA driver has no %s: frames decoded on the card are copied back", name);
			return into != nullptr;
		};
		const bool all = get(loaded.push, "cuCtxPushCurrent_v2") && get(loaded.pop, "cuCtxPopCurrent_v2")
		                 && get(loaded.register_image, "cuGraphicsGLRegisterImage") && get(loaded.unregister, "cuGraphicsUnregisterResource")
		                 && get(loaded.map, "cuGraphicsMapResources") && get(loaded.unmap, "cuGraphicsUnmapResources")
		                 && get(loaded.mapped_array, "cuGraphicsSubResourceGetMappedArray") && get(loaded.copy, "cuMemcpy2D_v2")
		                 && get(loaded.error_name, "cuGetErrorName");
		return all ? &loaded : nullptr;
	}();
	return api;
}

/* Gone wrong once: copied back from then on. */
std::atomic<bool> &card_copy_failed() {
	static std::atomic<bool> failed{ false };
	return failed;
}

bool &card_copy_ok() {   /* the context takes sized one- and two-channel textures */
	static bool ok = false;
	return ok;
}

}

bool snurra_video_gl_card_frames() {
	return snurra_video_gl_usable() && card_copy_ok() && !card_copy_failed().load() && cuda_api();
}

void snurra_video_gl_prepare(QWidget *window) {
	if (!window || window->property("snurra_card").toBool() || !snurra_video_gl_usable()) return;
	snurra_video_gl *ready = new snurra_video_gl(window);
	ready->setObjectName(QStringLiteral("snurra-card-ready"));
	ready->setGeometry(0, 0, 1, 1);
	ready->hide();
	window->setProperty("snurra_card", true);
	qCDebug(video_gl_log, "%s made ready to draw films on the graphics card", qUtf8Printable(window->objectName()));
}

bool snurra_video_gl_deep() {
	return snurra_video_gl_usable() && deep_ok();
}

bool snurra_video_gl_usable() {
	static const bool usable = [] {
		const QByteArray asked = qgetenv("SNURRA_VIDEO_GL");
		if (asked == "0") {
			qCInfo(video_gl_log, "films drawn by the processors: $SNURRA_VIDEO_GL=0");
			return false;
		}
		const QString platform = QGuiApplication::platformName();
		if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal") || platform == QLatin1String("vnc")) {
			qCInfo(video_gl_log, "films drawn by the processors: the %s platform has no graphics card", qUtf8Printable(platform));
			return false;
		}
		QOpenGLContext context;
		QOffscreenSurface surface;
		surface.create();
		if (!context.create() || !surface.isValid() || !context.makeCurrent(&surface)) {
			qCInfo(video_gl_log, "films drawn by the processors: no OpenGL context could be made");
			return false;
		}
		deep_ok() = !context.isOpenGLES();
		card_copy_ok() = !context.isOpenGLES() && (context.format().majorVersion() >= 3 || context.hasExtension("GL_ARB_texture_rg"));
		const char *renderer = reinterpret_cast<const char *>(context.functions()->glGetString(GL_RENDERER));
		const QString name = QString::fromLatin1(renderer ? renderer : "");
		context.doneCurrent();
		const bool software = name.contains(QLatin1String("llvmpipe"), Qt::CaseInsensitive) || name.contains(QLatin1String("softpipe"), Qt::CaseInsensitive)
		                      || name.contains(QLatin1String("SwiftShader"), Qt::CaseInsensitive)
		                      || name.contains(QLatin1String("Software Rasterizer"), Qt::CaseInsensitive)
		                      || name.contains(QLatin1String("Basic Render"), Qt::CaseInsensitive) || name.isEmpty();
		if (software && asked != "1") {
			qCInfo(video_gl_log, "films drawn by the processors: OpenGL's renderer, %s, draws on them too", qUtf8Printable(name));
			return false;
		}
		qCInfo(video_gl_log, "films drawn on the graphics card, by %s%s", qUtf8Printable(name), software ? " ($SNURRA_VIDEO_GL=1)" : "");
		return true;
	}();
	return usable;
}

namespace {

/* GLSL that both desktop OpenGL's compatibility context and OpenGL ES 2
 * take: Qt's widgets ask for neither a version nor a core profile. */
const char *const VERTEX = R"(
attribute vec2 position;
attribute vec2 corner;
varying vec2 at;
void main() {
	at = corner;
	gl_Position = vec4(position, 0.0, 1.0);
}
)";

/* Each plane's texture is as wide as its rows are long (stride), so `fit`
 * takes the corner's 0..1 to the part that is picture, and `edge` keeps
 * the last column from blending with the padding beyond it. */
const char *const FRAGMENT = R"(
#ifdef GL_ES
precision highp float;
#endif
varying vec2 at;
uniform sampler2D plane0;
uniform sampler2D plane1;
uniform sampler2D plane2;
uniform vec2 fit0;
uniform vec2 fit1;
uniform vec2 fit2;
uniform vec2 edge0;
uniform vec2 edge1;
uniform vec2 edge2;
uniform int nv12;
uniform int green;
uniform mat3 matrix;
uniform vec3 offset;
uniform float opacity;
void main() {
	float y = texture2D(plane0, min(at * fit0, edge0)).r;
	vec2 uv;
	if (nv12 == 1) {
		vec4 both = texture2D(plane1, min(at * fit1, edge1));
		uv = green == 1 ? vec2(both.r, both.g) : vec2(both.r, both.a);
	} else {
		uv = vec2(texture2D(plane1, min(at * fit1, edge1)).r, texture2D(plane2, min(at * fit2, edge2)).r);
	}
	vec3 rgb = matrix * vec3(y, uv) + offset;
	gl_FragColor = vec4(clamp(rgb, 0.0, 1.0), opacity);
}
)";


}

/* YUV to RGB for the matrix, range and depth the stream says: rgb = M yuv
 * + o, yuv as the textures read them, M row by row, as QMatrix3x3 takes it. */
void snurra_video_gl_matrix(const snurra_video_planes &planes, float matrix[9], float offset[3]) {
	double kr = 0.299, kb = 0.114;
	if (planes.matrix == snurra_video_planes::bt709) kr = 0.2126, kb = 0.0722;
	if (planes.matrix == snurra_video_planes::bt2020) kr = 0.2627, kb = 0.0593;
	const double kg = 1 - kr - kb;
	/* Limited range: luma 16..235, chroma 16..240 of 255, as many times
	 * more as the depth has bits more. */
	const int depth = std::clamp(planes.depth, 8, 16);
	const double top = double((1 << depth) - 1);
	const double grow = double(1 << (depth - 8));
	const double ys = planes.full_range ? 1.0 : top / (219.0 * grow);
	const double cs = planes.full_range ? 1.0 : top / (224.0 * grow);
	const double y0 = planes.full_range ? 0.0 : 16.0 * grow / top;
	const double c0 = 128.0 * grow / top;
	/* A sample as the texture reads it, 0..1 of its storage, made 0..1 of
	 * its depth: 10 bits low in 16 read as 1023/65535 at the most. */
	const double storage = planes.deep ? 65535.0 : 255.0;
	const double read = planes.high_bits ? storage / (top * double(1 << (16 - depth))) : storage / top;
	/* Rows: R, G, B; columns: y, u (Cb), v (Cr). */
	const double rows[3][3] = {
		{ ys, 0, cs * 2 * (1 - kr) },
		{ ys, -cs * 2 * kb * (1 - kb) / kg, -cs * 2 * kr * (1 - kr) / kg },
		{ ys, cs * 2 * (1 - kb), 0 },
	};
	for (int r = 0; r < 3; ++r) {
		offset[r] = float(-(rows[r][0] * y0 + rows[r][1] * c0 + rows[r][2] * c0));
		for (int c = 0; c < 3; ++c) matrix[r * 3 + c] = float(rows[r][c] * read);
	}
}

snurra_video_gl::snurra_video_gl(QWidget *parent) : QOpenGLWidget(parent) {
	setAttribute(Qt::WA_TransparentForMouseEvents);
	setFocusPolicy(Qt::NoFocus);
}

snurra_video_gl::~snurra_video_gl() {
	if (!m_ready || !context()) return;
	makeCurrent();
	for (layer_t &layer : m_layers) {
		let_go(layer, 0);
		let_go(layer, 1);
		glDeleteTextures(3, layer.textures);
	}
	doneCurrent();
}

void snurra_video_gl::fail(const char *why) {
	if (m_failed) return;
	m_failed = true;
	qCWarning(video_gl_log, "films drawn by the processors after all: %s", why);
	if (on_failed) QMetaObject::invokeMethod(this, [this] { if (on_failed) on_failed(); }, Qt::QueuedConnection);
}

void snurra_video_gl::initializeGL() {
	if (!context() || !context()->isValid()) return fail("no OpenGL context for the picture");
	initializeOpenGLFunctions();
	if (!m_program.addShaderFromSourceCode(QOpenGLShader::Vertex, VERTEX) || !m_program.addShaderFromSourceCode(QOpenGLShader::Fragment, FRAGMENT)) {
		qCWarning(video_gl_log, "the shader: %s", qUtf8Printable(m_program.log()));
		return fail("the colour shader would not build");
	}
	m_program.bindAttributeLocation("position", 0);
	m_program.bindAttributeLocation("corner", 1);
	if (!m_program.link()) {
		qCWarning(video_gl_log, "the shader: %s", qUtf8Printable(m_program.log()));
		return fail("the colour shader would not link");
	}
	for (layer_t &layer : m_layers) {
		glGenTextures(3, layer.textures);
		for (unsigned texture : layer.textures) {
			glBindTexture(GL_TEXTURE_2D, texture);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		}
		layer.uploaded = 0;
		layer.texture_width[0] = layer.texture_width[1] = layer.texture_width[2] = 0;
	}
	m_ready = true;
	qCDebug(video_gl_log, "drawing films with OpenGL %d.%d%s", context()->format().majorVersion(), context()->format().minorVersion(),
	        context()->isOpenGLES() ? " ES" : "");
}

void snurra_video_gl::show_frame(const snurra_video_frame &frame) {
	show_frames({ { frame, 1.0 } });
}

void snurra_video_gl::show_frames(const std::vector<std::pair<snurra_video_frame, double>> &frames) {
	const size_t count = std::min(frames.size(), m_layers.size());
	for (size_t i = 0; i < count; ++i) {
		layer_t &layer = m_layers[i];
		const snurra_video_frame &frame = frames[i].first;
		layer.weight = std::max(0.0, frames[i].second);
		/* The frame held already -- a screen asks more often than frames
		 * come, or stands paused: painted again, not uploaded again. */
		if (frame.planes ? frame.planes == layer.planes : (!layer.planes && frame.image.cacheKey() == layer.image.cacheKey())) continue;
		layer.planes = frame.planes;
		layer.image = frame.planes ? QImage() : frame.image;
		++layer.given;
	}
	for (size_t i = count; i < m_layers.size(); ++i) {
		m_layers[i].planes.reset();
		m_layers[i].image = QImage();
	}
	m_count = count;
	update();
}

QRect snurra_video_gl::fitted(const layer_t &layer) const {
	const QSize shape = layer.planes ? layer.planes->shown : layer.image.size();
	if (shape.isEmpty()) return rect();
	const QSize fit = shape.scaled(size(), Qt::KeepAspectRatio);
	return QRect(QPoint((width() - fit.width()) / 2, (height() - fit.height()) / 2), fit);
}

QRect snurra_video_gl::picture_rect() const {
	return m_count > 0 ? fitted(m_layers[0]) : rect();
}

#ifndef GL_LUMINANCE16
#define GL_LUMINANCE16 0x8042
#endif
#ifndef GL_LUMINANCE16_ALPHA16
#define GL_LUMINANCE16_ALPHA16 0x8048
#endif

#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_R16
#define GL_R16 0x822A
#endif
#ifndef GL_RG8
#define GL_RG8 0x822B
#endif
#ifndef GL_RG16
#define GL_RG16 0x822C
#endif
#ifndef GL_RED
#define GL_RED 0x1903
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif

/* A texture CUDA had, given back before it is made anew or goes. */
void snurra_video_gl::let_go(layer_t &layer, int plane) {
	if (plane < 0 || plane >= 2 || !layer.registered[plane]) return;   /* two planes only are CUDA's */
	if (const cuda_api_t *cu = cuda_api()) cu->unregister(layer.registered[plane]);
	layer.registered[plane] = nullptr;
}

/*
 * A frame still on the card copied into the layer's textures by the
 * card itself (project.md #video-on-the-card): luma and the chroma pairs
 * as one- and two-channel textures CUDA may write, each its plane's own
 * width, so nothing crosses to the processors' memory. Gone wrong, every
 * later frame is copied back (card_copy_failed) and this one is black.
 */
bool snurra_video_gl::upload_on_card(layer_t &layer) {
	const snurra_video_planes &planes = *layer.planes;
	const cuda_api_t *cu = cuda_api();
	if (!cu || card_copy_failed().load()) return false;
	auto failed = [&](const char *what, cuda_api_t::result_t error) {
		const char *name = nullptr;
		cu->error_name(error, &name);
		qCWarning(video_gl_log, "copying a frame on the graphics card: %s gave %s; frames are copied back from now on", what, name ? name : "?");
		card_copy_failed().store(true);
		return false;
	};
	if (const cuda_api_t::result_t error = cu->push(planes.card_context)) return failed("making CUDA's context current", error);
	bool ok = true;
	for (int p = 0; p < 2 && ok; ++p) {
		const bool pairs = p == 1;
		const int inside = planes.deep ? (pairs ? GL_RG16 : GL_R16) : (pairs ? GL_RG8 : GL_R8);
		const int wide = pairs ? (planes.width + 1) / 2 : planes.width;
		const int high = pairs ? (planes.height + 1) / 2 : planes.height;
		glActiveTexture(GL_TEXTURE0 + p);
		glBindTexture(GL_TEXTURE_2D, layer.textures[p]);
		if (wide != layer.texture_width[p] || high != layer.texture_height[p] || inside != layer.texture_format[p] || !layer.registered[p]) {
			let_go(layer, p);
			glTexImage2D(GL_TEXTURE_2D, 0, inside, wide, high, 0, pairs ? GL_RG : GL_RED, planes.deep ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE, nullptr);
			layer.texture_width[p] = wide;
			layer.texture_height[p] = high;
			layer.texture_format[p] = inside;
			if (const cuda_api_t::result_t error = cu->register_image(&layer.registered[p], layer.textures[p], GL_TEXTURE_2D, cuda_api_t::register_write_discard)) {
				layer.registered[p] = nullptr;
				ok = failed("giving CUDA a texture", error);
				break;
			}
		}
		void *array = nullptr;
		if (const cuda_api_t::result_t error = cu->map(1, &layer.registered[p], nullptr)) {
			ok = failed("mapping a texture", error);
			break;
		}
		cuda_api_t::copy_t copy{};
		copy.src_type = cuda_api_t::memory_device;
		copy.src_device = cuda_api_t::device_ptr_t(reinterpret_cast<uintptr_t>(planes.data[p]));
		copy.src_pitch = size_t(planes.stride[p]);
		copy.dst_type = cuda_api_t::memory_array;
		copy.width_bytes = size_t(wide) * (pairs ? 2 : 1) * (planes.deep ? 2 : 1);
		copy.height = size_t(high);
		cuda_api_t::result_t error = cu->mapped_array(&array, layer.registered[p], 0, 0);
		if (!error) {
			copy.dst_array = array;
			error = cu->copy(&copy);
		}
		cu->unmap(1, &layer.registered[p], nullptr);
		if (error) ok = failed("copying a plane", error);
	}
	void *was = nullptr;
	cu->pop(&was);
	layer.on_card_textures = ok;
	layer.uploaded = layer.given;
	return ok;
}

void snurra_video_gl::upload(layer_t &layer) {
	const snurra_video_planes &planes = *layer.planes;
	if (planes.on_card) {
		upload_on_card(layer);
		return;
	}
	layer.on_card_textures = false;
	glPixelStorei(GL_UNPACK_ALIGNMENT, planes.deep ? 2 : 1);
	const int count = planes.layout == snurra_video_planes::nv12 ? 2 : 3;
	const int bytes = planes.deep ? 2 : 1;
	const GLenum type = planes.deep ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE;
	for (int p = 0; p < count; ++p) {
		const bool pairs = planes.layout == snurra_video_planes::nv12 && p == 1;
		const int format = pairs ? GL_LUMINANCE_ALPHA : GL_LUMINANCE;
		/* 16 bits kept as 16, not the 8 an unsized format may be given. */
		const int inside = !planes.deep ? format : pairs ? GL_LUMINANCE16_ALPHA16 : GL_LUMINANCE16;
		const int wide = planes.stride[p] / bytes / (pairs ? 2 : 1);
		const int high = p == 0 ? planes.height : (planes.height + (1 << planes.chroma_shift_y) - 1) >> planes.chroma_shift_y;
		glActiveTexture(GL_TEXTURE0 + p);
		glBindTexture(GL_TEXTURE_2D, layer.textures[p]);
		const bool cudas = p < 2 && layer.registered[p];
		if (wide != layer.texture_width[p] || high != layer.texture_height[p] || inside != layer.texture_format[p] || cudas) {
			let_go(layer, p);
			glTexImage2D(GL_TEXTURE_2D, 0, inside, wide, high, 0, GLenum(format), type, planes.data[p]);
			layer.texture_width[p] = wide;
			layer.texture_height[p] = high;
			layer.texture_format[p] = inside;
		} else {
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, wide, high, GLenum(format), type, planes.data[p]);
		}
	}
	layer.uploaded = layer.given;
}

void snurra_video_gl::draw_planes(layer_t &layer, const QRect &at, float opacity) {
	if (layer.uploaded != layer.given) upload(layer);
	const snurra_video_planes &planes = *layer.planes;
	const qreal ratio = devicePixelRatioF();
	/* OpenGL counts up from the bottom. */
	glViewport(GLint(std::lround(at.x() * ratio)), GLint(std::lround((height() - at.bottom() - 1) * ratio)), GLsizei(std::lround(at.width() * ratio)),
	           GLsizei(std::lround(at.height() * ratio)));
	/* Over what is drawn already, by `opacity`: each layer after the first
	 * so, at its weight's share of all so far, makes their weighted mean. */
	if (opacity < 1) {
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	} else {
		glDisable(GL_BLEND);
	}
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_SCISSOR_TEST);
	m_program.bind();
	const bool nv12 = planes.layout == snurra_video_planes::nv12;
	const char *const samplers[3] = { "plane0", "plane1", "plane2" };
	const char *const fits[3] = { "fit0", "fit1", "fit2" };
	const char *const edges[3] = { "edge0", "edge1", "edge2" };
	for (int p = 0; p < 3; ++p) {
		glActiveTexture(GL_TEXTURE0 + p);
		glBindTexture(GL_TEXTURE_2D, layer.textures[p]);
		m_program.setUniformValue(samplers[p], p);
		const int wide = p == 0 ? planes.width : (planes.width + (1 << planes.chroma_shift_x) - 1) >> planes.chroma_shift_x;
		const int texture = std::max(1, layer.texture_width[p]);
		const int high = std::max(1, layer.texture_height[p]);
		m_program.setUniformValue(fits[p], float(wide) / float(texture), 1.0f);
		m_program.setUniformValue(edges[p], (float(wide) - 0.5f) / float(texture), (float(high) - 0.5f) / float(high));
	}
	m_program.setUniformValue("nv12", nv12 ? 1 : 0);
	m_program.setUniformValue("green", layer.on_card_textures ? 1 : 0);
	m_program.setUniformValue("opacity", opacity);
	float matrix[9], offset[3];
	snurra_video_gl_matrix(planes, matrix, offset);
	m_program.setUniformValue("matrix", QMatrix3x3(matrix));
	m_program.setUniformValue("offset", offset[0], offset[1], offset[2]);
	/* The shown corners, top left, top right, bottom left, bottom right,
	 * and where each is on the stored picture once turned clockwise. */
	const float position[8] = { -1, 1, 1, 1, -1, -1, 1, -1 };
	const float shown[4][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
	float corner[8];
	for (int c = 0; c < 4; ++c) {
		const float x = shown[c][0], y = shown[c][1];
		float u = x, v = y;
		if (planes.rotation == 90) u = y, v = 1 - x;
		else if (planes.rotation == 180) u = 1 - x, v = 1 - y;
		else if (planes.rotation == 270) u = 1 - y, v = x;
		corner[c * 2] = u;
		corner[c * 2 + 1] = v;
	}
	m_program.enableAttributeArray(0);
	m_program.enableAttributeArray(1);
	m_program.setAttributeArray(0, GL_FLOAT, position, 2);
	m_program.setAttributeArray(1, GL_FLOAT, corner, 2);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	m_program.disableAttributeArray(0);
	m_program.disableAttributeArray(1);
	m_program.release();
	glDisable(GL_BLEND);
	glActiveTexture(GL_TEXTURE0);
	glViewport(0, 0, GLsizei(std::lround(width() * ratio)), GLsizei(std::lround(height() * ratio)));
}

void snurra_video_gl::paintGL() {
	const int64_t began_ns = snurra_thread_cpu_ns();
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT);
	/* Each layer over those before it at its weight's share of all of
	 * them so far: together, their mean by weight. */
	double so_far = 0;
	std::vector<std::pair<size_t, float>> pictures;   /* layers drawn from a picture, and their opacity */
	for (size_t i = 0; i < m_count; ++i) {
		layer_t &layer = m_layers[i];
		if (layer.weight <= 0 || (!layer.planes && layer.image.isNull())) continue;
		so_far += layer.weight;
		const float opacity = float(layer.weight / so_far);
		if (m_ready && layer.planes) {
			if (layer.uploaded != layer.given) upload(layer);
			if (layer.planes->on_card && !layer.on_card_textures) continue;   /* black: copied back from the next frame on */
			draw_planes(layer, fitted(layer), opacity);
		}
		else pictures.push_back({ i, opacity });
	}
	{
		QPainter painter(this);
		for (const auto &[i, opacity] : pictures) {
			const layer_t &layer = m_layers[i];
			const QRect at = fitted(layer);
			if (layer.image.size() != at.size()) painter.setRenderHint(QPainter::SmoothPixmapTransform);
			painter.setOpacity(opacity);
			painter.drawImage(at, layer.image);
		}
		painter.setOpacity(1);
		if (paint_over) paint_over(painter, picture_rect());
	}
	m_painted_ns += snurra_thread_cpu_ns() - began_ns;
	++m_paints;
}
