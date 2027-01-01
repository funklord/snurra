/*
 * A tile in a program of its own (project.md sec 1: BeerSSH's tile,
 * fuzzypickles' player), made the way a consumer makes one --
 * snurra_tile::embedded, an engine of the consumer's, bytes from its
 * transport -- and seen from outside, through the tile's own state: it
 * plays, holds where the bytes stop and goes on when they come, and closing
 * it leaves no deck behind in the engine, whichever goes first.
 *
 * The tests are in embed_test_1.cpp to embed_test_8.cpp and only declared
 * here, with what they share: one file of 26,000 lines was one compile, so
 * a change to a single test held a build for all of it. A new test goes
 * where its neighbours are, or into the shortest.
 */
#ifndef SNURRA_TEST_EMBED_TEST_H
#define SNURRA_TEST_EMBED_TEST_H

#include <QSpinBox>
#include <QDialogButtonBox>
#include <QDialog>
#include <QMenu>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QAccessible>
#include <QButtonGroup>
#include <QRegularExpression>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QInputDialog>
#include <QMessageBox>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QToolTip>
#include <QTimer>
#include <QApplication>
#include <QDial>
#include <QMimeData>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QScreen>
#include <QSettings>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QElapsedTimer>
#include <QScroller>
#include <QAbstractItemModel>
#include <QGuiApplication>
#include <QStyleHints>
#include <QSlider>
#include <QScrollArea>
#include <QScrollBar>
#include <QSizeGrip>
#include <QTreeView>
#include <QWheelEvent>
#include <QSignalSpy>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QTranslator>
#include <QThread>
#include <QToolButton>

#include <cmath>
#include <thread>
#include <random>
#include <QLocalSocket>
#include <QScopeGuard>
#include <QDir>
#include <QCoreApplication>
#include <cstring>
#include <QComboBox>
#include <QWhatsThis>
#include <QGridLayout>
#include <QProgressBar>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QtTest>
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
#include <linux/input.h>
#include <unistd.h>
#endif

#include <set>

#include <alsa/asoundlib.h>

#include <memory>

#include "step_back.h"
#include "qtkit/qtkit_back_key.h"
#include "qtkit/qtkit_fit.h"
#include "qtkit/qtkit_style.h"
#include "snurra/in_window.h"
#ifdef CONFIG_SNURRA_FOLLOWERS
#include "snurra/follower_view.h"
#include "snurra/follower_overview.h"
#endif
#include "snurra/set_file.h"
#include "snurra/clock.h"
#include "snurra/beside.h"
#include "snurra/discogs.h"
#include "snurra/store.h"
#include "snurra/engine.h"
#include "snurra/motion.h"
#include "snurra/moved.h"
#include "snurra/hot_cues.h"
#include "snurra/names.h"
#include "snurra/eq_knobs.h"
#ifdef CONFIG_SNURRA_EQ_LINE
#include "snurra/eq_line.h"
#endif
#include "snurra/embed.h"
#include "snurra/separate.h"
#ifdef CONFIG_SNURRA_LYRICS
#include "snurra/lyrics.h"
#include "snurra/lyric_strip.h"
#include "snurra/lyrics_maker.h"
#include "snurra/screen.h"
#endif
#include "snurra/beat_map.h"
#include "snurra/deck_waves.h"
#include "snurra/wave_style.h"
#include "snurra/fx.h"
#include "snurra/drum_sounds.h"
#include "snurra/fx_panel.h"
#include "snurra/sound_fx_panel.h"
#include "snurra/touch_pad.h"
#include "snurra/deck.h"
#include "snurra/deck_head.h"
#include "snurra/mixer.h"
#include "snurra/controls.h"
#include "snurra/palette.h"
#ifdef CONFIG_SNURRA_FOLLOWERS
#include "snurra/bass_follower.h"
#include "snurra/bass_panel.h"
#include "snurra/drum_follower.h"
#include "snurra/drum_panel.h"
#include "snurra/chord_follower.h"
#include "snurra/chord_panel.h"
#include "snurra/guitar_panel.h"
#include "snurra/organ_panel.h"
#include "snurra/arrange.h"
#include "snurra/fill.h"
#include "snurra/follower_rack.h"
#include "snurra/motion.h"
#include "snurra/moved.h"
#include "snurra/hot_cues.h"
#endif
#include "snurra/beats.h"
#include "snurra/midi.h"
#include "snurra/key_map.h"
#include <QKeySequenceEdit>
#include "snurra/tile_state.h"
#include "snurra/timeline.h"
#include "snurra/render.h"
#include "snurra/rating.h"
#include "snurra/tap.h"
#include "snurra/record_button.h"
#include "snurra/recording.h"
#include "snurra/marks.h"
#include "snurra/layout.h"
#include <QSplitter>
#include <QProgressDialog>
#include "snurra/wire.h"
#include "snurra/node.h"
#include "snurra/output.h"
#include "snurra/scanner.h"
#include "snurra/energy.h"
#include "snurra/scan_badges.h"
#include "snurra/genre.h"
#include "snurra/year.h"
#include "snurra/beats.h"
#include "snurra/input_panel.h"
#include "snurra/library.h"
#include "snurra/song_list.h"
#include "snurra/source.h"
#include "snurra/tile.h"
#include "qtkit/qtkit_theme.h"
#include "test_bytes.h"

