#ifndef SNURRA_VOICE_PANEL_H
#define SNURRA_VOICE_PANEL_H

#include <functional>

#include "snurra/follower_panel.h"
#include "snurra/voice_follower.h"

class QLineEdit;

/*
 * The voice follower's panel (project.md #voice-follower; follower_panel.h):
 * its words, in a line of their own with SAY beside them; its voices, from
 * robot to choir, and the people's of Piper where it is installed
 * (voice_person.h), a bar along the words' foot while one reads them; its knobs -- sing, busy, push, space, length, memory,
 * parts -- and the sound's -- pitch, robot, size, breath, vibrato, glide,
 * bright, width, level -- kept as voice/NAME and learned as voice_NAME, SAY
 * as voice_say.
 */
class snurra_voice_panel : public snurra_follower_panel {
	Q_OBJECT
public:
	explicit snurra_voice_panel(std::function<snurra_voice_follower *()> follower, QWidget *parent = nullptr, int number = 1);
	snurra_voice_params params() const;
	QString text() const;
	void set_text(const QString &text);

protected:
	void apply(snurra_follower *follower) override;

private:
	void show_making();

	QLineEdit *m_words = nullptr;
	QWidget *m_making = nullptr;
	std::function<snurra_voice_follower *()> m_follower;
};

#endif
