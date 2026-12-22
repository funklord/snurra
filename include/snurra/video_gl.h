#ifndef SNURRA_VIDEO_GL_H
#define SNURRA_VIDEO_GL_H

#include "snurra/video.h"

#include <QImage>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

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
/* And frames decoded by CUDA where they are, copied into its textures on
 * the card: NVIDIA's driver there, $SNURRA_CARD_COPY not 0, and no copy
 * gone wrong yet. */
bool snurra_video_gl_card_frames();

/*
 * A window its films' pictures may be drawn on the card in, made so as it
 * is made: a card widget added to a window already on the screen left it
 * black (2026-12-22), so a hidden one is put in first, and the window
 * says so in its property "snurra_card". Nothing where the card cannot.
 */
void snurra_video_gl_prepare(QWidget *window);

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
	/* Up to four frames, each by its weight: together their mean -- the
	 * decks' films mixed as they are heard. The first's place is the
	 * picture's (picture_rect). */
	void show_frames(const std::vector<std::pair<snurra_video_frame, double>> &frames);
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
	struct layer_t {
		std::shared_ptr<const snurra_video_planes> planes;
		QImage image;
		double weight = 0;
		uint64_t given = 0, uploaded = 0;   /* frames given, and which of them the textures hold */
		unsigned textures[3] = { 0, 0, 0 };
		int texture_width[3] = { 0, 0, 0 }, texture_height[3] = { 0, 0, 0 };
		int texture_format[3] = { 0, 0, 0 };
		void *registered[2] = { nullptr, nullptr };   /* the textures as CUDA has them */
		bool on_card_textures = false;                /* filled on the card: RG, not luminance-alpha */
	};
	void fail(const char *why);
	void upload(layer_t &layer);
	bool upload_on_card(layer_t &layer);
	void let_go(layer_t &layer, int plane);
	void draw_planes(layer_t &layer, const QRect &at, float opacity);
	QRect fitted(const layer_t &layer) const;

	QOpenGLShaderProgram m_program;
	std::array<layer_t, 4> m_layers;
	size_t m_count = 0;
	bool m_ready = false;
	bool m_failed = false;
	int64_t m_painted_ns = 0, m_paints = 0;
};

#endif
