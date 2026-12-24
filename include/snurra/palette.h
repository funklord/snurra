#ifndef SNURRA_PALETTE_H
#define SNURRA_PALETTE_H

class QWidget;

/*
 * Colours in the library's own widgets, from whatever palette the host or
 * the player gives (project.md sec 3b). Whether the desktop is dark is the
 * player's question, answered by qtkit's theme; a host keeps its own.
 */

/* A label said quieter: its text two thirds of the way from its ground,
 * in whatever palette it has. Not QPalette::PlaceholderText, which
 * Android's default palette leaves unseen (2026-11-13: the EQ's names,
 * the library's line and an empty deck's word were all missing). */
void snurra_mute(QWidget *label);

/*
 * `palette` with each of the pairs Qt draws words in that falls short of
 * WCAG AA -- 4.5 to 1 -- moved the least that reaches it (project.md
 * #accessibility): a highlight made darker or lighter under its words,
 * its hue kept (Fusion's light #308cc6 under white was 3.7), a
 * placeholder made stronger on its field. Pairs that read are as they
 * were, so a desktop's own scheme stands wherever it can be read.
 */
class QPalette;
QPalette snurra_readable(const QPalette &palette);
/* The player's: its palette kept readable, at once and whenever the
 * desktop gives another. A host linking the library keeps its own. */
class QApplication;
void snurra_keep_readable(QApplication &application);

#endif
