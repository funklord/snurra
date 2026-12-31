#include "snurra/render.h"
#include "snurra/in_window.h"

#include <QDir>
#include <QFile>
#include "snurra/file_dialog.h"
#include <QFileInfo>
#include <QMessageBox>
#include <QProgressDialog>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <thread>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

#include "snurra/flac_file.h"
#include "snurra/source.h"
#include "snurra/timeline.h"
#include "snurra/app_state.h"

bool snurra_render_set(const std::vector<snurra_tile_state> &states, const QString &path, const snurra_master_settings &master,
                       int rate, const std::function<bool(double done)> &progress, QString *error, const snurra_desk &desk) {
	/* Under a name of its own until it is whole, then renamed over `path`:
	 * a file already there -- perhaps a tune, perhaps one of this very
	 * set -- is not touched by a render that fails or is stopped. */
	const QString part = path + QStringLiteral(".%1.part").arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
	auto fail = [&](const QString &why) {
		if (error) *error = why;
		QFile::remove(part);
		return false;
	};
	if (states.empty() || rate <= 0) return fail(QStringLiteral("nothing to render"));
	std::unique_ptr<snurra_source> source = snurra_open_timeline(states, rate, desk);
	if (!source || source->length() <= 0) return fail(QStringLiteral("the set has no length"));
	const int64_t length = source->length();

	snurra_flac_file file;
	if (!file.open(part, rate)) return fail(file.error());
	constexpr int block = 4608;   /* FLAC's own, so a block is one of its frames */
	/* As it stood when the set was started: its level there, not easing. */
	snurra_master_stage stage;
	{
		std::vector<float> silence(size_t(2 * (rate / 50)), 0.0f);
		float peak = 0, least = 1;
		stage.run(silence.data(), int(silence.size() / 2), rate, master, peak, least);
	}
	std::vector<float> sound(size_t(2 * block));
	/* The stage gives each frame a little later than it takes it: what
	 * comes first is the silence before, and the set's last frames are
	 * asked out of it after. */
	const int late = snurra_master_stage::held_back(rate);
	int before = late;
	int64_t read = 0;
	for (;;) {
		const int n = source->read(sound.data(), block);
		if (n <= 0) {
			if (source->at_end() || read >= length) break;
			return fail(QStringLiteral("a track stopped short at %1 s").arg(double(read) / rate, 0, 'f', 1));
		}
		float peak = 0, least = 1;
		stage.run(sound.data(), n, rate, master, peak, least);
		const int skip = std::min(before, n);
		before -= skip;
		if (n > skip && !file.write(sound.data() + 2 * skip, n - skip)) return fail(file.error());
		read += n;
		if (progress && !progress(std::min(1.0, double(read) / double(length)))) return fail(QStringLiteral("stopped"));
	}
	std::vector<float> last(size_t(2 * late), 0.0f);
	float peak = 0, least = 1;
	stage.run(last.data(), late, rate, master, peak, least);
	if (!file.write(last.data() + 2 * before, late - before)) return fail(file.error());
	if (!file.finish()) return fail(file.error());
	source.reset();
	if (std::rename(QFile::encodeName(part).constData(), QFile::encodeName(path).constData()) != 0)
		return fail(QStringLiteral("not renamed to %1: %2").arg(path, QString::fromLocal8Bit(std::strerror(errno))));
	return true;
}

void snurra_render_asked(QWidget *parent, const std::vector<snurra_tile_state> &states, const snurra_master_settings &master,
                         int rate, const QString &named, const snurra_desk &desk, const QString &to) {
	if (states.empty()) return;
	const QString folder = snurra_music_folder();
	const QString path = !to.isEmpty() ? to
	                                   : snurra_save_file_name(parent, QObject::tr("Render the set to FLAC"),
	                                                           QDir(folder).filePath(named + QStringLiteral(" (set).flac")),
	                                                           QObject::tr("FLAC (*.flac)"));
	if (path.isEmpty()) return;
	/* On a thread of its own, told the share done and whether to stop,
	 * the dialog polling both: no call into the window from it. */
	struct shared {
		std::atomic<int> permille{ 0 };
		std::atomic<bool> stop{ false };
		std::atomic<bool> finished{ false };
		bool made = false;
		QString error;
	};
	auto run = std::make_shared<shared>();
	QProgressDialog *dialog = new QProgressDialog(QObject::tr("Rendering %1").arg(QFileInfo(path).fileName()), QObject::tr("Stop"), 0, 1000, parent);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->setWindowModality(Qt::WindowModal);
	dialog->setMinimumDuration(0);
	if (snurra_in_window()) snurra_open(dialog);   /* else it shows itself */
	std::thread([run, states, path, master, rate, desk] {
		snurra_name_thread("snurra render");
		run->made = snurra_render_set(states, path, master, rate, [run](double done) {
			run->permille.store(int(done * 1000));
			return !run->stop.load();
		}, &run->error, desk);
		run->finished.store(true, std::memory_order_release);
	}).detach();
	QTimer *poll = new QTimer(dialog);
	QObject::connect(dialog, &QProgressDialog::canceled, dialog, [run] { run->stop.store(true); });
	/* The window going -- the process ending with it -- stops the render
	 * and waits for it to remove what it began: a block is some 0.1 s of
	 * the set, so the wait is short. */
	QObject::connect(dialog, &QObject::destroyed, [run] {
		run->stop.store(true);
		for (int waited = 0; !run->finished.load(std::memory_order_acquire) && waited < 5000; waited += 5)
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
	});
	QObject::connect(poll, &QTimer::timeout, dialog, [parent, run, dialog, path] {
		if (!run->finished.load(std::memory_order_acquire)) {
			dialog->setValue(run->permille.load());
			return;
		}
		dialog->close();
		if (!run->made && run->error != QLatin1String("stopped"))
			snurra_say(parent, QMessageBox::Warning, QObject::tr("Render the set to FLAC"), QObject::tr("%1 was not made: %2").arg(path, run->error));
	});
	poll->start(100);
}