class embed_test : public QObject {
	Q_OBJECT

private:
	void cross_by_hand(double &worst);

private slots:
	void initTestCase();
	void cleanup();
	void an_embedded_tile_plays_its_bytes_and_holds_where_they_stop();
	void a_closed_embedded_tile_retires_its_deck();
	void an_engine_gone_first_leaves_the_tile_safe_to_close();
	void an_envelope_is_drawn_on_the_waveform();
	void a_handover_carries_the_envelope();
	void a_tile_dragged_below_another_is_a_lane_of_its_own();
	void a_ruler_marks_the_bars_on_the_lanes_scale();
	void a_tracks_menu_removes_it_from_its_window();
	void a_window_has_one_bar_for_its_tiles();
	void a_drawer_adds_room_and_leaves_every_waveform_as_it_was();
	void the_look_is_drawers_or_square_as_asked();
	void a_jump_is_the_tracks_step();
	void a_jump_on_a_beat_is_whole_bars();
	void a_nudge_moves_one_lane_and_stays();
	void a_lane_at_a_tempo_keeps_the_groups_time();
	void sync_matches_a_beat_to_another();
	void files_dropped_on_a_window_join_it();
	void a_folder_or_a_link_dropped_joins_too();
	void a_trains_crossfade_is_drawn_on_its_tiles();
	void the_waveform_to_come_shows_on_a_hosts_dark_palette();
	void about_is_in_the_right_click_menu();
	void a_lane_dragged_later_starts_later_on_the_beat();
	void tiles_are_as_wide_as_their_time_on_the_timeline();
	void a_width_the_person_set_is_kept();
	void a_fresh_window_is_wide_enough_to_use();
	void a_trains_next_tile_dragged_comes_in_on_the_beat();
	void a_trains_head_dragged_takes_the_train_with_it();
	void loop_plays_again_from_the_start();
	void the_set_has_a_clock_and_stands_at_its_end();
	void the_library_lists_finds_and_hands_out_tunes();
	void a_search_cleared_leaves_the_list_in_its_order();
	void the_library_shows_its_folders_entered_or_as_a_tree();
	void tags_coming_in_move_tunes_within_their_folders();
	void a_sort_that_loses_a_tune_keeps_the_folder_open();
	void a_folder_opened_again_is_shown_as_kept_and_holds_still();
	void a_genre_given_by_hand_is_kept_beside_and_shown_over_the_files();
	void discogs_genre_is_shown_over_the_files_and_under_the_persons();
	void a_tune_moved_and_renamed_keeps_what_is_known_of_it();
	void a_fingers_library_scrolls_rather_than_drags();
	void a_finger_drawn_a_little_on_the_library_scrolls_and_chooses_nothing();
	void the_librarys_columns_keep_the_widths_dragged();
	void a_right_click_on_the_librarys_header_drags_no_width();
	void the_librarys_buttons_fold_into_more_as_its_window_narrows();
	void the_librarys_words_are_one_for_each_thing();
	void the_librarys_search_reads_columns_ranges_and_quotes();
	void a_search_kept_as_a_smart_playlist_finds_its_tunes_again();
	void a_list_of_songs_becomes_a_playlist_of_those_here();
	void a_playlist_named_with_an_ampersand_is_shown_as_written();
	void the_library_counts_plays_and_says_when_played_and_added();
	void a_tunes_stars_and_colour_are_kept_beside_it_and_searched_by();
	void a_smart_playlist_started_in_waits_for_its_tunes_tags();
	void the_library_lists_the_tunes_that_mix_with_the_one_chosen();
	void the_preparation_list_is_filled_by_a_key_and_keeps_its_order();
	void the_library_reads_comment_label_remixer_bitrate_and_type();
	void playlists_are_kept_in_folders_made_from_the_menu();
	void the_playlists_tree_shows_a_playlist_and_takes_a_drop();
	void the_nights_history_is_written_as_a_tracklist_with_its_times();
	void the_librarys_text_is_zoomed_by_the_keys_and_kept_once_chosen();
	void the_name_keeps_its_room_beside_many_columns();
	void a_file_dropped_on_a_tile_takes_its_place();
	void a_tile_dropped_on_another_trades_places();
	void the_tempo_reaches_16_and_snaps_to_the_middle();
	void a_jump_while_playing_lands_exactly_its_step_on();
	void the_control_moved_is_told_from_the_noise();
	void a_controller_learned_by_holding_moves_the_deck();
	void the_decks_keys_play_the_deck_they_name();
	void an_idle_window_runs_no_timer_and_draws_nothing();
	void an_engine_with_nothing_to_sound_holds_its_output();
	void a_key_typed_into_the_search_is_the_searchs();
	void the_arrows_wind_every_deck_that_plays();
	void the_arrows_wind_a_set_unfolded_on_the_decks();
	void the_arrows_wind_back_into_the_tune_before();
	void the_arrows_wind_a_windows_set_across_its_tracks();
	void a_deck_key_chosen_is_written_and_one_left_is_not();
	void a_deck_key_the_build_moves_reaches_who_left_it();
	void a_key_pressed_while_learning_is_bound_to_the_control();
	void a_nested_track_is_brought_to_the_level_its_deck_would_give();
	void a_set_rung_out_plays_again_when_sought_back();
	void a_sets_render_plays_a_units_chain();
	void a_click_on_the_position_bar_goes_there();
	void a_player_closed_by_the_window_system_stops();
	void a_level_moved_by_hand_ends_the_mute();
	void the_heard_clock_starts_afresh_after_a_restart();
	void a_state_goes_on_at_its_tempo();
	void a_file_dropped_on_a_tile_keeps_nothing_of_its_track();
	void a_long_playlist_is_read_whole();
	void what_is_written_beside_at_once_from_many_threads_is_all_kept();
	void down_from_the_search_goes_into_the_list();
	void stems_kept_beside_the_tunes_are_no_folder_or_tune_of_the_library();
	void a_tune_played_at_its_end_plays_from_the_start();
	void a_train_started_in_its_crossing_goes_on_to_the_next();
	void a_loop_of_two_plays_a_tune_twice();
	void a_player_in_a_tile_beats_with_the_track_it_sounds();
	void a_follower_reads_the_track_a_players_deck_sounds();
	void the_followers_keep_to_their_deck_as_another_comes_level();
	void a_browse_knob_and_load_buttons_fill_the_decks();
	void an_encoder_about_64_steps_both_ways();
	void a_mixxx_mappings_plain_bindings_move_the_decks();
	void a_mappings_lights_show_the_deck_playing();
	void a_bindings_file_says_what_a_mapping_cannot();
	void a_surfaces_mixer_and_deck_buttons_reach_snurra();
	void the_headphones_hear_the_room_by_the_cue_mix();
	void a_dj_box_surface_is_asked_for_its_positions();
	void each_player_takes_the_bindings_named_for_it();
	void a_controllers_pad_plays_a_sound_while_held();
	void each_deck_has_its_side_of_the_crossfader();
	void a_traktor_s4s_faders_and_jogs_move_the_decks();
	void the_crossfaders_curve_is_chosen_and_kept();
	void the_tempos_range_is_chosen_and_kept();
	void the_channel_knob_plays_the_colour_chosen();
	void the_decks_sit_as_the_person_arranged_them();
	void a_listener_hears_the_deck_its_plug_is_in();
	void one_output_split_is_the_mix_on_one_side_and_the_headphones_on_the_other();
	void a_list_chosen_from_by_a_finger_says_so();
	void a_button_held_for_its_menu_is_not_clicked();
	void a_phones_deck_shows_its_key_before_the_tempo_moved();
	void an_empty_list_says_what_fills_it();
	void a_deck_loaded_again_leaves_qts_own_connections();
	void a_listener_hears_one_track_of_a_decks_player();
	void the_decks_waveforms_scroll_stacked_above_them();
	void the_waveforms_layout_is_kept_as_chosen();
	void a_deck_is_scratched_on_its_waveform();
	void a_jog_wheel_scratches_and_nudges();
	void a_ports_bytes_are_read_as_messages();
	void what_a_phones_deck_shows_can_be_learned();
	void the_decks_render_the_player_unfolded_on_them();
	void the_decks_show_and_edit_the_players_automation();
	void a_render_is_what_the_main_output_plays();
	void a_render_has_the_stems_off_and_the_followers_on();
	void the_decks_render_is_what_they_play();
	void an_echo_rings_on_as_its_deck_takes_another_track();
	void a_player_taken_mid_crossfade_goes_on_crossing();
	void decks_folded_mid_crossfade_do_not_jump_up();
	void a_player_unfolded_while_it_plays_stays_as_loud();
	void a_mappings_mixer_and_transport_reach_the_decks();
	void a_phones_decks_fit_and_show_a_section_at_a_time();
	void a_phones_four_decks_show_a_section_at_a_time_each_for_a_finger();
	void a_sections_name_is_in_the_readers_language();
	void a_compact_decks_tools_stand_whole_in_their_row();
	void four_decks_fit_a_900_high_screen_in_snurras_layout();
	void a_phones_browser_scrolls_under_a_finger_and_stays();
	void nothing_on_a_phone_opens_a_window_of_its_own();
	void a_dialog_over_a_phones_view_is_closed_by_its_button_and_by_back();
	void a_screen_reader_opens_a_folder_on_a_phone();
	void a_screen_reader_names_every_control();
	void a_screen_reader_hears_values_in_words();
	void the_keyboard_reaches_every_control_and_shows_where_it_is();
	void the_words_and_marks_read_on_a_light_and_a_dark_desktop();
	void nothing_is_cut_with_letters_half_again_as_large_data();
	void nothing_is_cut_with_letters_half_again_as_large();
	void every_control_on_a_phone_is_whole_and_within_reach_data();
	void every_control_on_a_phone_is_whole_and_within_reach();
	void a_phones_list_goes_by_name_and_has_no_playlists();
	void a_browser_closes_while_a_folder_of_photos_is_read();
	void the_list_says_how_far_it_is_read();
	void the_list_stays_where_it_is_as_a_tune_is_loaded_data();
	void the_list_stays_where_it_is_as_it_is_filled_data();
	void the_list_stays_where_it_is_as_it_is_filled();
	void the_list_stays_where_it_is_as_a_tune_is_loaded();
	void a_phones_browser_opens_every_folder_by_a_finger_data();
	void a_hosts_list_told_again_touches_only_what_changed();
	void a_decks_eq_mends_a_tunes_balance();
	void a_phones_browser_opens_every_folder_by_a_finger();
	void a_second_tap_heard_late_closes_no_folder();
	void a_decks_numbers_are_shown_whole_or_not_at_all();
	void two_fingers_play_two_things_at_once();
	void a_recording_is_what_was_sent_out();
	void a_recording_survives_what_cuts_it_off();
	void a_windows_record_button_records_it();
	void a_crossfade_by_hand_ends_the_track_it_faded_out();
	void a_track_heard_is_marked_played_in_the_browser();
	void a_file_opened_from_elsewhere_waits_beside_one_playing();
	void decks_closed_while_a_waveform_is_read();
	void a_list_plays_and_mixes_itself();
	void a_list_goes_round_again_and_is_shuffled_if_asked();
	void a_tune_playing_is_the_first_of_the_list();
	void tunes_are_added_to_auto_djs_list_as_it_plays();
	void a_tune_is_loaded_on_the_deck_its_menu_names();
	void the_faders_have_their_throw_before_the_list_grows();
	void a_finger_held_on_a_label_asks_for_its_menu();
	void a_toggle_on_is_drawn_so();
	void a_tune_cued_is_put_in_tempo_once_its_beats_are_found();
	void back_closes_what_is_open_and_then_is_not_taken();
	void a_tap_heard_late_is_no_hold();
	void the_decks_take_a_layout_from_a_designer_file();
	void a_filter_is_turned_on_the_strip_or_a_controller();
	void hot_cues_are_set_gone_to_and_kept();
	void a_hot_cue_set_in_a_loop_saves_the_loop();
	void a_deck_shows_its_tracks_stems_and_a_controller_turns_one_off();
	void a_decks_waveform_opens_into_its_stems();
	void a_lane_drops_the_peaks_of_the_track_before();
	void a_deck_playing_a_track_has_its_stems_once_it_is_separated();
	void a_track_is_separated_on_its_load_when_asked();
	void the_browser_marks_what_mixes_with_the_deck_heard();
	void a_track_loaded_twice_is_an_instant_double();
	void the_browser_previews_a_tune_in_the_headphones();
	void the_bass_follower_plays_the_chords_roots_under_a_deck();
	void the_screen_shows_the_line_sung_by_the_deck_heard_most();
	void the_screen_shows_the_film_of_the_deck_heard_most();
	void four_decks_films_keep_their_pace();
	void the_screen_mixes_the_films_as_they_are_heard();
	void lyrics_are_made_from_the_vocals_whisper_hears();
	void the_bass_followers_panel_and_controller_set_it();
	void the_rack_holds_as_many_followers_as_are_added();
	void a_fill_is_played_by_every_follower_that_is_on();
	void followers_play_by_the_tracks_parts();
	void a_deck_goes_by_a_moving_beat();
	void a_button_is_lit_while_something_in_it_goes();
	void the_line_sung_is_shown_over_the_decks();
	void the_rack_is_a_row_or_a_stack_and_folds();
	void the_racks_overview_shows_every_follower_on_the_bars_to_come();
	void a_followers_knobs_say_their_values_and_reset();
	void a_followers_words_read_on_a_light_and_a_dark_desktop();
	void the_racks_overview_is_drawn_again_when_a_follower_is_turned_on();
	void a_knobs_caption_reads_on_its_face_and_fits_it();
	void an_effects_knobs_say_their_values_and_reset();
	void an_effect_turned_off_is_released_as_chosen();
	void an_effects_chain_is_two_more_under_its_switch_and_mix();
	void an_effects_chain_is_kept_across_a_start_only_where_set();
	void the_touch_pads_eighths_show_on_a_dark_desktop();
	void the_browsers_fields_are_the_persons();
	void a_mix_opens_into_its_tracks_in_the_browser();
	void auto_dj_takes_one_track_out_of_a_mix();
	void a_set_saved_opens_as_it_was();
	void a_file_that_is_no_set_is_said_and_changes_nothing();
	void a_deck_plays_on_into_the_next_tune_with_no_gap_data();
	void a_deck_plays_on_into_the_next_tune_with_no_gap();
	void a_recording_cut_in_two_is_whole_off_its_own_tempo();
	void a_mixs_track_plays_on_into_the_next_of_the_mix();
	void a_mixs_tracks_are_marked_on_the_waveforms();
	void the_beat_lights_show_a_grid_that_is_wrong();
	void the_set_is_rated_as_it_plays();
	void a_decks_cues_are_found_and_named_until_a_hand_takes_them();
	void a_letter_typed_over_ten_thousand_tunes_is_quick();
	void a_tune_tagged_under_a_search_is_looked_at_alone();
	void the_browser_sees_what_comes_and_goes();
	void the_browser_says_which_is_a_film();
	void the_followers_levels_pull_out_beside_the_mixer();
	void dynamics_takes_a_follower_down_with_the_music();
	void the_bass_follower_hears_the_chords_in_their_stem();
	void a_players_window_has_the_bass_follower_too();
	void the_drum_follower_plays_under_a_deck_and_its_panel_sets_it();
	void the_drum_followers_kicks_land_on_the_decks_beats();
	void the_chord_follower_plays_a_decks_chords_and_its_panel_sets_it();
	void a_phase_meter_shows_a_deck_against_the_one_heard();
	void the_master_shapes_all_that_goes_out();
	void the_master_section_opens_and_closes();
	void a_players_pads_opened_and_closed_leave_it_as_it_was();
	void names_are_shown_as_chosen_everywhere_at_once();
	void a_tiles_eq_is_shown_as_chosen();
	void the_players_master_opens_from_its_bar();
	void a_narrow_players_bar_keeps_its_title_readable();
	void a_font_sized_in_pixels_is_scaled_too();
	void the_waveforms_draw_cheaply_and_zoom_out_to_the_set();
	void a_waveforms_look_is_chosen_and_kept();
	void a_deck_standing_still_shows_the_peaks_that_come();
	void the_lanes_mark_cues_and_loops_as_traktors_do();
	void the_lanes_grid_stands_over_the_track_only();
	void the_grid_is_edited_by_hand_on_its_lane();
	void the_grid_edits_buttons_are_a_fingers_on_a_phone();
	void a_grid_edited_on_a_lane_is_kept_for_the_file();
	void the_lanes_colour_a_tracks_parts_and_say_them();
	void a_decks_effects_are_on_its_panel();
	void a_decks_drums_and_parts_are_on_its_panel();
	void a_touch_pad_plays_its_effect_where_it_is_touched();
	void a_drum_pad_is_given_a_file_on_every_deck();
	void a_deck_outlives_the_tile_that_reads_it();
	void the_players_waveform_is_fine_and_cheap_maximized();
	void a_decks_head_shows_its_tempo_key_and_time_left();
	void a_decks_head_warns_of_the_end_and_says_if_its_key_mixes();
	void a_decks_long_title_is_cut_with_an_ellipsis();
	void every_layouts_deck_shows_its_numbers_whole();
	void a_decks_time_shows_played_or_left_as_chosen();
	void a_decks_head_counts_the_beat_in_its_phrase_and_to_what_comes();
	void a_decks_head_counts_the_bars_of_the_part_playing_and_to_the_next();
	void every_head_says_which_deck_leads_the_sync_and_it_locks();
	void a_decks_head_shows_its_tempo_range_and_key_lock();
	void the_mixer_strips_are_each_decks_own();
	void a_strips_spectrum_behind_its_eq_shows_the_eq_and_can_be_off();
	void no_control_shows_twice_on_the_decks();
	void a_deck_has_its_tempo_fader_at_its_edge();
	void a_tempo_change_keeps_the_pitch_by_default();
	void the_knob_and_the_fader_move_by_the_hand_not_the_press();
	void a_listener_plugs_into_a_windows_tile();
	void the_decks_show_the_player_they_play();
	void a_window_follows_the_player_on_the_decks();
	void the_decks_take_the_lanes_strips_of_the_player_they_play();
	void a_player_unfolds_across_the_decks();
	void a_fader_ridden_is_written_into_the_track();
	void a_deck_started_by_hand_is_where_its_track_comes_in();
	void a_folder_chosen_while_another_lists_shows_only_its_own();
	void the_dj_player_loads_two_decks_and_crosses_them();
	void a_file_that_is_no_tune_dropped_on_a_deck_is_refused();
	void a_set_dropped_on_a_playing_deck_opens_as_loaded();
	void a_link_dropped_on_a_playlist_is_refused();
	void a_file_dropped_on_a_deck_or_playlist_is_copied_not_moved();
	void a_file_dropped_on_a_player_window_is_copied_not_moved();
	void a_tile_dragged_to_decks_off_the_wire_is_refused();
	void a_tiles_drag_refused_over_the_decks_leaves_it_where_it_was();
	void the_cue_is_set_paused_and_returned_to_playing();
	void the_eq_line_draws_its_slopes_and_splits();
	void decks_share_a_phones_width();
	void a_beat_found_once_is_kept_and_shown();
	void what_a_deck_finds_is_shown_in_the_list_at_once();
	void the_library_finds_tempos_only_when_asked();
	void what_is_in_sight_fills_in_at_a_glance_and_then_for_good();
	void the_library_shows_each_tunes_key();
	void the_library_shows_how_catchy_and_a_deck_jumps_to_its_hook();
	void the_library_shows_each_tunes_energy_and_a_smart_playlist_keeps_by_it();
	void a_badge_pressed_refuses_what_was_scanned_and_takes_it_back();
	void a_tile_says_its_beat_and_key_as_heard();
	void a_tile_says_the_key_of_the_part_it_plays();
	void a_tile_says_the_year_and_genre_of_the_part_it_plays();
	void a_lane_moves_with_the_pointer_as_it_is_dragged();
	void a_fade_handle_fades_a_lane_and_crosses_the_one_under_it();
	void a_crossfade_takes_the_nearest_lane_and_moves_with_its_own();
	void a_track_pulled_out_leaves_the_panel_and_starts_at_its_start();
	void a_lane_put_in_plays_in_time_with_the_one_it_comes_in_on();
	void a_window_dragged_over_a_player_is_shown_where_it_will_land();
	void at_the_screens_left_edge_the_strips_leave_the_lanes_where_they_are();
	void a_track_let_go_outside_a_window_comes_in_at_the_time_it_is_over();
	void a_file_dragged_over_a_player_is_shown_where_it_will_land();
	void a_lanes_strip_mutes_solos_and_levels_it();
	void a_lanes_strip_is_a_fingers_size_where_there_is_one();
	void the_rulers_snap_button_is_a_fingers_size_where_there_is_one();
	void the_set_clock_says_bars_and_beats_too();
	void snapping_is_a_choice_kept_and_shift_does_the_other();
	void the_snaps_grid_is_chosen_and_kept_as_a_choice();
	void a_range_is_drawn_on_the_ruler_and_looped();
	void a_track_is_split_at_the_playhead_and_trimmed_by_its_handles();
	void markers_are_put_named_moved_and_kept_with_the_set();
	void lanes_are_sized_folded_and_scrolled_past_a_screen();
	void lanes_heights_and_folds_are_kept_with_the_set();
	void the_size_grip_leaves_the_bottom_lanes_end_trim_handle();
	void markers_go_with_their_tracks_between_windows();
	void a_crossfades_other_half_has_a_handle_of_its_own();
	void a_lanes_eq_and_filter_are_drawn_along_it_and_undone();
	void a_lanes_automation_is_kept_with_the_set();
	void a_lanes_automation_is_drawn_by_a_finger();
	void a_lanes_strip_and_colour_are_drawn_kept_and_undone();
	void a_lanes_points_snap_and_a_pencil_draws_through_many();
	void a_lanes_strip_has_a_meter_and_a_pan();
	void a_zoomed_set_has_an_overview_that_brings_the_view();
	void the_timeline_zooms_about_the_pointer_and_scrolls();
	void a_lanes_move_a_fade_and_a_lane_change_undo_and_redo();
	void a_zoomed_timeline_ends_where_its_tracks_do();
	void undo_leaves_the_strips_and_forgets_across_tracks_come();
	void the_strips_column_gives_back_what_it_took();
	void the_panel_is_the_windows_width_under_the_strips();
	void the_rulers_numbers_run_through_no_mark();
	void a_waveforms_name_and_note_leave_its_fade_handles_in_sight();
	void the_eq_knobs_stand_by_their_name();
	void the_windows_menu_undoes_and_redoes();
	void a_zoomed_view_follows_the_playhead();
	void a_press_on_the_ruler_seeks_there();
	void a_lane_its_strip_silences_is_drawn_dimmed();
	void a_lane_let_go_while_zoomed_leaves_the_window_as_wide();
	void a_long_title_ends_in_an_ellipsis_the_whole_in_its_tooltip();
	void a_beat_loop_plays_its_bars_again_seamlessly();
	void a_loops_length_knob_turns_it_down_to_a_32nd_as_it_plays();
	void a_controller_plays_the_touch_pad_across_up_and_by_its_touch();
	void a_drum_pad_samples_the_last_beat_a_deck_played();
	void slip_plays_on_from_where_the_track_got_to();
	void a_timed_seek_is_reported_where_it_is_heard();
	void key_sync_moves_a_tile_into_the_leaders_key();
	void a_cue_sheet_beside_a_file_is_its_tracklist();
	void a_player_plays_a_hosts_bytes_and_says_when_empty();
	void a_player_says_what_it_cannot_play();
	void a_player_says_where_each_tile_is_and_that_it_ended();
	void a_player_deleted_at_once_never_calls_the_bytes_again();
	void a_player_holds_and_lets_go_a_tile();
	void a_player_sends_a_tile_to_a_place();
	void a_player_says_when_a_tile_plays_or_stops();
	void a_compact_player_plays_with_a_button_of_its_own();
};

