#include "snurra/file_dialog.h"

#include <QAbstractFileIconProvider>
#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QIcon>
#include <QMimeDatabase>
#include <QStyle>
#include <QUrl>

namespace {

class icons_by_name : public QAbstractFileIconProvider {
public:
	/* Made on the main thread: the model asks from a thread of its own. */
	icons_by_name()
	    : m_folder(QApplication::style()->standardIcon(QStyle::SP_DirIcon)),
	      m_file(QApplication::style()->standardIcon(QStyle::SP_FileIcon)),
	      m_drive(QApplication::style()->standardIcon(QStyle::SP_DriveHDIcon)) {}

	QIcon icon(IconType type) const override {
		switch (type) {
		case Folder: return m_folder;
		case File: return m_file;
		case Drive: return m_drive;
		default: return QAbstractFileIconProvider::icon(type);
		}
	}

	QIcon icon(const QFileInfo &info) const override {
		if (info.isRoot()) return m_drive;
		if (info.isDir()) return m_folder;
		/* By the name alone: MatchExtension reads nothing of the file. */
		const QMimeType type = m_types.mimeTypeForFile(info.fileName(), QMimeDatabase::MatchExtension);
		if (!type.isDefault()) {
			const QIcon themed = QIcon::fromTheme(type.iconName(), QIcon::fromTheme(type.genericIconName()));
			if (!themed.isNull()) return themed;
		}
		return m_file;
	}

	QString type(const QFileInfo &info) const override {
		if (info.isRoot()) return QApplication::translate("snurra_icons_by_name", "Drive");
		if (info.isDir()) return QApplication::translate("snurra_icons_by_name", "Folder");
		const QMimeType type = m_types.mimeTypeForFile(info.fileName(), QMimeDatabase::MatchExtension);
		if (!type.isDefault()) return type.comment();
		return info.suffix().isEmpty() ? QApplication::translate("snurra_icons_by_name", "File")
		                               : QApplication::translate("snurra_icons_by_name", "%1 File").arg(info.suffix());
	}

private:
	const QIcon m_folder, m_file, m_drive;
	const QMimeDatabase m_types;
};

/* As Qt's static functions do: a file URL, a content: one as text. */
QString answer_of(const QUrl &chosen) {
	return chosen.isLocalFile() || chosen.isEmpty() ? chosen.toLocalFile() : chosen.toString();
}

QString ask(QFileDialog &dialog) {
	dialog.setIconProvider(snurra_icons_by_name());
	dialog.setSupportedSchemes({ QStringLiteral("file") });
	if (dialog.exec() != QDialog::Accepted) return {};
	return answer_of(dialog.selectedUrls().value(0));
}

}   // namespace

QAbstractFileIconProvider *snurra_icons_by_name() {
	static icons_by_name *made = new icons_by_name;
	return made;
}

QString snurra_open_file_name(QWidget *parent, const QString &caption, const QString &dir, const QString &filter) {
	QFileDialog dialog(parent, caption, dir, filter);
	dialog.setFileMode(QFileDialog::ExistingFile);
	return ask(dialog);
}

QString snurra_save_file_name(QWidget *parent, const QString &caption, const QString &dir, const QString &filter) {
	QFileDialog dialog(parent, caption, dir, filter);
	dialog.setFileMode(QFileDialog::AnyFile);
	dialog.setAcceptMode(QFileDialog::AcceptSave);
	return ask(dialog);
}

QString snurra_existing_folder(QWidget *parent, const QString &caption, const QString &dir) {
	QFileDialog dialog(parent, caption, dir);
	dialog.setFileMode(QFileDialog::Directory);
	dialog.setOption(QFileDialog::ShowDirsOnly, true);
	return ask(dialog);
}
