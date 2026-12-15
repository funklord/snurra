#ifndef SNURRA_STORAGE_ACCESS_H
#define SNURRA_STORAGE_ACCESS_H

#include <functional>

class QWidget;

/*
 * Android: asks once, over `parent`, whether snurra may read all files,
 * which the media permissions do not reach (android/src/.../
 * snurra_storage.java says which kinds of file they leave out). Android
 * grants it on its own settings page; `granted` is called on the GUI
 * thread when snurra is back in front with the grant, so the browser can
 * list what it could not see. Nothing is asked where it is held already,
 * or where it was asked before.
 */
void snurra_ask_all_files(QWidget *parent, std::function<void()> granted);

#endif
