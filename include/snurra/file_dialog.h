#ifndef SNURRA_FILE_DIALOG_H
#define SNURRA_FILE_DIALOG_H

#include <QString>

class QAbstractFileIconProvider;
class QWidget;

/*
 * Files and folders listed without a file opened. Qt's file system model
 * -- the Traktor layout's folder tree, Qt's own file dialog -- asks its
 * icon provider for each file's icon and type, and Qt's provider reads
 * the start of each file to know its type. Closing a descriptor of a file
 * ends every POSIX lock the process holds on it, so a folder looked into
 * that held the store (store.h) took SQLite's locks away, and another
 * snurra deleted the store's WAL under this one (2026-12-25). This one
 * goes by the name alone: an icon for its type, a folder's for a folder.
 */
QAbstractFileIconProvider *snurra_icons_by_name();

/* As QFileDialog's own static functions, the same arguments and answers,
 * but listing with the icons above where the dialog is Qt's own. */
QString snurra_open_file_name(QWidget *parent, const QString &caption, const QString &dir = QString(), const QString &filter = QString());
QString snurra_save_file_name(QWidget *parent, const QString &caption, const QString &dir = QString(), const QString &filter = QString());
QString snurra_existing_folder(QWidget *parent, const QString &caption, const QString &dir = QString());

#endif
