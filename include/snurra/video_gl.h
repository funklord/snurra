#ifndef SNURRA_VIDEO_GL_H
#define SNURRA_VIDEO_GL_H

#include "snurra/video.h"

#include <QImage>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>

#include <cstdint>
#include <functional>
#include <memory>

/*
 * Whether a film may be drawn on the graphics card here (project.md
 * #video-on-the-card): an OpenGL context can be made, and its renderer is
 * a card's, not a processor's -- llvmpipe and its kin draw on the
 * processors, at a higher cost than converting here (mpv on one, 2026-12-22:
 * 2.3 processors and 450 frames dropped in 20 s). $SNURRA_VIDEO_GL=0 says
 * never, =1 always, a software renderer too (for a test). Asked once.
 */
bool snurra_video_gl_usable();
/* And it takes 16-bit samples (10-bit films) as they are: desktop OpenGL. */
bool snurra_video_gl_deep();

/* The shader's colour: rgb = matrix * yuv + offset, yuv each 0..1 of its
 * storage (a byte, or 16 bits where deep), `matrix` row by row, for the
 * planes' matrix, range and depth. */
void snurra_video_gl_matrix(const snurra_video_planes &planes, float matrix[9], float offset[3]);

/*
 * A film's picture drawn on the graphics card: its YUV planes uploaded as
 * they were decoded, turned into colour, scaled and rotated by a shader,
 * so the processors neither convert nor scale it. A frame with no planes
 * (a layout they do not carry) is drawn from its picture. What is over the
 * picture -- subtitles, the clock, a word -- is painted by `paint_over`
 * onto it, with `at` the picture's place in this widget's coordinates.
 * Mouse and keys go to the parent.
 */
class snurra_video_gl : public QOpenGLWidget, protected QOpenGLFunctions {
public:
	explicit snurra_video_gl(QWidget *parent);
	~snurra_video_gl() override;

	void show_frame(const snurra_video_frame &frame);
	/* Where the picture is, as large as fits and centred. */
	QRect picture_rect() const;
	/* The context could not be made or the shader would not build: the
	 * parent draws instead. Called once, on this thread. */
	std::function<void()> on_failed;
	bool failed() const { return m_failed; }
	std::function<void(QPainter &, const QRect &at)> paint_over;
	/* What drawing costs this thread, as the view's own (tile.cpp). */
	int64_t painted_ns() const { return m_painted_ns; }
	int64_t paints() const { return m_paints; }

protected:
	void initializeGL() override;
	void paintGL() override;

private:
	void fail(const char *why);
	void upload(const snurra_video_planes &planes);
	void draw_planes(const snurra_video_planes &planes, const QRect &at);

	std::shared_ptr<const snurra_video_planes> m_planes;
	uint64_t m_given = 0, m_uploaded = 0;   /* frames given, and which of them the textures hold */
	QImage m_image;
	QOpenGLShaderProgram m_program;
	unsigned m_textures[3] = { 0, 0, 0 };
	int m_texture_width[3] = { 0, 0, 0 }, m_texture_height[3] = { 0, 0, 0 };
	int m_texture_format[3] = { 0, 0, 0 };
	bool m_ready = false;
	bool m_failed = false;
	int64_t m_painted_ns = 0, m_paints = 0;
};

#endif