inline snurra_tile_state playing(const QString &name) {
	snurra_tile_state state;
	state.source = name;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	return state;
}

inline QWidget *waveform_of(snurra_tile *tile) {
	for (QWidget *child : tile->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Waveform")) return child;
	return nullptr;
}

/* A finger along a way across `on` (defined below). */
inline void finger_along(QWidget *on, const QList<QPoint> &way, int still_ms = 20);

inline snurra_tile_state placed(const QString &name, int row, int column) {
	snurra_tile_state state;
	state.source = name;
	state.duration_us = 4000000;
	state.controls = false;
	state.row = row;
	state.column = column;
	return state;
}

/* Whether a window's bar offers a part: on the bar, or in its "more"
 * where the bar folded it (fit_bar). */
inline bool bar_offers(snurra_node &node, const QString &name) {
	QToolButton *part = node.findChild<QToolButton *>(name);
	if (part && part->isVisible()) return true;
	QToolButton *more = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-more"));
	if (!more || !more->isVisible()) return false;
	bool offered = false;
	QTimer::singleShot(200, [&offered, name] {
		if (QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
			for (QAction *action : menu->actions()) offered = offered || action->objectName() == name;
			menu->close();
		}
	});
	more->click();
	return offered;
}

/* Paused, a tile's position after a jump; the window's transport moves it. */
inline qint64 jumped(snurra_tile *tile, int direction, bool large) {
	tile->jump(direction, large);
	QTest::qWait(100);
	return tile->state().position_us;
}

/* A kick every beat at `bpm`, the first at `first` seconds, 20 seconds. */
inline QString kick_file(QTemporaryDir &dir, const QString &name, double bpm, double first) {
	const QString path = dir.filePath(name);
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return QString();
	const double period = 60.0 * 48000 / bpm;
	file.write(make_wav_of(48000 * 20, [period, first](int i) {
		const double since = double(i) - first * 48000;
		if (since < 0) return 0;
		const double t = std::fmod(since, period) / 48000;
		return int(20000 * std::sin(2 * M_PI * 55 * t) * std::exp(-t / 0.09));
	}));
	return path;
}

/* The strips of a window's lanes, top to bottom. */
inline QList<QWidget *> lane_strips(QWidget *node) {
	QList<QWidget *> strips;
	for (QWidget *one : node->findChildren<QWidget *>(QStringLiteral("snurra-lane-strip"), Qt::FindDirectChildrenOnly))
		if (one->isVisible()) strips << one;
	std::sort(strips.begin(), strips.end(), [](QWidget *a, QWidget *b) { return a->y() < b->y(); });
	return strips;
}

/*
 * Laid out for a mouse while it stands, whatever the machine has: a touch
 * screen -- or tap()'s, which QTest registers for the rest of the run --
 * makes qtkit_finger() true, and a lane's strips a finger's, wider and
 * without their meter. After the phone's tests the set clock's, the
 * meter's and the strips column's failed in the whole class and passed
 * alone (the NAS, 2026-12-25).
 */
struct as_for_a_mouse {
	as_for_a_mouse() { qtkit_set_finger(0); }
	~as_for_a_mouse() { qtkit_set_finger(-1); }
	as_for_a_mouse(const as_for_a_mouse &) = delete;
	as_for_a_mouse &operator=(const as_for_a_mouse &) = delete;
};

/*
 * A finger along `way` on `on`, as a screen sends it to the window: put
 * down on the first point, moved through the others a step each 20 ms,
 * still `still_ms` at the last and lifted there. Qt makes a mouse of it,
 * which qtkit tells from a mouse's own.
 */
inline void finger_along(QWidget *on, const QList<QPoint> &way, int still_ms) {
	static QPointingDevice *finger = QTest::createTouchDevice();
	QWindow *window = on->window()->windowHandle();
	/* Mapped once, before the press: a layout done between two points
	 * moved `on` in its window, and the finger jumped 6 px the wrong way
	 * (qtkit's reading, 2026-12-27). A real finger follows no layout. */
	QList<QPoint> there;
	for (const QPoint &at : way) there << on->mapTo(on->window(), at);
	QTest::touchEvent(window, finger).press(0, there.first());
	QTest::qWait(20);
	for (qsizetype i = 1; i < there.size(); ++i) {
		QTest::touchEvent(window, finger).move(0, there.at(i));
		QTest::qWait(20);
	}
	QTest::qWait(still_ms);
	QTest::touchEvent(window, finger).release(0, there.last());
	QCoreApplication::processEvents();
}

/* From `from`, `steps` of `by` each. */
inline QList<QPoint> drawn(QPoint from, const QPoint &by, int steps) {
	QList<QPoint> way{ from };
	for (int step = 0; step < steps; ++step) way << (from += by);
	return way;
}

#ifdef CONFIG_SNURRA_DJ
/* Two decks, each with a minute of a tune, its sound opened. */
inline void two_decks_loaded(snurra_dj &dj, const QTemporaryDir &dir) {
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(60 * 48000));
	}
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.load(1, media));
	for (const char *name : { "snurra-deck-a", "snurra-deck-b" }) {
		snurra_tile *tile = dj.findChild<QWidget *>(QLatin1String(name))->findChild<snurra_tile *>();
		QVERIFY(tile);
		QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->opened(), 5000);
	}
}
#endif

#ifdef CONFIG_SNURRA_DJ
inline snurra_tile *deck_tile(snurra_dj &dj, int deck) {
	QWidget *place = dj.findChild<QWidget *>(deck == 0 ? QStringLiteral("snurra-deck-a") : QStringLiteral("snurra-deck-b"));
	return place ? place->findChild<snurra_tile *>() : nullptr;
}
#endif

/* A key pressed, held (as many presses again as `repeats`, the
 * keyboard's own) and let go, where `widget` has the focus. */
inline void hold_key(QWidget *widget, Qt::Key key, Qt::KeyboardModifiers modifiers, int repeats) {
	QKeyEvent press(QEvent::KeyPress, key, modifiers);
	QApplication::sendEvent(widget, &press);
	for (int i = 0; i < repeats; ++i) {
		QKeyEvent up(QEvent::KeyRelease, key, modifiers, QString(), true);
		QApplication::sendEvent(widget, &up);
		QKeyEvent again(QEvent::KeyPress, key, modifiers, QString(), true);
		QApplication::sendEvent(widget, &again);
	}
	QKeyEvent release(QEvent::KeyRelease, key, modifiers);
	QApplication::sendEvent(widget, &release);
}

/* What runs and what is drawn while it watches: repeating timers by
 * their interval and parent, paints by the widget's class and name. */
class idle_watch : public QObject {
public:
	QStringList timers, paints;
	idle_watch() { qApp->installEventFilter(this); }
	~idle_watch() override { qApp->removeEventFilter(this); }
	static QString name_of(const QObject *one) {
		if (!one) return QStringLiteral("nothing");
		return QString::fromLatin1(one->metaObject()->className()) + (one->objectName().isEmpty() ? QString() : QLatin1Char('#') + one->objectName());
	}
	bool eventFilter(QObject *watched, QEvent *event) override {
		if (event->type() == QEvent::Timer) {
			const QTimer *timer = qobject_cast<QTimer *>(watched);
			if (timer && !timer->isSingleShot()) timers << QStringLiteral("%1 ms under %2").arg(timer->interval()).arg(name_of(timer->parent()));
		} else if (event->type() == QEvent::Paint && watched->isWidgetType()) {
			paints << name_of(watched);
		}
		return false;
	}
	static QString said(const QStringList &all) {
		QStringList some = all;
		some.removeDuplicates();
		return QStringLiteral("%1 in all: %2").arg(all.size()).arg(some.mid(0, 12).join(QStringLiteral("; ")));
	}
};

inline int noise_at(int64_t frame);

inline void write_wav(const QString &path, const std::vector<int> &samples);

/* Recordings into `dir` while it lives: the setting, taken back. */
struct recording_into {
	explicit recording_into(const QString &dir) { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("record/folder"), dir); }
	~recording_into() { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("record/folder")); }
};

/* A track of `seconds` with a grid of `bpm` cached for it, beats from 0. */
inline QString made_with_grid(const QTemporaryDir &dir, const QString &name, int seconds, double bpm, int key = -1) {
	const QString path = dir.filePath(name);
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly)) return QString();
	file.write(make_wav_of(seconds * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	file.close();
	snurra_beat_grid grid;
	grid.period = 48000 * 60 / bpm;
	grid.first = 0;
	grid.confidence = 10;
	grid.rate = 48000;
	grid.key = key;
	snurra_cache_beats(path, -1, grid);
	return path;
}

/* Tunes of 12 s for a list, each with its beats kept at `bpm`. */
inline QStringList tunes_for_a_list(const QTemporaryDir &dir, const QList<double> &bpm) {
	QStringList paths;
	for (int i = 0; i < bpm.size(); ++i) {
		paths << dir.filePath(QStringLiteral("%1 tune.wav").arg(i + 1));
		QFile file(paths.last());
		if (file.open(QIODevice::WriteOnly)) file.write(make_wav(48000 * 12));
		file.close();
		snurra_beat_grid grid;
		grid.rate = 48000;
		grid.period = 48000 * 60 / bpm[i];
		grid.first = 0;
		snurra_cache_beats(paths.last(), -1, grid);
	}
	return paths;
}

#ifdef CONFIG_SNURRA_DJ
/* A finger's tap at `at` of `on`, as the screen sends it: a touch to the
 * window, the mouse Qt makes of it, double where the last was near. */
inline void tap(QWidget *on, const QPoint &at, int held_ms = 30) {
	static QPointingDevice *finger = QTest::createTouchDevice();
	QWindow *window = on->window()->windowHandle();
	const QPoint there = on->mapTo(on->window(), at);
	QTest::touchEvent(window, finger).press(0, there);
	QTest::qWait(held_ms);
	QTest::touchEvent(window, finger).release(0, there);
	QCoreApplication::processEvents();
}
#endif

#ifdef CONFIG_SNURRA_DJ
/* The phone's deck view with its browser shown, reading `folder`. */
inline snurra_library *phone_browser(snurra_dj &dj, const QString &folder, const QSize &size) {
	dj.set_layout_by_screen(true);
	dj.resize(size);
	dj.show();
	if (!QTest::qWaitForWindowExposed(&dj) || !QTest::qWaitFor([&] { return dj.layout_name().startsWith("phone"); }, 2000)) return nullptr;
	for (QToolButton *one : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>())
		if (one->text() == QLatin1String("music")) one->click();
	dj.set_browser_folder(folder);
	return dj.findChild<snurra_library *>();
}
#endif

/* What an engine playing to capture:`dir` put out, both channels, in
 * order: every period's frames. */
inline std::vector<float> captured(const QString &dir) {
	QFile file(QDir(dir).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
	std::vector<float> out;
	if (!file.open(QIODevice::ReadOnly)) return out;
	const QByteArray all = file.readAll();
	for (qsizetype at = 0; at + 12 <= all.size();) {
		int32_t frames = 0;
		std::memcpy(&frames, all.constData() + at + 8, 4);
		const qsizetype size = 12 + qsizetype(frames) * 8;
		if (at + size > all.size()) break;
		const size_t had = out.size();
		out.resize(had + size_t(2 * frames));
		std::memcpy(out.data() + had, all.constData() + at + 12, size_t(frames) * 8);
		at += size;
	}
	return out;
}

/* The same once as much has sounded as `made` has: played on a machine
 * with other work, the output falls behind the clock. */
inline std::vector<float> captured_as_long_as(const QString &dir, const std::vector<float> &made) {
	auto sounding = [](const std::vector<float> &v) {
		size_t i = 0;
		while (i < v.size() && std::abs(v[i]) < 1e-5f) ++i;
		return v.size() - i;
	};
	const size_t wanted = sounding(made) + 9600;
	std::vector<float> heard = captured(dir);
	for (int waited = 0; sounding(heard) < wanted && waited < 60; ++waited) {
		QTest::qWait(500);
		heard = captured(dir);
	}
	return heard;
}

/* A file's frames, read through. */
inline std::vector<float> frames_of(const QString &path) {
	std::vector<float> out;
	std::unique_ptr<snurra_source> source = snurra_open_source(path, 48000, 0);
	std::vector<float> block(2 * 4096);
	for (int n; source && (n = source->read(block.data(), 4096)) > 0;) out.insert(out.end(), block.begin(), block.begin() + 2 * n);
	return out;
}

/* The first frame heard, and how far `heard` from there is from `made`
 * from its own: the worst sample, and where. */
inline double apart(const std::vector<float> &heard, const std::vector<float> &made, size_t &where) {
	auto first = [](const std::vector<float> &v) {
		size_t i = 0;
		while (i < v.size() && std::abs(v[i]) < 1e-5f) ++i;
		return i / 2 * 2;
	};
	const size_t a = first(heard), b = first(made);
	double worst = 0;
	where = 0;
	if (heard.size() - a < made.size() - b) return 1e9;
	for (size_t i = 0; b + i < made.size(); ++i) {
		const double off = std::abs(double(heard[a + i]) - double(made[b + i]));
		if (off <= worst) continue;
		worst = off;
		where = i / 2;
	}
	return worst;
}

/* Two 6 s files at 120 BPM, their grids kept, no two frames alike. */
inline std::vector<snurra_tile_state> two_with_beats(const QString &dir) {
	std::vector<snurra_tile_state> player(2);
	for (int i = 0; i < 2; ++i) {
		const QString path = QDir(dir).filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return {};
		file.write(make_wav_of(6 * 48000, [i](int at) {
			return int(9000 * std::sin(2 * M_PI * (i ? 311 : 220) * at / 48000.0) + 3000 * std::sin(at * (0.2 + at * 2e-6)) + 2000);
		}));
		file.close();
		snurra_beat_grid grid;
		grid.period = 24000;
		grid.first = i ? 7000 : 1000;
		grid.confidence = 10;
		grid.rate = 48000;
		snurra_cache_beats(path, -1, grid);
		player[size_t(i)].source = path;
		player[size_t(i)].duration_us = 6000000;
		player[size_t(i)].column = i;
	}
	return player;
}

/* The worst sample of `made` against the stretch of `sent` it is, which
 * begins on a period of the output's; 1e9 where it is none of it. */
inline double off_what_was_sent(const std::vector<float> &made, const std::vector<float> &sent) {
	double best = 1e9;
	/* At every frame, not each 480: looked for only at whole periods, a
	 * recording begun within one matches at none. Once on the NAS
	 * (2026-12-21) none matched, 1e9, where here 5 of 5 did at a period;
	 * where it is found is said, to tell the two apart. */
	for (size_t from = 0; !made.empty() && from + made.size() <= sent.size(); from += 2) {
		double worst = 0;
		for (size_t i = 0; i < made.size() && worst < best && worst < 1e-3; ++i)
			worst = std::max(worst, std::abs(double(made[i]) - double(sent[from + i])));
		if (worst < 1e-3 && worst < best) {
			best = worst;
			qInfo("the recording matches what was sent from frame %zu, %s", from / 2, from % (2 * 480) ? "within a period" : "at a period");
		}
	}
	return best;
}

/* As a hand lets a drag go on `on`: come over it first, as Qt delivers a
 * drop only to the widget that took the enter. Whether the drop was taken,
 * and as what. */
inline Qt::DropAction dropped_as(QWidget *on, const QPoint &at, const QMimeData *mime,
                                 Qt::DropActions offered = Qt::CopyAction, Qt::KeyboardModifiers held = {}) {
	QDragEnterEvent enter(at, offered, mime, Qt::LeftButton, held);
	QCoreApplication::sendEvent(on, &enter);
	if (!enter.isAccepted()) return Qt::IgnoreAction;
	QDropEvent drop(QPointF(at), offered, mime, Qt::LeftButton, held);
	QCoreApplication::sendEvent(on, &drop);
	return drop.isAccepted() ? drop.dropAction() : Qt::IgnoreAction;
}

/* What a tooltip shows, its markup taken off: qtkit wraps a long one in
 * rich text so that Qt breaks its lines (qtkit 40b2b82). */
inline QString tip_shown() {
	return QTextDocumentFragment::fromHtml(QToolTip::text()).toPlainText();
}

/*
 * What a screen's test set of how it looks, and only that: the whole
 * "screen" group removed took the suite's screen/make_on_load = false
 * (main.cpp) with it, and every tune loaded in the classes after embed
 * could start lyrics being made.
 */
inline void forget_screens_looks() {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.remove(QStringLiteral("screen/behind"));
	kept.remove(QStringLiteral("screen/words"));
}

/* WCAG's contrast of two colours, 1 to 21. */
inline double contrast_of(const QColor &one, const QColor &other) {
	auto luminance = [](const QColor &c) {
		auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
		return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF());
	};
	const double a = luminance(one), b = luminance(other);
	return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

/* The colour in `area` of `image` that stands most off `ground`. */
inline QColor most_off(const QImage &image, const QRect &area, const QColor &ground) {
	QColor most = ground;
	for (int y = area.top(); y <= area.bottom(); ++y)
		for (int x = area.left(); x <= area.right(); ++x)
			if (image.rect().contains(x, y) && contrast_of(image.pixelColor(x, y), ground) > contrast_of(most, ground)) most = image.pixelColor(x, y);
	return most;
}

#ifdef CONFIG_SNURRA_DJ
/* Noise, the same for a frame each time it is asked: a frame lost, heard
 * twice or put a frame off shows in the first sample compared. */
inline int noise_at(int64_t frame) {
	uint32_t x = uint32_t(frame) * 2654435761u + 12345u;
	x ^= x >> 15;
	x *= 2246822519u;
	x ^= x >> 13;
	return int(x % 12000u) - 6000;
}
#endif

#ifdef CONFIG_SNURRA_DJ
/* Where `heard` (stereo) and `expected` (the left channel, as 16 bits) part,
 * once heard has begun: the first 20 ms, the fade in, left out. -1 where
 * they never do; -2 where it was never heard. */
inline int64_t parts_at(const std::vector<float> &heard, const std::vector<int> &expected) {
	const int64_t frames = int64_t(heard.size() / 2), lead = 960;
	auto same = [&](int64_t at, int64_t i) { return std::abs(heard[size_t(2 * (at + i))] * 32768.0f - float(expected[size_t(i)])) < 0.51f; };
	for (int64_t at = -lead; at + lead + 200 < frames; ++at) {
		if (at < 0) continue;
		bool found = true;
		for (int64_t i = lead; found && i < lead + 200; ++i) found = same(at, i);
		if (!found) continue;
		for (int64_t i = lead; i < int64_t(expected.size()); ++i)
			if (at + i >= frames || !same(at, i)) return i;
		return -1;
	}
	return -2;
}
#endif

inline void write_wav(const QString &path, const std::vector<int> &samples) {
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(int(samples.size()), [&](int i) { return samples[size_t(i)]; }));
}

/*
 * What a screen reader hears of `top`: every control a person can use in
 * it -- shown and enabled, and a button, a slider, a list, a field, one
 * taking the keyboard's focus, or a widget of snurra's own drawing that
 * answers the pointer -- with the name Qt's accessibility hands Orca and
 * TalkBack. Those it would read as nothing are listed, with where they
 * are.
 */
inline QStringList unnamed_controls(QWidget *top) {
	QStringList found;
	QList<QWidget *> all = top->findChildren<QWidget *>();
	all.prepend(top);
	for (QWidget *one : all) {
		if (!one->isVisible() || !one->isEnabled() || one->window() != top->window() || one->size().isEmpty()) continue;
		if (qobject_cast<QScrollBar *>(one) || qobject_cast<QSizeGrip *>(one) || qobject_cast<QMenu *>(one)) continue;
		/* The parts of a list, a field or a list to choose from are read
		 * as it is; a list's viewport is the list. */
		QWidget *up = one->parentWidget();
		if (up && (qobject_cast<QComboBox *>(up) || qobject_cast<QAbstractSpinBox *>(up))) continue;
		if (QAbstractScrollArea *area = up ? qobject_cast<QAbstractScrollArea *>(up) : nullptr; area && area->viewport() == one) continue;
		if (qobject_cast<QHeaderView *>(up)) continue;
		const bool stock = qobject_cast<QAbstractButton *>(one) || qobject_cast<QAbstractSlider *>(one) || qobject_cast<QComboBox *>(one) || qobject_cast<QLineEdit *>(one)
		                   || qobject_cast<QAbstractSpinBox *>(one) || qobject_cast<QAbstractItemView *>(one);
		const bool focus = one->focusPolicy() & Qt::TabFocus;
		/* Drawn by snurra and answering a hand: its class is its own, or
		 * it shows a pointer of its own, or follows the pointer. */
		bool leaf = true;
		for (QWidget *child : one->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
			if (child->isVisible()) leaf = false;
		const QString kind = QString::fromLatin1(one->metaObject()->className());
		const bool drawn = leaf && !qobject_cast<QLabel *>(one) && !qobject_cast<QFrame *>(one)
		                   && (!kind.startsWith(QLatin1Char('Q')) || one->testAttribute(Qt::WA_SetCursor) || one->hasMouseTracking());
		if (!stock && !focus && !drawn) continue;
		QAccessibleInterface *heard = QAccessible::queryAccessibleInterface(one);
		/* Qt kept one whose widget is gone (seen in a long run of the tests): a
		 * reader has none for it. */
		if (heard && !heard->isValid()) {
			qWarning("an accessible interface with no widget for a %s", one->metaObject()->className());
			heard = nullptr;
		}
		const QString name = heard ? heard->text(QAccessible::Name).trimmed() : QString();
		/* A knob's or a fader's value in words -- "-3.0 dB", "75 %" --
		 * not a bare step of its range. */
		const QString value = heard ? heard->text(QAccessible::Value) : QString();
		static const QRegularExpression bare(QStringLiteral("^[-+]?[0-9.]*$"));
		const bool said = !qobject_cast<QAbstractSlider *>(one) || !bare.match(value).hasMatch();
		if (qEnvironmentVariableIsSet("SNURRA_HEARD"))
			qInfo("heard: %s \"%s\" %s", one->metaObject()->className(), qPrintable(name), qPrintable(value));
		/* A list to choose from is named for what it chooses: Qt names
		 * one on Linux and Android by what is chosen in it, "1" or
		 * "Echo", whatever its own name. */
		const bool named = !qobject_cast<QComboBox *>(one) || (!one->accessibleName().isEmpty() && name == one->accessibleName());
		if (!name.isEmpty() && said && named) continue;
		QStringList path;
		for (QWidget *at = one; at && at != top; at = at->parentWidget())
			path.prepend(at->objectName().isEmpty() ? QString::fromLatin1(at->metaObject()->className()) : at->objectName());
		found << path.join(QLatin1Char('/')) + (name.isEmpty() ? QString() : !named ? QStringLiteral(" (named only by its choice \"%1\")").arg(name) : QStringLiteral(" (\"%1\" says only %2)").arg(name, value));
	}
	found.removeDuplicates();
	return found;
}

/*
 * Where Tab goes in `top`, from its first stop: the widgets, in order,
 * until it comes back round to the first or `most` presses have gone by.
 * Each stop is drawn with the focus and again with it elsewhere, and one
 * that looks the same both ways is listed in `unseen`.
 */
inline QList<QWidget *> tab_round(QWidget *top, QStringList &unseen, bool &round, int most = 400) {
	QList<QWidget *> stops;
	round = false;
	top->activateWindow();
	if (!QTest::qWaitForWindowActive(top)) return stops;
	if (!top->focusWidget()) QTest::keyClick(top, Qt::Key_Tab);
	for (int press = 0; press < most; ++press) {
		QWidget *at = QApplication::focusWidget();
		if (!at) break;
		/* Back at a stop it had: round. */
		if (stops.contains(at)) {
			round = true;
			break;
		}
		stops << at;
		const QImage focused = at->grab().toImage();
		QTest::keyClick(at, Qt::Key_Tab);
		QWidget *now = QApplication::focusWidget();
		if (now == at) break;   /* Tab kept there */
		if (at->isVisible() && at->grab().toImage() == focused) {
			QAccessibleInterface *heard = QAccessible::queryAccessibleInterface(at);
			/* Qt kept one whose widget is gone (seen in a long run of the tests): a
			 * reader has none for it. */
			if (heard && !heard->isValid()) {
				qWarning("an accessible interface with no widget for a %s", at->metaObject()->className());
				heard = nullptr;
			}
			unseen << QStringLiteral("%1 \"%2\"").arg(QString::fromLatin1(at->metaObject()->className()), heard ? heard->text(QAccessible::Name) : QString());
		}
	}
	unseen.removeDuplicates();
	return stops;
}

/* Every control in `top` a keyboard should reach, shown and enabled:
 * what takes the focus, and every button, knob, fader, list and field
 * whether it takes it or not. */
inline QList<QWidget *> tab_reachable(QWidget *top) {
	QList<QWidget *> all;
	for (QWidget *one : top->findChildren<QWidget *>()) {
		if (!one->isVisible() || !one->isEnabled() || one->window() != top->window() || one->focusProxy() || qobject_cast<QScrollBar *>(one)) continue;
		if (one->parentWidget() && (qobject_cast<QComboBox *>(one->parentWidget()) || qobject_cast<QAbstractSpinBox *>(one->parentWidget()))) continue;
		/* A list's header sorts from the list's own menu, which the
		 * keyboard opens; of buttons that exclude each other Tab goes to
		 * the one chosen, the arrows to the rest, as Qt has them. */
		if (qobject_cast<QHeaderView *>(one)) continue;
		if (QAbstractButton *button = qobject_cast<QAbstractButton *>(one);
		    button && !button->isChecked() && ((button->group() && button->group()->exclusive()) || button->autoExclusive()))
			continue;
		const bool control = qobject_cast<QAbstractButton *>(one) || qobject_cast<QAbstractSlider *>(one) || qobject_cast<QComboBox *>(one) || qobject_cast<QLineEdit *>(one)
		                     || qobject_cast<QAbstractSpinBox *>(one) || qobject_cast<QAbstractItemView *>(one);
		if (control || (one->focusPolicy() & Qt::TabFocus)) all << one;
	}
	return all;
}

inline QString heard_as(QWidget *one) {
	QAccessibleInterface *heard = QAccessible::queryAccessibleInterface(one);
	/* Qt kept one whose widget is gone (seen in a long run of the tests): a
	 * reader has none for it. */
	if (heard && !heard->isValid()) {
		qWarning("an accessible interface with no widget for a %s", one->metaObject()->className());
		heard = nullptr;
	}
	const QString name = heard ? heard->text(QAccessible::Name) : QString();
	return QStringLiteral("%1 \"%2\"").arg(QString::fromLatin1(one->metaObject()->className()), name);
}

/* The words in `top` that do not fit where they are shown: a label's, a
 * button's, a list to choose from's -- each listed with its width and
 * the width its words ask. */
inline QStringList cut_words(QWidget *top, int *looked = nullptr) {
	QStringList found;
	if (looked) *looked = 0;
	for (QWidget *one : top->findChildren<QWidget *>()) {
		if (!one->isVisible() || one->window() != top->window() || one->size().isEmpty()) continue;
		if (one->parentWidget() && (qobject_cast<QComboBox *>(one->parentWidget()) || qobject_cast<QAbstractSpinBox *>(one->parentWidget()))) continue;
		/* Only what is in sight: a part scrolled away is not cut. */
		if (one->visibleRegion().isEmpty()) continue;
		QAccessibleInterface *heard = QAccessible::queryAccessibleInterface(one);
		/* Qt kept one whose widget is gone (seen in a long run of the tests): a
		 * reader has none for it. */
		if (heard && !heard->isValid()) {
			qWarning("an accessible interface with no widget for a %s", one->metaObject()->className());
			heard = nullptr;
		}
		const QString name = QStringLiteral("%1 \"%2\"").arg(QString::fromLatin1(one->metaObject()->className()), heard ? heard->text(QAccessible::Name) : QString());
		if (const QLabel *label = qobject_cast<QLabel *>(one)) {
			if (label->text().isEmpty() || label->wordWrap() || label->textFormat() == Qt::RichText || label->sizePolicy().horizontalPolicy() == QSizePolicy::Ignored) continue;
			if (looked) ++*looked;
			/* What it asks of its own width: an elided label asks less. */
			const int needs = label->fontMetrics().horizontalAdvance(label->text()) + 2 * label->margin() + label->contentsMargins().left() + label->contentsMargins().right();
			if (needs > label->width() + 1) found << QStringLiteral("%1 %2 wide of %3").arg(name).arg(label->width()).arg(needs);
			if (label->fontMetrics().height() > label->height() + 1) found << QStringLiteral("%1 %2 high of %3").arg(name).arg(label->height()).arg(label->fontMetrics().height());
			continue;
		}
		if (QAbstractButton *button = qobject_cast<QAbstractButton *>(one)) {
			const QToolButton *tool = qobject_cast<QToolButton *>(one);
			if (button->text().isEmpty() || (tool && tool->toolButtonStyle() == Qt::ToolButtonIconOnly && !button->icon().isNull())) continue;
			if (looked) ++*looked;
			const int needs = button->fontMetrics().horizontalAdvance(button->text().remove(QLatin1Char('&')));
			if (needs > button->width()) found << QStringLiteral("%1 %2 wide of %3").arg(name).arg(button->width()).arg(needs);
			if (button->fontMetrics().height() > button->height()) found << QStringLiteral("%1 %2 high of %3").arg(name).arg(button->height()).arg(button->fontMetrics().height());
			continue;
		}
		if (QComboBox *box = qobject_cast<QComboBox *>(one); box && box->fontMetrics().horizontalAdvance(box->currentText()) > box->width() - 8)
			found << QStringLiteral("%1 \"%2\" in %3").arg(name, box->currentText()).arg(box->width());
	}
	found.removeDuplicates();
	return found;
}

#endif
