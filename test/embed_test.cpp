/*
 * A tile in a program of its own (project.md sec 1: BeerSSH's tile,
 * fuzzypickles' player), made the way a consumer makes one --
 * snurra_tile::embedded, an engine of the consumer's, bytes from its
 * transport -- and seen from outside, through the tile's own state: it
 * plays, holds where the bytes stop and goes on when they come, and closing
 * it leaves no deck behind in the engine, whichever goes first.
 */
#include <QSpinBox>
#include <QDialogButtonBox>
#include <QDialog>
#include <QMenu>
#include <QJsonArray>
#include <QJsonObject>
#include <QAccessible>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QInputDialog>
#include <QMessageBox>
#include <QTextDocument>
#include <QToolTip>
#include <QTimer>
#include <QApplication>
#include <QDial>
#include <QMimeData>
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
#include "snurra/store.h"
#include "snurra/engine.h"
#include "snurra/names.h"
#include "snurra/eq_knobs.h"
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
#include "snurra/genre.h"
#include "snurra/year.h"
#include "snurra/beats.h"
#include "snurra/library.h"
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
	void a_folder_opened_again_is_shown_as_kept_and_holds_still();
	void a_genre_given_by_hand_is_kept_beside_and_shown_over_the_files();
	void a_fingers_library_scrolls_rather_than_drags();
	void the_librarys_columns_keep_the_widths_dragged();
	void a_right_click_on_the_librarys_header_drags_no_width();
	void the_librarys_buttons_fold_into_more_as_its_window_narrows();
	void the_librarys_words_are_one_for_each_thing();
	void the_librarys_search_reads_columns_ranges_and_quotes();
	void a_search_kept_as_a_smart_playlist_finds_its_tunes_again();
	void the_library_counts_plays_and_says_when_played_and_added();
	void a_tunes_stars_and_colour_are_kept_beside_it_and_searched_by();
	void a_smart_playlist_started_in_waits_for_its_tunes_tags();
	void the_library_lists_the_tunes_that_mix_with_the_one_chosen();
	void a_file_dropped_on_a_tile_takes_its_place();
	void a_tile_dropped_on_another_trades_places();
	void the_tempo_reaches_16_and_snaps_to_the_middle();
	void a_jump_while_playing_lands_exactly_its_step_on();
	void the_control_moved_is_told_from_the_noise();
	void a_controller_learned_by_holding_moves_the_deck();
	void the_decks_keys_play_the_deck_they_name();
	void a_key_typed_into_the_search_is_the_searchs();
	void a_deck_key_chosen_is_written_and_one_left_is_not();
	void a_deck_key_the_build_moves_reaches_who_left_it();
	void a_key_pressed_while_learning_is_bound_to_the_control();
	void a_nested_track_is_brought_to_the_level_its_deck_would_give();
	void a_set_rung_out_plays_again_when_sought_back();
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
	void a_listener_hears_one_track_of_a_decks_player();
	void the_decks_waveforms_scroll_stacked_above_them();
	void the_waveforms_layout_is_kept_as_chosen();
	void a_deck_is_scratched_on_its_waveform();
	void a_jog_wheel_scratches_and_nudges();
	void a_ports_bytes_are_read_as_messages();
	void what_a_phones_deck_shows_can_be_learned();
	void the_decks_render_the_player_unfolded_on_them();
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
	void a_phones_browser_opens_every_folder_by_a_finger();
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
	void the_library_finds_tempos_only_when_asked();
	void what_is_in_sight_fills_in_at_a_glance_and_then_for_good();
	void the_library_shows_each_tunes_key();
	void the_library_shows_how_catchy_and_a_deck_jumps_to_its_hook();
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
	void the_set_clock_says_bars_and_beats_too();
	void snapping_is_a_choice_kept_and_shift_does_the_other();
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
};

static snurra_tile_state playing(const QString &name) {
	snurra_tile_state state;
	state.source = name;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	return state;
}

void embed_test::initTestCase() {
	qputenv("SNURRA_OUTPUT", "null");   /* paced by the clock, no device */
}

/*
 * No button left held for the next test. QTest's mouseDClick on a widget
 * sends a press's double-click and never its release, so Qt takes the
 * left button as held from then on -- QGuiApplication::mouseButtons()
 * says so -- until the next press and release. A screen reader's choice
 * is told from a press by no button being held, so after any test ending
 * in a double-click, a_screen_reader_opens_a_folder_on_a_phone read its
 * taps as a finger's and opened nothing (2026-12-24).
 */
void embed_test::cleanup() {
	const Qt::MouseButtons held = QGuiApplication::mouseButtons();
	if (held == Qt::NoButton) return;
	struct catcher : QWidget {
		void mouseReleaseEvent(QMouseEvent *event) override { event->accept(); }
	} away;
	for (const Qt::MouseButton button : { Qt::LeftButton, Qt::RightButton, Qt::MiddleButton, Qt::BackButton, Qt::ForwardButton })
		if (held & button) QTest::mouseRelease(&away, button);
	qInfo("buttons %#x left held by the test, let go", unsigned(held));
}

void embed_test::an_embedded_tile_plays_its_bytes_and_holds_where_they_stop() {
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 4));
	bytes->arrive(0, bytes->size() / 4);   /* about the first second */
	snurra_engine engine;
	std::unique_ptr<snurra_tile> tile(snurra_tile::embedded(engine, playing(QStringLiteral("song.wav")), bytes));

	/* It plays, then holds: the position stops short of the bytes' end. */
	qint64 last = -1;
	qint64 held = -1;
	for (int i = 0; i < 60 && held < 0; ++i) {
		QTest::qWait(100);
		const qint64 now = tile->state().position_now();
		if (now > 0 && now == last) held = now;
		last = now;
	}
	QVERIFY2(held > 500000 && held < 1100000,
	         qPrintable(QStringLiteral("held at %1 us, not where a quarter of the bytes ends").arg(held)));

	/* The rest comes, and it goes on from there. */
	bytes->arrive(0, bytes->size());
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_now() > held + 500000, 5000);
}

void embed_test::a_closed_embedded_tile_retires_its_deck() {
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 2));
	bytes->arrive(0, bytes->size());
	snurra_engine engine;
	snurra_tile *tile = snurra_tile::embedded(engine, playing(QStringLiteral("song.wav")), bytes);
	QTest::qWait(200);
	QVERIFY(!engine.busy());
	QSignalSpy idle(&engine, &snurra_engine::idle);
	delete tile;
	QVERIFY2(engine.busy(), "closing the tile retired nothing");
	QVERIFY2(idle.wait(2000), "the deck was never deleted");
	QVERIFY(!engine.busy());
}

void embed_test::an_engine_gone_first_leaves_the_tile_safe_to_close() {
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000));
	bytes->arrive(0, bytes->size());
	auto engine = std::make_unique<snurra_engine>();
	snurra_tile *tile = snurra_tile::embedded(*engine, playing(QStringLiteral("song.wav")), bytes);
	QTest::qWait(100);
	engine.reset();   /* deletes its decks; the tile must not call it */
	delete tile;
}

/*
 * Step 5 (project.md sec 3b): with the envelope control on, a press on the
 * waveform adds a point where it was pressed, a drag moves it, and a drag
 * out of the waveform takes it away; off, a press seeks as before.
 */
void embed_test::an_envelope_is_drawn_on_the_waveform() {
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 4));
	bytes->arrive(0, bytes->size());
	snurra_engine engine;
	snurra_tile_state state = playing(QStringLiteral("song.wav"));
	state.playing = false;
	std::unique_ptr<snurra_tile> tile(snurra_tile::embedded(engine, state, bytes));
	tile->resize(400, 200);
	tile->show();
	QVERIFY(QTest::qWaitForWindowExposed(tile.get()));
	QTRY_COMPARE_WITH_TIMEOUT(tile->state().duration_us, qint64(4000000), 3000);
	QWidget *waveform = tile->findChild<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
	for (QWidget *child : tile->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Waveform")) waveform = child;
	QToolButton *shape = tile->findChild<QToolButton *>(QStringLiteral("snurra-envelope"));
	QVERIFY(waveform && shape);

	/* Off: a press seeks, and makes no point. */
	QTest::mouseClick(waveform, Qt::LeftButton, {}, QPoint(waveform->width() / 2, waveform->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->state().position_us - 2000000) < 50000, 2000);
	QVERIFY(tile->envelope().isEmpty());

	/* On: a press at a quarter across and a quarter up is a point there. */
	shape->setChecked(true);
	const int w = waveform->width();
	const int h = waveform->height();
	const QPoint at(w / 4, (h - 1) * 3 / 4);
	QTest::mouseClick(waveform, Qt::LeftButton, {}, at);
	QCOMPARE(tile->envelope().size(), 1);
	QVERIFY2(qAbs(tile->envelope().at(0).first - 1000000) < 4000000 / w + 1, "the point is not a quarter across");
	QVERIFY2(qAbs(tile->envelope().at(0).second - 0.25f) < 2.0f / h, "the point is not a quarter up");

	/* Dragged down to the bottom: the same point, at silence. */
	QTest::mousePress(waveform, Qt::LeftButton, {}, at);
	QMouseEvent move(QEvent::MouseMove, QPointF(w / 4, h - 1), waveform->mapToGlobal(QPointF(w / 4, h - 1)),
	                 Qt::NoButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(waveform, &move);
	QTest::mouseRelease(waveform, Qt::LeftButton, {}, QPoint(w / 4, h - 1));
	QCOMPARE(tile->envelope().size(), 1);
	QCOMPARE(tile->envelope().at(0).second, 0.0f);

	/* Dragged out of the waveform, far below: gone. */
	QTest::mousePress(waveform, Qt::LeftButton, {}, QPoint(w / 4, h - 1));
	QMouseEvent out(QEvent::MouseMove, QPointF(w / 4, h + 200), waveform->mapToGlobal(QPointF(w / 4, h + 200)),
	                Qt::NoButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(waveform, &out);
	QTest::mouseRelease(waveform, Qt::LeftButton, {}, QPoint(w / 4, h + 200));
	QVERIFY(tile->envelope().isEmpty());
}

void embed_test::a_handover_carries_the_envelope() {
	snurra_tile_state state = playing(QStringLiteral("song.wav"));
	state.envelope = { { 0, 1.0f }, { 1500000, 0.25f } };
	QByteArray bytes;
	{
		QDataStream out(&bytes, QIODevice::WriteOnly);
		out << state;
	}
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.envelope, state.envelope);
	QCOMPARE(back.source, state.source);
}

static QWidget *waveform_of(snurra_tile *tile) {
	for (QWidget *child : tile->findChildren<QWidget *>())
		if (child->accessibleName() == QLatin1String("Waveform")) return child;
	return nullptr;
}

static snurra_tile_state placed(const QString &name, int row, int column) {
	snurra_tile_state state;
	state.source = name;
	state.duration_us = 4000000;
	state.controls = false;
	state.row = row;
	state.column = column;
	return state;
}

/*
 * The drawers (project.md sec 3b): A and B side by side, C below. A's
 * controls drawer opened, every waveform keeps its height, A's and B's
 * stay on one line, the drawer sits right under A at A's width, and C --
 * and the window -- move down by just the drawer. Closed, all as before.
 */
/*
 * One bar for the window (the holder, 2026-11-21): the tiles' own title
 * rows are hidden, each named on its waveform instead; the bar names the
 * tile last touched, its controls' handle pulls the controls out and in,
 * and its close takes every tile. A click on a waveform seeks when let
 * go -- a press alone does not, being maybe the start of a drag.
 */
/*
 * A tile dragged by its waveform to the bottom of another of its window
 * (the holder, 2026-11-21: "placed above or below in separate tracks,
 * the preview should show what is going to happen before the drop"):
 * while held, a faint copy of it shows where the new lane would be, and
 * nothing has moved yet; let go, it is a lane of its own below, coming in
 * when it came in before.
 */
void embed_test::a_tile_dragged_below_another_is_a_lane_of_its_own() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTest::qWait(100);
	QCOMPARE(b->row(), 0);
	QVERIFY(b->column() > a->column());
	const qint64 came_in = b->state().lane_start_us;
	QWidget *wave = waveform_of(b);
	auto move_to = [&](QWidget *over, QPoint at) {
		const QPoint global = over->mapToGlobal(at);
		QMouseEvent moved(QEvent::MouseMove, wave->mapFromGlobal(global), global, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(wave, &moved);
	};
	QTest::mousePress(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2, wave->height() / 2));
	move_to(wave, QPoint(wave->width() / 2 + 20, wave->height() / 2));
	move_to(a, QPoint(a->width() / 2, a->height() - 3));
	move_to(a, QPoint(a->width() / 2, a->height() - 2));
	QWidget *ghost = node.findChild<QWidget *>(QStringLiteral("snurra-ghost"));
	QVERIFY2(ghost && ghost->isVisible(), "no preview while held");
	QVERIFY(ghost->geometry().center().y() > a->geometry().bottom() - a->height() / 2);
	QCOMPARE(b->row(), 0);   /* held: nothing moved yet */
	const QPoint let_go = a->mapToGlobal(QPoint(a->width() / 2, a->height() - 2));
	QTest::mouseRelease(wave, Qt::LeftButton, Qt::NoModifier, wave->mapFromGlobal(let_go));
	QVERIFY(!ghost->isVisible());
	QCOMPARE(a->row(), 0);
	QCOMPARE(b->row(), 1);
	QCOMPARE(b->column(), 0);
	/* It comes in where it did: after a, as the train had it. */
	QVERIFY2(b->state().lane_start_us > came_in, qPrintable(QString::number(b->state().lane_start_us)));
	QVERIFY(b->state().lane_start_us >= 2000000);
}

/*
 * A click on the position bar goes there, as a player's seek bar does,
 * not a second on and back again at the next tick.
 */
void embed_test::a_click_on_the_position_bar_goes_there() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("twenty.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 20));
	}
	snurra_node node;
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = false;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(tile->state().duration_us, qint64(20000000), 5000);
	QSlider *position = nullptr;
	for (QSlider *slider : node.findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Position")) position = slider;
	QVERIFY(position && position->isVisible());
	QTest::mouseClick(position, Qt::LeftButton, Qt::NoModifier, QPoint(position->width() * 3 / 4, position->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(tile->state().position_us > 12000000, 2000);
	QTest::qWait(300);   /* and stays there over the next ticks */
	QVERIFY2(tile->state().position_us > 12000000 && tile->state().position_us < 18000000, qPrintable(QString::number(tile->state().position_us)));
	/* The wheel on it goes where it moves the bar, and stays there. */
	const qint64 before_wheel = tile->state().position_us;
	{
		const QPoint at(position->width() / 2, position->height() / 2);
		QWheelEvent wheel(QPointF(at), QPointF(position->mapToGlobal(at)), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier,
		                  Qt::NoScrollPhase, false);
		QCoreApplication::sendEvent(position, &wheel);
	}
	QTest::qWait(300);
	QVERIFY2(tile->state().position_us != before_wheel, "the wheel moved the bar and nothing was sought");
	/* Played, dragged to 6 s and held there a while before letting go: it
	 * plays on from there, not back to 6 s again as it is let go. */
	tile->request_playing(true);
	QTRY_VERIFY(tile->playing());
	const int y = position->height() / 2;
	QTest::mousePress(position, Qt::LeftButton, Qt::NoModifier, QPoint(position->width() / 5, y));
	QTest::mouseMove(position, QPoint(position->width() * 3 / 10, y));
	QTest::qWait(900);
	QTest::mouseRelease(position, Qt::LeftButton, Qt::NoModifier, QPoint(position->width() * 3 / 10, y));
	QTest::qWait(100);
	QVERIFY2(tile->state().position_now() > 6500000, qPrintable(QString::number(tile->state().position_now())));
}

/*
 * The player closed by the window system -- its close button, Alt+F4 --
 * while the library keeps the process: its tiles go, as with the bar's
 * close, not hidden and playing on with nothing to stop them.
 */
void embed_test::a_player_closed_by_the_window_system_stops() {
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.playing = true;
	node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QCOMPARE(node.tile_count(), 1);
	QVERIFY(node.close());
	QCOMPARE(node.tile_count(), 0);
	QVERIFY(!node.isVisible());
}

/*
 * mplayer's m: muted, then the level moved by hand to 40, m mutes again
 * -- it does not go back to the 70 it stood at before.
 */
void embed_test::a_level_moved_by_hand_ends_the_mute() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QSlider *level = nullptr;
	for (QSlider *slider : node.findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Level")) level = slider;
	QVERIFY(level);
	tile->set_level(70);
	tile->toggle_mute();
	QCOMPARE(tile->state().level, 0);
	level->setValue(40);   /* as dragged */
	QCOMPARE(tile->state().level, 40);
	tile->toggle_mute();
	QCOMPARE(tile->state().level, 0);
	tile->toggle_mute();
	QCOMPARE(tile->state().level, 40);
}

/*
 * A tile's state carried on from its sample goes at its tempo: a second
 * later at 1.5 it is a second and a half on in its track, as the deck is.
 */
void embed_test::a_state_goes_on_at_its_tempo() {
	snurra_tile_state state;
	state.playing = true;
	state.duration_us = 60000000;
	state.position_us = 1000000;
	state.sampled_at_us = 50000000;
	state.tempo = 1.5f;
	QCOMPARE(state.position_now(51000000), qint64(2500000));
	state.tempo = 1;
	QCOMPARE(state.position_now(51000000), qint64(2000000));
	state.playing = false;
	QCOMPARE(state.position_now(51000000), qint64(1000000));
}

/*
 * The output's clock (output.h): after an underrun's restart it reads
 * the device afresh. Readings of the old regime, all a few ms late, are
 * not in the median of the new one: exact readings after the restart
 * are taken as they are, not moved by what was before it.
 */
void embed_test::the_heard_clock_starts_afresh_after_a_restart() {
	snurra_heard_clock clock;
	const int frames = 512, rate = 48000;
	const double period = double(frames) * 1e6 / rate;
	for (int i = 0; i < 20; ++i) clock.next(int64_t(1000000 + i * period + (i ? 3000 : 0)), frames, rate);
	clock.restart();
	for (int i = 0; i < 12; ++i) {
		const int64_t exact = int64_t(std::llround(5000000 + i * period));
		const int64_t heard = clock.next(exact, frames, rate);
		QVERIFY2(std::abs(heard - exact) <= 1, qPrintable(QStringLiteral("reading %1 after the restart: %2 us off").arg(i).arg(heard - exact)));
	}
}

/*
 * A file dropped on a tile takes its place with its own track, nothing of
 * the last one's: not the film's sound file it came with, its chapters,
 * or the part of it played -- else the new picture played the old sound.
 */
void embed_test::a_file_dropped_on_a_tile_keeps_nothing_of_its_track() {
	QTemporaryDir dir;
	const QString fresh = dir.filePath(QStringLiteral("fresh.wav"));
	{
		QFile file(fresh);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("film"), 0, 0);
	state.sound = QStringLiteral("film-sound");
	state.chapters << qMakePair(qint64(1000000), QStringLiteral("one"));
	state.from_us = 1000000;
	state.to_us = 3000000;
	state.level = 60;
	snurra_tile *old = node.add_tile(state);
	node.resize(400, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(fresh) });
	const QPoint at = old->mapTo(&node, old->rect().center());
	QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &enter);
	QDropEvent drop(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &drop);
	QVERIFY(drop.isAccepted());
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 1, 2000);
	snurra_tile *taken = nullptr;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().source == fresh) taken = tile;
	QVERIFY(taken);
	QCOMPARE(taken->state().level, 60);
	QVERIFY2(taken->state().sound.isEmpty(), qPrintable(taken->state().sound));
	QVERIFY(taken->state().chapters.isEmpty());
	QCOMPARE(taken->state().from_us, qint64(0));
	QCOMPARE(taken->state().to_us, qint64(-1));
}

/*
 * A playlist of 15,000 tunes with long paths, 1.6 MB: read whole, where
 * the first megabyte was all, and a change to it wrote that back.
 */
void embed_test::a_long_playlist_is_read_whole() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("long.m3u"));
	QStringList written;
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		for (int i = 0; i < 15000; ++i) {
			written << dir.filePath(QStringLiteral("a folder with a long name/and another inside it/tune number %1.flac").arg(i, 5, 10, QLatin1Char('0')));
			file.write(written.last().toUtf8() + '\n');
		}
		QVERIFY(file.size() > (1 << 20));
	}
	const QStringList read = snurra_playlist(path, 100000);
	QCOMPARE(read.size(), written.size());
	QCOMPARE(read.last(), written.last());
}

/*
 * Genres given beside the tunes of one folder from four threads at once,
 * each writing at once as the library does: every one is kept. Two
 * writes laid over the same file as it was had lost one of them.
 */
void embed_test::what_is_written_beside_at_once_from_many_threads_is_all_kept() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	auto clean = qScopeGuard([beside] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
	});
	QTemporaryDir dir;
	auto tune = [&](int i) { return dir.filePath(QStringLiteral("tune %1.wav").arg(i)); };
	for (int i = 0; i < 200; ++i) {
		QFile file(tune(i));
		QVERIFY(file.open(QIODevice::WriteOnly));
	}
	std::vector<std::thread> threads;
	for (int t = 0; t < 4; ++t)
		threads.emplace_back([&, t] {
			for (int i = t; i < 200; i += 4) {
				snurra_put_genre_beside(tune(i), QStringLiteral("genre %1").arg(i));
				snurra_write_beside_now();
			}
		});
	for (std::thread &one : threads) one.join();
	snurra_write_beside_now();
	int kept = 0;
	for (int i = 0; i < 200; ++i) kept += snurra_read_genre_beside(tune(i)) == QStringLiteral("genre %1").arg(i);
	QCOMPARE(kept, 200);
}

/*
 * The library opens with the search in hand; Down goes from it into the
 * list, the first tune chosen, and Down again the next, which Enter
 * plays -- as a file manager's search does. The arrows did nothing there.
 */
void embed_test::down_from_the_search_goes_into_the_list() {
	QTemporaryDir dir;
	for (const char *name : { "a.wav", "b.wav", "c.wav" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY(!library.loading() && library.shown().size() == 3);
	QLineEdit *search = library.findChild<QLineEdit *>();
	QVERIFY(search);
	search->setFocus();
	QTest::keyClick(search, Qt::Key_Down);
	QTreeView *list = qobject_cast<QTreeView *>(library.list());
	QVERIFY(list && library.focusWidget() == list);   /* the window's focus, active or not */
	QCOMPARE(list->currentIndex().row(), 0);
	QTest::keyClick(list, Qt::Key_Down);
	QSignalSpy played(&library, &snurra_library::play_requested);
	QTest::keyClick(list, Qt::Key_Return);
	QCOMPARE(played.size(), 1);
	QCOMPARE(played.first().first().toString(), library.shown().value(1));
}

/*
 * Stems kept beside the tunes (separate.h), in a hidden folder of theirs:
 * not a folder of music in the library's tree, and their .stem.mka files
 * no tunes in its list -- they are the tune's, opened with it.
 */
void embed_test::stems_kept_beside_the_tunes_are_no_folder_or_tune_of_the_library() {
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("b")));
	const QString stems = snurra_separation::beside_file(dir.filePath(QStringLiteral("a.wav")));
	QVERIFY(QDir().mkpath(QFileInfo(stems).path()));
	for (const QString &name : { dir.filePath(QStringLiteral("a.wav")), dir.filePath(QStringLiteral("b/c.wav")), stems }) {
		QFile file(name);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	QVERIFY(stems.contains(QLatin1String("/.snurra-stems/")));
	const QStringList tunes{ dir.filePath(QStringLiteral("a.wav")), dir.filePath(QStringLiteral("b/c.wav")) };
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && !library.scanning() && library.shown().size() >= 2, 5000);
	QStringList seen = library.shown();
	seen.sort();
	QCOMPARE(seen, tunes);
	/* The tree: b and a.wav, no third. */
	library.set_view(snurra_library::tree_view);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning() && model->rowCount(view->rootIndex()) >= 2, 5000);
	QCOMPARE(model->rowCount(view->rootIndex()), 2);
	for (int row = 0; row < 2; ++row) QVERIFY(!model->index(row, 0, view->rootIndex()).data().toString().contains(QLatin1String("snurra")));
	seen = library.shown();
	seen.sort();
	QCOMPARE(seen, tunes);
}

/*
 * A tune played to its end and played again starts from its beginning, as
 * Winamp's play after the end does. Driven on a hidden screen, space at
 * the end did nothing: the time at the end still found the tune.
 */
void embed_test::a_tune_played_at_its_end_plays_from_the_start() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("short.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->ended(), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(!tile->playing(), 2000);
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->playing(), 2000);
	QTest::qWait(200);
	QVERIFY2(tile->playing() && tile->state().position_now() < 600000, qPrintable(QStringLiteral("%1 at %2 us").arg(tile->playing() ? "playing" : "stopped").arg(tile->state().position_now())));
}

/*
 * Two files given, a train, started a little before the first one's end
 * -- inside the crossing to the next, as -ss into its last bars is: the
 * next comes in and plays on. Its moment gone, it never came, and the
 * window stopped at the first one's end.
 */
void embed_test::a_train_started_in_its_crossing_goes_on_to_the_next() {
	QTemporaryDir dir;
	QStringList paths;
	for (const char *name : { "first.wav", "second.wav" }) {
		paths << dir.filePath(QLatin1String(name));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 3));
	}
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile *first = nullptr, *second = nullptr;
	for (int column = 0; column < 2; ++column) {
		snurra_tile_state state;
		state.source = paths[column];
		state.duration_us = 3000000;
		state.column = column;
		state.controls = column == 0;
		/* As main.cpp gives -ss: the head's own position, played. */
		if (column == 0) {
			state.position_us = 2800000;   /* 0.2 s before its end: in any crossing */
			state.playing = true;
			state.sampled_at_us = snurra_clock_us();
		}
		(column == 0 ? first : second) = node.add_tile(state);
	}
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(second->playing(), 2000);
	QTest::qWait(600);
	QVERIFY2(second->playing() && second->state().position_now() > 300000,
	         qPrintable(QStringLiteral("the second %1 at %2 us").arg(second->playing() ? "playing" : "stopped").arg(second->state().position_now())));
}

/*
 * mplayer's -loop 2: a tune played twice, then left at its end. Driven
 * on a hidden screen, a three-second file played once and stood there.
 */
void embed_test::a_loop_of_two_plays_a_tune_twice() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("short.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 180000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	/* Its ends counted, not a moment of the second play caught: under
	 * load the event loop was away for longer than the 0.7 s it was
	 * looked for in, 2 to 9 runs in 60 (dirigent snurra/41). */
	QElapsedTimer clock;
	clock.start();
	QList<qint64> ends;
	connect(tile, &snurra_tile::ended, this, [&ends, &clock] { ends.append(clock.elapsed()); });
	node.set_loop(2);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	/* Played again from its start, to its end: a second second of sound,
	 * not an end at once. */
	QTRY_COMPARE_WITH_TIMEOUT(ends.size(), 2, 12000);
	QVERIFY2(ends.at(1) - ends.at(0) >= 900, qPrintable(QStringLiteral("the second play ended %1 ms after the first").arg(ends.at(1) - ends.at(0))));
	QTest::qWait(300);
	QCOMPARE(ends.size(), 2);   /* and no third */
	QVERIFY(!tile->playing());
}

/*
 * The beats and bars along the top (the holder, 2026-11-21): under the
 * bar, over the lanes, on the lanes' own scale -- a 4 s track at 120 BPM
 * is two bars, so its bars lie half its width apart, the first where it
 * begins.
 */
void embed_test::a_ruler_marks_the_bars_on_the_lanes_scale() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;   /* 120 BPM */
	grid.first = 0;
	a->set_beats(grid);
	node.resize(600, node.height());
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QWidget *bar = node.findChild<QWidget *>(QStringLiteral("snurra-bar"));
	QVERIFY(ruler && ruler->isVisible() && bar);
	QVERIFY(ruler->geometry().top() > bar->geometry().top());
	QVERIFY(ruler->geometry().bottom() < a->geometry().top());
	ruler->repaint();
	const QVariantList bars = ruler->property("bars").toList();
	QVERIFY2(bars.size() >= 2, qPrintable(QString::number(bars.size())));
	const double left = a->x() - ruler->x();
	QVERIFY2(std::abs(bars[0].toDouble() - left) < 1.5, qPrintable(QStringLiteral("%1 against %2").arg(bars[0].toDouble()).arg(left)));
	const double apart = bars[1].toDouble() - bars[0].toDouble();
	QVERIFY2(std::abs(apart - a->width() / 2.0) < 2, qPrintable(QStringLiteral("%1 apart, tile %2 wide").arg(apart).arg(a->width())));
}

/*
 * A track taken out of a window by its menu (2026-11-21): its own title
 * row's close went with the row, so a right-click on a tile offers to
 * remove it -- that one, the rest left playing on.
 */
void embed_test::a_tracks_menu_removes_it_from_its_window() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const QPointer<snurra_tile> kept = a;
	const QPointer<snurra_tile> gone = b;
	QTimer::singleShot(200, [] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		for (QAction *action : menu->actions())
			if (action->objectName() == QLatin1String("snurra-remove")) action->trigger();
		menu->close();
	});
	const QPoint at = b->geometry().center();
	QContextMenuEvent asked(QContextMenuEvent::Mouse, at, node.mapToGlobal(at));
	QCoreApplication::sendEvent(&node, &asked);
	QCOMPARE(node.tile_count(), 1);
	QTRY_VERIFY_WITH_TIMEOUT(!gone, 2000);
	QVERIFY(kept);
}

void embed_test::a_window_has_one_bar_for_its_tiles() {
	QTemporaryDir dir;
	QStringList paths;
	for (const QString &name : { QStringLiteral("a.wav"), QStringLiteral("b.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
		paths << file.fileName();
	}
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(paths[0], 0, 0));
	snurra_tile *b = node.add_tile(placed(paths[1], 0, 1));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *bar = node.findChild<QWidget *>(QStringLiteral("snurra-bar"));
	QVERIFY(bar && bar->isVisible());
	for (snurra_tile *tile : { a, b }) {
		QLabel *handle = tile->findChild<QLabel *>(QStringLiteral("snurra-handle"));
		QVERIFY(handle && !handle->isVisible());
		QVERIFY(bar->geometry().bottom() < tile->geometry().top());
		/* Its own title row gone with what was on it, not left a gap
		 * over the waveform; back while a listener's button is on it. */
		QWidget *row = tile->findChild<QWidget *>(QStringLiteral("snurra-row-bar"));
		QVERIFY(row && row->isHidden());
		tile->set_listen_available(true);
		QVERIFY(!row->isHidden());
		tile->set_listen_available(false);
		QVERIFY(row->isHidden());
	}
	QLabel *said = bar->findChild<QLabel *>(QStringLiteral("snurra-bar-title"));
	QVERIFY(said);
	QVERIFY2(said->text().startsWith(a->title()), qPrintable(said->text()));

	QWidget *wave = waveform_of(b);
	QTRY_VERIFY_WITH_TIMEOUT(b->deck()->length() > 0, 3000);
	const qint64 before = b->state().position_us;
	QTest::mousePress(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2, wave->height() / 2));
	QVERIFY2(said->text().startsWith(b->title()), qPrintable(said->text()));
	QCOMPARE(b->state().position_us, before);   /* pressed: not yet */
	QTest::mouseRelease(wave, Qt::LeftButton, Qt::NoModifier, QPoint(wave->width() / 2, wave->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(b->state().position_us > before + 1000000, 2000);

	QToolButton *controls = bar->findChild<QToolButton *>(QStringLiteral("snurra-bar-controls"));
	QVERIFY(controls);
	const bool out = a->controls() || b->controls();
	QCOMPARE(controls->isChecked(), out);
	controls->click();
	QCOMPARE(a->controls() || b->controls(), !out);
	controls->click();
	QCOMPARE(a->controls() || b->controls(), out);

	QToolButton *close = bar->findChild<QToolButton *>(QStringLiteral("snurra-bar-close"));
	QVERIFY(close);
	close->click();
	QCOMPARE(node.tile_count(), 0);
}

void embed_test::a_drawer_adds_room_and_leaves_every_waveform_as_it_was() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	snurra_tile *c = node.add_tile(placed(QStringLiteral("c"), 1, 0));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTest::qWait(50);
	auto top = [&node](snurra_tile *tile) { return waveform_of(tile)->mapTo(&node, QPoint(0, 0)).y(); };
	const int height = waveform_of(a)->height();
	const int c_top = top(c);
	const int window = node.height();

	a->set_controls(true);
	QTRY_VERIFY_WITH_TIMEOUT(node.height() > window, 2000);
	QWidget *drawer = a->drawer_below();
	QVERIFY(drawer->isVisible());
	for (snurra_tile *tile : { a, b, c }) QCOMPARE(waveform_of(tile)->height(), height);
	QCOMPARE(top(b), top(a));
	/* The window's one panel (2026-11-21): under every lane, as wide as
	 * the lanes, the lanes left where they were -- and, two lanes having
	 * their strips' column, under the strips too, from the window's left
	 * (f03f8d7, the_panel_is_the_windows_width_under_the_strips). */
	QCOMPARE(drawer->geometry().top(), c->geometry().bottom() + 1);
	{
		int left = a->mapTo(&node, QPoint()).x();
		for (QWidget *strip : node.findChildren<QWidget *>(QStringLiteral("snurra-lane-strip"), Qt::FindDirectChildrenOnly))
			if (strip->isVisible()) left = std::min(left, strip->geometry().left());
		const int drawer_left = drawer->mapTo(&node, QPoint()).x();
		QVERIFY2(std::abs(drawer_left - left) <= 2, qPrintable(QStringLiteral("the panel from %1, the lanes and their strips from %2").arg(drawer_left).arg(left)));
	}
	QCOMPARE(drawer->geometry().right(), b->geometry().right());
	QCOMPARE(top(c), c_top);
	QCOMPARE(node.height() - window, drawer->height());
	/* Touched, another tile takes the panel: one, never two. */
	QTest::mouseClick(waveform_of(c), Qt::LeftButton, Qt::NoModifier, QPoint(4, 4));
	QTRY_VERIFY_WITH_TIMEOUT(c->controls(), 2000);
	QVERIFY(!a->controls() && !b->controls());
	QTRY_VERIFY_WITH_TIMEOUT(c->drawer_below()->isVisible() && !drawer->isVisible(), 2000);
	QTRY_COMPARE_WITH_TIMEOUT(c->drawer_below()->geometry().top(), c->geometry().bottom() + 1, 2000);
	c->set_controls(false);
	a->set_controls(true);

	a->set_controls(false);
	QTRY_COMPARE_WITH_TIMEOUT(node.height(), window, 2000);
	QCOMPARE(top(c), c_top);
	for (snurra_tile *tile : { a, b, c }) QCOMPARE(waveform_of(tile)->height(), height);
}

void embed_test::the_look_is_drawers_or_square_as_asked() {
	qputenv("SNURRA_LAYOUT", "drawers");
	{
		snurra_node node;
		QVERIFY(node.drawers_look());
		QVERIFY(node.testAttribute(Qt::WA_TranslucentBackground));
	}
	/* Cut to what it holds (the holder, 2026-11-13: no large square
	 * window): A and B in a train, C a lane below under A alone, A's
	 * controls out -- the window's one panel, under every lane -- so the
	 * corner under B, beside C, is not the window's; the frame between A
	 * and B is, to move the window by. */
	{
		snurra_node node;
		snurra_tile_state a = placed(QStringLiteral("a"), 0, 0);
		a.controls = true;
		snurra_tile *first = node.add_tile(a);
		snurra_tile *second = node.add_tile(placed(QStringLiteral("b"), 0, 1));
		snurra_tile_state c = placed(QStringLiteral("c"), 1, 0);
		c.duration_us = 1000000;   /* short: under A's start alone */
		snurra_tile *third = node.add_tile(c);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QWidget *drawer = first->drawer_below();
		QVERIFY(drawer && drawer->isVisible());
		QTRY_VERIFY_WITH_TIMEOUT(!node.mask().isEmpty(), 2000);
		QTest::qWait(50);
		const QRegion shape = node.mask();
		QVERIFY(shape.contains(first->geometry().center()));
		QVERIFY(shape.contains(second->geometry().center()));
		QVERIFY(shape.contains(drawer->geometry().center()));
		const QPoint between((first->geometry().right() + second->geometry().left()) / 2, first->geometry().center().y());
		QVERIFY2(shape.contains(between), "the frame between the tiles is cut away");
		const QPoint corner(second->geometry().center().x(), third->geometry().center().y());
		QVERIFY2(!shape.contains(corner), "the empty corner under B is still the window's");
	}
	/* Opened taller than its tile (--geometry 900x330): the grip at the
	 * corner of what is shown, not floating apart below it. */
	{
		snurra_node node;
		node.add_tile(placed(QStringLiteral("a"), 0, 0));
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		node.resize(node.width(), node.height() + 200);
		QTest::qWait(100);
		QSizeGrip *grip = node.findChild<QSizeGrip *>();
		QVERIFY(grip && grip->isVisible());
		int lowest = 0;
		for (QWidget *one : node.findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly))
			if (one != grip && one->isVisible() && node.mask().contains(one->geometry().center())) lowest = std::max(lowest, one->geometry().bottom());
		QVERIFY2(node.height() - lowest > 150, qPrintable(QStringLiteral("window %1, lowest %2").arg(node.height()).arg(lowest)));
		QVERIFY2(grip->geometry().bottom() <= lowest + 3, qPrintable(QStringLiteral("grip at %1, lowest %2").arg(grip->geometry().bottom()).arg(lowest)));
	}
	qputenv("SNURRA_LAYOUT", "square");
	{
		snurra_node node;
		QVERIFY(!node.drawers_look());
		QVERIFY(!node.testAttribute(Qt::WA_TranslucentBackground));
	}
	/* Offscreen, nothing can say the window may have a shape: square. */
	qunsetenv("SNURRA_LAYOUT");
	snurra_node node;
	QVERIFY(!node.drawers_look());
}

/* Whether a window's bar offers a part: on the bar, or in its "more"
 * where the bar folded it (fit_bar). */
static bool bar_offers(snurra_node &node, const QString &name) {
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
static qint64 jumped(snurra_tile *tile, int direction, bool large) {
	tile->jump(direction, large);
	QTest::qWait(100);
	return tile->state().position_us;
}

/* The holder's steps (2026-11-12): under ten minutes 10 s and 60 s, from
 * ten minutes 5 % and 20 %, each said on the buttons. */
void embed_test::a_jump_is_the_tracks_step() {
	snurra_node node;
	snurra_tile_state song_state = placed(QStringLiteral("song"), 0, 0);
	song_state.duration_us = 3 * 60 * qint64(1000000);
	snurra_tile *song = node.add_tile(song_state);
	snurra_tile_state long_one = placed(QStringLiteral("film"), 1, 0);
	long_one.duration_us = 20 * 60 * qint64(1000000);
	snurra_tile *film = node.add_tile(long_one);
	QCOMPARE(song->jump_step(false), QStringLiteral("10 s"));
	QCOMPARE(song->jump_step(true), QStringLiteral("60 s"));
	QCOMPARE(film->jump_step(false), QStringLiteral("5 %"));
	QCOMPARE(film->jump_step(true), QStringLiteral("20 %"));
	QCOMPARE(jumped(song, 1, false), qint64(10000000));
	QCOMPARE(jumped(song, 1, true), qint64(70000000));
	QCOMPARE(jumped(song, -1, false), qint64(60000000));
	QCOMPARE(jumped(film, 1, false), qint64(60000000 + 60000000));   /* the group moved it to 60 s; 5 % is a minute */
	/* In a window the controls drawer is the window's to place: look there. */
	QToolButton *forward = song->drawer_below()->findChild<QToolButton *>(QStringLiteral("snurra-forward"));
	QVERIFY(forward);
	QVERIFY(forward->text().contains(QStringLiteral("10 s")));
}

/* A kick at 120 BPM: once its grid is found, the step is bars, and a jump
 * is exactly 16 beats -- 8 s, 384000 frames. */
void embed_test::a_jump_on_a_beat_is_whole_bars() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("kick.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 30, [](int i) {
		const int in_beat = i % 24000;
		const double t = in_beat / 48000.0;
		return int(20000 * std::sin(2 * M_PI * 55 * t) * std::exp(-t / 0.09));
	}));
	file.close();
	snurra_node node;
	snurra_tile_state state = placed(path, 0, 0);
	state.duration_us = 30000000;
	snurra_tile *tile = node.add_tile(state);
	QTRY_VERIFY_WITH_TIMEOUT(tile->beats().valid(), 10000);
	qInfo("found %.3f BPM", tile->beats().bpm());
	QCOMPARE(tile->jump_step(false), QStringLiteral("4 bars"));
	QCOMPARE(tile->jump_step(true), QStringLiteral("16 bars"));
	QVERIFY2(qAbs(tile->beats().bpm() - 120) < 0.01, "not the tempo it was made at");
	const qint64 from = tile->state().position_us;
	const qint64 to = jumped(tile, 1, false);
	const double beats = 16 * tile->beats().period / 48000 * 1e6;
	QVERIFY2(qAbs(double(to - from) - beats) <= 21,
	         qPrintable(QStringLiteral("jumped %1 us, not 16 of its beats, %2").arg(to - from).arg(beats)));
}

/* Two lanes held at one time; the lower nudged forward goes 10 ms ahead
 * of the upper, and a seek of the group keeps it so. */
void embed_test::a_nudge_moves_one_lane_and_stays() {
	snurra_node node;
	snurra_tile_state a = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b = placed(QStringLiteral("b"), 1, 0);
	a.duration_us = b.duration_us = 60000000;
	snurra_tile *upper = node.add_tile(a);
	snurra_tile *lower = node.add_tile(b);
	lower->nudge(1);
	QTest::qWait(100);
	QCOMPARE(lower->state().position_us - upper->state().position_us, qint64(10000));
	upper->jump(1, false);
	QTest::qWait(100);
	QCOMPARE(upper->state().position_us, qint64(10000000));
	QCOMPARE(lower->state().position_us, qint64(10010000));
}

/* A kick every beat at `bpm`, the first at `first` seconds, 20 seconds. */
static QString kick_file(QTemporaryDir &dir, const QString &name, double bpm, double first) {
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

/* Files a file manager drags onto a window (project.md sec 3b): dropped
 * by its right edge or its lower end, each a lane of its own, coming in
 * where the drop is along the timeline and, its beats known, on a beat.
 * Paused, controls in, as a launch's later files. */
void embed_test::files_dropped_on_a_window_join_it() {
	QTemporaryDir dir;
	QStringList paths;
	for (const QString &name : { QStringLiteral("one.wav"), QStringLiteral("two.wav"), QStringLiteral("three.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
		paths << file.fileName();
	}
	snurra_node node;
	node.add_tile(placed(QStringLiteral("first"), 0, 0));
	/* Room for the lanes' strips beside a timeline the preview of a
	 * second-long file does not have to widen: widened under the pointer,
	 * the place it reads moves (by 4 px at 400, the strips in). And off the
	 * screen's left edge, so the strips' column grows the window there,
	 * the right edge -- where the drop is -- staying put. */
	node.resize(560, 200);
	node.move(500, 100);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	auto drop = [&node](const QStringList &files, const QPoint &at) {
		QMimeData mime;
		QList<QUrl> urls;
		for (const QString &file : files) urls << QUrl::fromLocalFile(file);
		mime.setUrls(urls);
		/* As a drag arrives: enter first -- Qt delivers a drop only to the
		 * widget that took the enter. */
		QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &enter);
		if (!enter.isAccepted()) return false;
		QDropEvent event(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &event);
		return event.isAccepted();
	};
	/* By the right edge, two: each a lane of its own, coming in where the
	 * drop is along the timeline -- tunes no longer follow each other
	 * (the holder, 2026-12-12). */
	const QPoint right(node.width() - 2, node.height() / 2);
	const qint64 right_at = qint64(snurra_frames_to_us(node.time_at_x(right.x()), 48000));
	QVERIFY(right_at > 0);
	QVERIFY(drop({ paths[0], paths[1] }, right));
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 3, 2000);
	/* Their own lengths read, a second each, the timeline as it is. */
	auto lengths_known = [&] {
		for (snurra_tile *tile : node.findChildren<snurra_tile *>())
			if (tile->state().source.startsWith(dir.path()) && tile->state().duration_us != 1000000) return false;
		return true;
	};
	QTRY_VERIFY_WITH_TIMEOUT(lengths_known(), 5000);
	QTest::qWait(100);
	/* By the lower end, halfway along: a lane coming in halfway. */
	const QPoint lower(node.width() / 2, node.height() - 2);
	const int64_t lower_frame = node.time_at_x(lower.x());
	QVERIFY(lower_frame > 0 && snurra_frames_to_us(lower_frame, 48000) < right_at);
	/* The first's beats known before, so the one dropped has a beat to
	 * come in on however soon its own are read. */
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().source == QLatin1String("first")) tile->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	QVERIFY(drop({ paths[2] }, lower));
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 4, 2000);
	QMap<QString, snurra_tile *> by_file;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) {
		if (tile->state().source.startsWith(dir.path())) {
			by_file.insert(QFileInfo(tile->state().source).fileName(), tile);
			QVERIFY(!tile->playing());
			QVERIFY(!tile->controls());
			QCOMPARE(tile->column(), 0);
		}
	}
	QCOMPARE(by_file.size(), 3);
	QCOMPARE(by_file.value(QStringLiteral("one.wav"))->row(), 1);
	QCOMPARE(by_file.value(QStringLiteral("two.wav"))->row(), 2);
	QCOMPARE(by_file.value(QStringLiteral("three.wav"))->row(), 3);
	QCOMPARE(by_file.value(QStringLiteral("one.wav"))->lane_start_us(), right_at);
	QCOMPARE(by_file.value(QStringLiteral("two.wav"))->lane_start_us(), right_at);
	snurra_tile *three = by_file.value(QStringLiteral("three.wav"));
	/* Where its preview stood as it was dragged there, which is where the
	 * pointer was over the layout then -- within a pixel's time. */
	const qint64 pixel_us = qint64(snurra_frames_to_us(node.time_at_x(lower.x() + 1) - lower_frame, 48000)) + 1;
	QVERIFY2(std::abs(three->lane_start_us() - qint64(snurra_frames_to_us(lower_frame, 48000))) <= 2 * pixel_us,
	         qPrintable(QStringLiteral("%1, not %2").arg(three->lane_start_us()).arg(snurra_frames_to_us(lower_frame, 48000))));
	/* Its beats known, it comes in on a beat of the lane sounding there:
	 * 120 a minute, a beat every 24000 frames from the first's start. */
	QTest::qWait(500);   /* the files' own reading of their beats, done */
	snurra_tile *first = nullptr;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().source == QLatin1String("first")) first = tile;
	QVERIFY(first);
	first->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	three->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	const int64_t on_beat = std::llround(double(lower_frame) / 24000) * 24000;
	QTRY_COMPARE_WITH_TIMEOUT(three->lane_start_us(), qint64(snurra_frames_to_us(on_beat, 48000)), 3000);
	QVERIFY(std::abs(on_beat - lower_frame) <= 12000);
	/* Titled by what it plays: the first tile's name, and how many more. */
	QCOMPARE(node.windowTitle(), QStringLiteral("first +3"));
}

/*
 * A folder dropped is its tracks (project.md sec 3b): under it, in a
 * folder of its own too, 2.wav, 10.wav and a film, beside a cover, a
 * cue sheet and three playlists (.m3u, .pls and .asx, which
 * shared-mime-info types as audio/). They come as 2, 10, the film, a lane each --
 * counted, not spelled -- and the rest make no tile. A link from a browser stays a
 * URL, after them. A drag still moving never walks the folder.
 */
void embed_test::a_folder_or_a_link_dropped_joins_too() {
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("album/cd")));
	const QStringList names{ QStringLiteral("album/2.wav"), QStringLiteral("album/10.wav"), QStringLiteral("album/cd/film.mkv"),
		                 QStringLiteral("album/cover.jpg"), QStringLiteral("album/album.cue"),
		                 QStringLiteral("album/album.m3u"), QStringLiteral("album/radio.pls"), QStringLiteral("album/list.asx") };
	for (const QString &name : names) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	const QString link = QStringLiteral("http://127.0.0.1:9/radio");
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(dir.filePath(QStringLiteral("album"))), QUrl(link) });
	QCOMPARE(snurra_dropped(&mime),
	         (QStringList{ dir.filePath(names[0]), dir.filePath(names[1]), dir.filePath(names[2]), link }));
	QCOMPARE(snurra_dropped(&mime, 1), (QStringList{ dir.filePath(names[0]), link }));
	QMimeData text;
	text.setText(link + QLatin1Char('\n'));
	QVERIFY2(snurra_drop_offers(&text), "a link dragged as text is refused");
	QCOMPARE(snurra_dropped(&text), QStringList{ link });

	snurra_node node;
	node.add_tile(placed(QStringLiteral("first"), 0, 0));
	node.resize(400, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const QPoint at(node.width() - 2, node.height() / 2);
	QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &enter);
	QVERIFY(enter.isAccepted());
	QDropEvent drop(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &drop);
	QVERIFY(drop.isAccepted());
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 5, 2000);
	/* Each a lane of its own, in the folder's order. */
	QMap<int, QString> lanes;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) lanes.insert(tile->row(), tile->state().source);
	QCOMPARE(lanes.values(), (QStringList{ QStringLiteral("first"), dir.filePath(names[0]), dir.filePath(names[1]),
	                                       dir.filePath(names[2]), link }));
}

/*
 * A lane may start later than the timeline (project.md sec 3b): A and B
 * stacked, 4 s each. B's waveform dragged with Ctrl by half its width
 * moves B's lane to begin at 2 s. Paused, a seek to 1 s holds B at its
 * start and a seek to 3 s holds it 1 s in; played from 0, B waits silent
 * and comes in at 2 s. Then with beats -- A's every 0.5 s from 0, B's
 * first at 0.1 s -- a drag to 1.3 s snaps to 1.4 s, so B's first beat
 * lands on A's at 1.5 s; Shift held, it stays at 1.3 s.
 */
/*
 * Proportional (the holder, 2026-11-18): A of 40 s then B of 20 s in one
 * lane, C of 60 s below. B comes in 5 s before A ends, so A is drawn to
 * 35 s and B from there to 55, C the whole 60 -- one scale. C's lane
 * begun 10 s later is drawn a seventh of the way along a timeline of 70.
 * The window no wider than the screen.
 */
void embed_test::tiles_are_as_wide_as_their_time_on_the_timeline() {
	snurra_node node;
	auto timed = [](const QString &name, int row, int column, qint64 seconds) {
		snurra_tile_state state = placed(name, row, column);
		state.duration_us = seconds * 1000000;
		return state;
	};
	snurra_tile *a = node.add_tile(timed(QStringLiteral("a"), 0, 0, 40));
	snurra_tile *b = node.add_tile(timed(QStringLiteral("b"), 0, 1, 20));
	snurra_tile *c = node.add_tile(timed(QStringLiteral("c"), 1, 0, 60));
	/* Laid out by itself, no wider than the screen. */
	const QScreen *screen = node.screen();
	QVERIFY2(!screen || node.width() <= screen->availableGeometry().width(),
	         qPrintable(QStringLiteral("%1 on a screen of %2").arg(node.width()).arg(screen ? screen->availableGeometry().width() : 0)));
	node.resize(1200, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0 && c->length_frames() > 0, 3000);
	const int spacing = std::max(0, node.layout() ? 6 : 0);
	auto near = [](double got, double want, double within) { return std::abs(got - want) <= within; };
	auto check = [&](double a_to, double b_to, double total, double c_from, double c_to) {
		const double scale = double(c->x() + c->width() - std::min(a->x(), c->x())) / (std::max(c_to, b_to) - std::min(0.0, c_from));
		const double left = std::min(a->x(), c->x());
		return near(a->x() - left, 0, 2 + spacing) && near(a->width(), a_to * scale, 8 + spacing)
		       && near(b->x() - left, a_to * scale, 8 + spacing) && near(b->width(), (b_to - a_to) * scale, 8 + spacing)
		       && near(c->x() - left, c_from * scale, 8 + spacing) && near(c->width(), (c_to - c_from) * scale, 8 + spacing)
		       && total > 0;
	};
	auto said = [&] {
		return QStringLiteral("a %1+%2, b %3+%4, c %5+%6").arg(a->x()).arg(a->width()).arg(b->x()).arg(b->width()).arg(c->x()).arg(c->width());
	};
	QTRY_VERIFY2_WITH_TIMEOUT(check(35, 55, 60, 0, 60), qPrintable(said()), 3000);
	c->set_lane_start_us(10000000);
	QTRY_VERIFY2_WITH_TIMEOUT(check(35, 55, 70, 10, 70), qPrintable(said()), 3000);
}

/*
 * A file from a file manager, dragged over a player, is shown there as the
 * lane it would be, as a window dragged over is: below the lanes, from
 * where it is over, as long as it plays, its name in it; let go, its
 * track is where it was shown. Over a track it would take the place of,
 * that track is outlined and no lane is shown.
 */
/* The strips of a window's lanes, top to bottom. */
static QList<QWidget *> lane_strips(QWidget *node) {
	QList<QWidget *> strips;
	for (QWidget *one : node->findChildren<QWidget *>(QStringLiteral("snurra-lane-strip"), Qt::FindDirectChildrenOnly))
		if (one->isVisible()) strips << one;
	std::sort(strips.begin(), strips.end(), [](QWidget *a, QWidget *b) { return a->y() < b->y(); });
	return strips;
}

/*
 * The panel under the lanes and their strips, the window's width (the
 * evaluation of 2026-12-24): beside the strips' column, a phone's panel
 * lost a third of its width to the empty room under the strips.
 */
void embed_test::the_panel_is_the_windows_width_under_the_strips() {
	snurra_node node;
	snurra_tile_state first = placed(QStringLiteral("a"), 0, 0);
	first.controls = true;
	snurra_tile *a = node.add_tile(first);
	node.add_tile(placed(QStringLiteral("b"), 1, 0));
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QWidget *panel = a->drawer_below();
	QTRY_VERIFY_WITH_TIMEOUT(panel->isVisible(), 2000);
	QWidget *bar = node.findChild<QWidget *>(QStringLiteral("snurra-bar"));
	QVERIFY(bar);
	QTest::qWait(50);
	const QWidget *strip = lane_strips(&node).first();
	const QRect place(panel->mapTo(&node, QPoint()), panel->size());
	QVERIFY2(place.left() <= strip->geometry().left() + 2,
	         qPrintable(QStringLiteral("the panel from %1, the strips from %2").arg(place.left()).arg(strip->geometry().left())));
	QVERIFY2(std::abs(place.right() - bar->geometry().right()) <= 2,
	         qPrintable(QStringLiteral("the panel to %1, the bar to %2").arg(place.right()).arg(bar->geometry().right())));
	QVERIFY(place.top() > strip->geometry().bottom());
}

/*
 * The ruler's numbers (the evaluation of 2026-12-24, Xvfb): a long set's
 * bars a few pixels apart, a number every second bar and a long mark at
 * every bar ran each mark through the number before it ("1|4"), and the
 * last number went under the set's clock. A long mark is now a number's,
 * and none is under another's number or the clock.
 */
void embed_test::the_rulers_numbers_run_through_no_mark() {
	snurra_node node;
	snurra_tile_state long_one = placed(QStringLiteral("a"), 0, 0);
	long_one.duration_us = 240000000;   /* 120 bars at 120 BPM */
	snurra_tile *a = node.add_tile(long_one);
	node.add_tile(placed(QStringLiteral("b"), 1, 0));
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	a->set_beats(grid);
	node.resize(600, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	QTest::qWait(50);
	ruler->repaint();
	const QVariantList labels = ruler->property("labels").toList();
	const QVariantList marks = ruler->property("long_ticks").toList();
	const QString clock = ruler->property("clock").toString();
	QVERIFY2(labels.size() >= 3, qPrintable(QString::number(labels.size())));
	QVERIFY(!clock.isEmpty());
	QVERIFY2(ruler->property("bars").toList().size() > labels.size(), "fewer numbers than bars, at this zoom");
	const int clock_left = ruler->width() - (ruler->fontMetrics().horizontalAdvance(clock) + 8);
	for (const QVariant &one : labels) {
		const QPointF span = one.toPointF();
		QVERIFY2(span.y() <= clock_left, qPrintable(QStringLiteral("a number to %1, under the clock from %2").arg(span.y()).arg(clock_left)));
		for (const QVariant &mark : marks)
			QVERIFY2(mark.toDouble() <= span.x() - 1 || mark.toDouble() >= span.y() + 1,
			         qPrintable(QStringLiteral("a long mark at %1 through the number from %2 to %3").arg(mark.toDouble()).arg(span.x()).arg(span.y())));
	}
}

/*
 * A track's name and a lane's start ("+0:12.0") on the waveform, and the
 * fades' handles over both (the evaluation of 2026-12-24, Xvfb): the name's
 * box hid half the fade in's handle, and the start ran white on the bright
 * waveform under the fade out's.
 */
void embed_test::a_waveforms_name_and_note_leave_its_fade_handles_in_sight() {
	snurra_node node;
	node.add_tile(placed(QStringLiteral("a name long enough to say"), 0, 0));
	snurra_tile_state later = placed(QStringLiteral("b"), 1, 0);
	later.lane_start_us = 2000000;
	snurra_tile *b = node.add_tile(later);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->width() > 100, 2000);
	QTest::qWait(50);
	const QImage seen = wave->grab().toImage();
	const QRect name = wave->property("name_box").toRect(), note = wave->property("note_box").toRect();
	QVERIFY(!name.isEmpty() && !note.isEmpty());
	const QRect in_handle(0, 1, 7, 7), out_handle(wave->width() - 7, 1, 7, 7);
	QVERIFY2(!name.intersects(in_handle), qPrintable(QStringLiteral("the name from %1").arg(name.left())));
	QVERIFY2(!note.intersects(out_handle), qPrintable(QStringLiteral("the note to %1 of %2").arg(note.right()).arg(wave->width())));
	QVERIFY(!name.intersects(note));
	const QColor handle = wave->palette().color(QPalette::Link);
	const qreal ratio = seen.devicePixelRatio();
	for (const QPoint &centre : { in_handle.center(), out_handle.center() })
		QVERIFY2(seen.pixelColor(centre * ratio) == handle, qPrintable(seen.pixelColor(centre * ratio).name()));
}

/*
 * The EQ's knobs, the line not chosen (a player's own way): by their
 * name, as the rows above stand by theirs. The line's empty column put
 * them at the row's far end (the evaluation of 2026-12-24, Xvfb: "EQ" at
 * the left, the knobs 450 px away).
 */
void embed_test::the_eq_knobs_stand_by_their_name() {
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_node node;
	snurra_tile *a = node.add_tile(state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	/* In the panel, the window's under the lanes. */
	QWidget *row = a->drawer_below()->findChild<QWidget *>(QStringLiteral("snurra-row-eq"));
	QWidget *filter = a->drawer_below()->findChild<QWidget *>(QStringLiteral("snurra-filter"));
	QVERIFY(row && filter);
	QTRY_VERIFY_WITH_TIMEOUT(row->isVisible() && row->width() > 600, 2000);
	QTest::qWait(50);
	QWidget *knobs = filter->parentWidget();
	const int from = knobs->mapTo(row, QPoint()).x();
	QVERIFY2(from < row->width() / 3, qPrintable(QStringLiteral("the knobs from %1 of a row %2 wide").arg(from).arg(row->width())));
}

/*
 * Undo and redo in the window's menu, with their keys beside them (the
 * evaluation of 2026-12-24): keys alone, a hand without a keyboard could
 * not take a lane's move back.
 */
void embed_test::the_windows_menu_undoes_and_redoes() {
	snurra_node node;
	node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);
	auto send = [&](QEvent::Type type, const QPointF &local) {
		QMouseEvent event(type, local, wave->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier | Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	const QPointF middle(wave->width() / 2.0, wave->height() / 2.0);
	send(QEvent::MouseButtonPress, middle);
	send(QEvent::MouseMove, middle + QPointF(150, 0));
	send(QEvent::MouseButtonRelease, middle + QPointF(150, 0));
	const qint64 moved = b->lane_start_us();
	QVERIFY(moved > 0);
	/* The menu's entry by its name, and whether it could be chosen. */
	auto choose = [&](const char *name) {
		auto chosen = std::make_shared<int>(0);   /* 1 there, 2 there and taken */
		QTimer::singleShot(200, [chosen, name] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			for (QAction *action : menu->actions())
				if (action->objectName() == QLatin1String(name)) {
					*chosen = action->isEnabled() ? 2 : 1;
					if (action->isEnabled()) action->trigger();
				}
			menu->close();
		});
		const QPoint at = b->geometry().center();
		QContextMenuEvent asked(QContextMenuEvent::Mouse, at, node.mapToGlobal(at));
		QCoreApplication::sendEvent(&node, &asked);
		return *chosen;
	};
	QCOMPARE(choose("snurra-redo"), 1);   /* there, and nothing undone yet */
	QCOMPARE(choose("snurra-undo"), 2);
	QCOMPARE(b->lane_start_us(), qint64(0));
	QCOMPARE(choose("snurra-undo"), 1);
	QCOMPARE(choose("snurra-redo"), 2);
	QCOMPARE(b->lane_start_us(), moved);
}

/*
 * Zoomed and playing, the view turns the page as the playhead leaves it
 * at the right (the evaluation of 2026-12-24: the set played on out of
 * sight) -- and a hand that scrolled away is left where it looked.
 */
void embed_test::a_zoomed_view_follows_the_playhead() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 60000000;
	snurra_tile *a = node.add_tile(a_state);
	node.move(0, 0);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 3000);
	for (int i = 0; i < 3; ++i) QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QScrollBar *scroll = node.findChild<QScrollBar *>(QStringLiteral("snurra-timeline-scroll"));
	QVERIFY(scroll);
	QTRY_VERIFY_WITH_TIMEOUT(scroll->isVisible() && scroll->maximum() > 0, 2000);
	/* Sought to just short of the view's right edge, and played. */
	QWidget *wave = waveform_of(a);
	QVERIFY(wave);
	const QPoint near_end = wave->mapFrom(&node, QPoint(scroll->geometry().right() - 15, a->geometry().center().y()));
	QTest::mouseClick(wave, Qt::LeftButton, {}, near_end);
	const int before = scroll->value();
	QTest::keyClick(&node, Qt::Key_Space);
	QTRY_VERIFY_WITH_TIMEOUT(a->playing(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(scroll->value() > before + scroll->pageStep() / 2, 6000);
	/* Scrolled away by the hand: the view stays there. */
	scroll->setValue(0);
	QTest::qWait(1500);
	QCOMPARE(scroll->value(), 0);
	QTest::keyClick(&node, Qt::Key_Space);
}

/*
 * A press on the ruler goes there, as an arranger's timeline does (the
 * evaluation of 2026-12-24): paused, each lane held where the time falls
 * in it -- a lane coming in later at its start until then.
 */
void embed_test::a_press_on_the_ruler_seeks_there() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 20000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 10000000;
	b_state.lane_start_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	const int x = a->geometry().left() + int(a->width() * 0.75);
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x - ruler->x(), ruler->height() / 2));
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(a->state().position_us - 15000000) < 300000, qPrintable(QStringLiteral("A at %1 us").arg(a->state().position_us)),
	                          2000);
	QVERIFY2(std::abs(b->state().position_us - 5000000) < 300000, qPrintable(QStringLiteral("B at %1 us").arg(b->state().position_us)));
	QVERIFY(!a->playing() && !b->playing());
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
 * The set's clock in bars, beats and sixteenths as well as m:ss (the
 * evaluation of 2026-12-24: a DJ counts bars, the clock said only time):
 * from the grid the ruler's bars are drawn from, and nothing of it where
 * no lane has beats.
 */
void embed_test::the_set_clock_says_bars_and_beats_too() {
	const as_for_a_mouse mouse;
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 20000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	auto said = [ruler](const char *what) {
		ruler->repaint();
		return ruler->property(what).toString();
	};
	QCOMPARE(said("clock"), QStringLiteral("0:00 / 0:20"));
	QVERIFY(said("place").isEmpty());
	/* The second lane's track has the beats: 120 BPM, its first beat at
	 * 0.25 s, so the set's start is before bar 1. */
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 12000;
	b->set_beats(grid);
	QCOMPARE(said("place"), QStringLiteral("-1.4.3"));
	QVERIFY2(said("clock").startsWith(QStringLiteral("-1.4.3")) && said("clock").endsWith(QStringLiteral("0:00 / 0:20")), qPrintable(said("clock")));
	/* Pressed on the ruler three quarters along: the place is the beat
	 * the group stands at. */
	const int x = a->geometry().left() + int(a->width() * 0.75);
	QTest::mouseClick(ruler, Qt::LeftButton, {}, QPoint(x - ruler->x(), ruler->height() / 2));
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->state().position_us - 15000000) < 300000, 2000);
	QTest::qWait(150);
	const double beats = (double(a->state().position_us) * 48000.0 / 1e6 - 12000.0) / 24000.0;
	const int whole = int(std::floor(beats));
	const QString wanted = QStringLiteral("%1.%2.%3").arg(whole / 4 + 1).arg(whole % 4 + 1).arg(int(std::floor((beats - whole) * 4)) + 1);
	QCOMPARE(said("place"), wanted);
}

/*
 * Snapping said and chosen (the evaluation of 2026-12-24: Shift held was
 * the only way to place a lane off the beat, and nothing said it snapped):
 * a button by the ruler and the window's menu, the choice kept only when
 * made -- off, the key; on again, none -- and Shift held through a drag
 * doing the other for that drag.
 */
void embed_test::snapping_is_a_choice_kept_and_shift_does_the_other() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("player/snap"));
	auto kept = [] { return QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("player/snap")); };
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;   /* half a second */
	grid.first = 0;
	auto off_beat = [](qint64 us) { return std::min(us % 500000, 500000 - us % 500000); };
	{
		snurra_node node;
		snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
		snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
		a->set_beats(grid);
		b->set_beats(grid);
		node.resize(900, 300);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QWidget *wave = waveform_of(b);
		QVERIFY(wave);
		QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking() && a->length_frames() > 0, 2000);
		QToolButton *button = node.findChild<QToolButton *>(QStringLiteral("snurra-snap-button"));
		QVERIFY(button && button->isVisible() && button->isChecked());
		QVERIFY(node.snaps());
		/* Dragged with Ctrl, and with Shift too, from where it is. */
		auto drag = [&](int by, Qt::KeyboardModifiers held) {
			auto send = [&](QEvent::Type type, const QPointF &local) {
				QMouseEvent event(type, local, wave->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
				                  Qt::ControlModifier | held);
				QCoreApplication::sendEvent(wave, &event);
			};
			const QPointF middle(wave->width() / 2.0, wave->height() / 2.0);
			send(QEvent::MouseButtonPress, middle);
			send(QEvent::MouseMove, middle + QPointF(by, 0));
			send(QEvent::MouseButtonRelease, middle + QPointF(by, 0));
			QTest::qWait(150);
			return b->lane_start_us();
		};
		qint64 at = drag(137, {});
		QVERIFY2(at > 0 && off_beat(at) == 0, qPrintable(QString::number(at)));
		at = drag(-31, Qt::ShiftModifier);
		QVERIFY2(off_beat(at) > 20000, qPrintable(QString::number(at)));
		QVERIFY(!kept().isValid());   /* nothing chosen, nothing kept */
		QTest::mouseClick(button, Qt::LeftButton);
		QVERIFY(!node.snaps() && !button->isChecked());
		QCOMPARE(kept(), QVariant(false));
		at = drag(53, {});
		QVERIFY2(off_beat(at) > 20000, qPrintable(QString::number(at)));
		at = drag(41, Qt::ShiftModifier);
		QVERIFY2(off_beat(at) == 0, qPrintable(QString::number(at)));
	}
	{
		/* The next window as chosen; the menu says so and turns it on. */
		snurra_node node;
		node.add_tile(placed(QStringLiteral("a"), 0, 0));
		snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
		node.resize(900, 300);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QToolButton *button = node.findChild<QToolButton *>(QStringLiteral("snurra-snap-button"));
		QVERIFY(button && !button->isChecked() && !node.snaps());
		auto seen = std::make_shared<int>(0);   /* 1 there unchecked, 2 checked */
		QTimer::singleShot(200, [seen] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			for (QAction *action : menu->actions())
				if (action->objectName() == QLatin1String("snurra-snap")) {
					*seen = action->isChecked() ? 2 : 1;
					action->trigger();
				}
			menu->close();
		});
		const QPoint where = b->geometry().center();
		QContextMenuEvent asked(QContextMenuEvent::Mouse, where, node.mapToGlobal(where));
		QCoreApplication::sendEvent(&node, &asked);
		QCOMPARE(*seen, 1);
		QVERIFY(node.snaps() && button->isChecked());
		QVERIFY(!kept().isValid());   /* on again: the default followed */
	}
}

/*
 * A meter at each lane's strip, and a pan (the evaluation of 2026-12-24:
 * an arranger's track head has both): the meter reads what the lane adds
 * to the mix, as heard -- a lane muted reads nothing; the pan, kept on the
 * lane's first track as its level is, is heard by its decks, carried by a
 * handover and a set file, and heard by a render.
 */
void embed_test::a_lanes_strip_has_a_meter_and_a_pan() {
	const as_for_a_mouse mouse;
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QStringList paths;
	for (int i = 0; i < 2; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 6, [i](int at) { return int(8000 * std::sin(at * 0.02 * (i + 1))); }));
	}
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int i = 0; i < 2; ++i) tiles << node.add_tile(placed(paths.at(i), i, 0));
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(tiles.at(0)->length_frames() > 0 && tiles.at(1)->length_frames() > 0, 3000);
	const QList<QWidget *> strips = lane_strips(&node);
	QWidget *meter_a = strips.at(0)->findChild<QWidget *>(QStringLiteral("snurra-lane-meter"));
	QWidget *meter_b = strips.at(1)->findChild<QWidget *>(QStringLiteral("snurra-lane-meter"));
	QDial *pan_a = strips.at(0)->findChild<QDial *>(QStringLiteral("snurra-lane-pan"));
	QToolButton *mute_b = strips.at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
	QVERIFY(meter_a && meter_b && pan_a && mute_b);
	/* Shown once the strips are laid out, which a busy machine does a
	 * tick after they are made. */
	QTRY_VERIFY_WITH_TIMEOUT(meter_a->isVisible() && pan_a->isVisible(), 3000);
	/* Beside the strip's buttons, within it, and as high as it. */
	QVERIFY(meter_a->geometry().left() >= mute_b->geometry().right());
	QVERIFY(meter_a->height() >= strips.at(0)->height() - 6);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) node.grab().save(QStringLiteral("%1/meter-still.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	QTest::mouseClick(mute_b, Qt::LeftButton);
	tiles.at(0)->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tiles.at(0)->playing() && tiles.at(1)->playing(), 3000);
	/* 8000 of 32768 is some -12 dBFS. A meter not yet fed has no
	 * reading at all, which toDouble() takes for 0 dB: the wait passed at
	 * once and the hold was asked of nothing (the NAS, 2026-12-25). */
	QTRY_VERIFY_WITH_TIMEOUT(meter_a->property("level_db").isValid() && meter_a->property("level_db").toDouble() > -20, 3000);
	QVERIFY2(meter_a->property("hold_db").toDouble() > -20 && meter_a->property("hold_db").toDouble() < -6, qPrintable(meter_a->property("hold_db").toString()));
	QVERIFY2(meter_b->property("level_db").toDouble() <= -47.9, qPrintable(meter_b->property("level_db").toString()));
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) node.grab().save(QStringLiteral("%1/meter-playing.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	tiles.at(0)->request_playing(false);
	QTest::mouseClick(mute_b, Qt::LeftButton);
	/* All the way left: its decks' right side silent; a double-click puts
	 * it back in the middle. */
	pan_a->setValue(-100);
	QCOMPARE(tiles.at(0)->state().lane_pan, -100);
	QCOMPARE(tiles.at(0)->deck()->pan(), -1.0f);
	QCOMPARE(tiles.at(1)->deck()->pan(), 0.0f);
	QTest::mouseDClick(pan_a, Qt::LeftButton);
	QCOMPARE(pan_a->value(), 0);
	QCOMPARE(tiles.at(0)->deck()->pan(), 0.0f);
	pan_a->setValue(-100);
	/* Through a handover. */
	{
		QByteArray bytes;
		{
			QDataStream out(&bytes, QIODevice::WriteOnly);
			out << tiles.at(0)->state() << tiles.at(1)->state();
		}
		snurra_tile_state a, b;
		QDataStream in(bytes);
		in >> a >> b;
		QVERIFY(in.status() == QDataStream::Ok);
		QCOMPARE(a.lane_pan, -100);
		QCOMPARE(b.lane_pan, 0);
	}
	/* Kept in the set where it was moved, and only there. */
	const QString kept = dir.filePath(QStringLiteral("pan.snurraset"));
	QVERIFY(node.save_set(kept));
	{
		QFile file(kept);
		QVERIFY(file.open(QIODevice::ReadOnly));
		QCOMPARE(file.readAll().count("lane_pan"), 1);
		snurra_node again;
		QVERIFY(again.open_set(kept, false));
		const std::vector<snurra_tile_state> states = again.set_states();
		QCOMPARE(int(states.size()), 2);
		QCOMPARE(states[0].lane_pan, -100);
		QCOMPARE(states[1].lane_pan, 0);
	}
	/* A render hears it: lane A all left, lane B muted -- nothing right. */
	std::vector<snurra_tile_state> all = node.set_states();
	all[1].lane_muted = true;
	{
		const auto heard = snurra_open_timeline(all, 48000);
		std::vector<float> got(2 * 4800);
		heard->seek(48000);
		QCOMPARE(heard->read(got.data(), 4800), 4800);
		float left = 0, right = 0;
		for (int i = 0; i < 4800; ++i) {
			left = std::max(left, std::abs(got[size_t(2 * i)]));
			right = std::max(right, std::abs(got[size_t(2 * i + 1)]));
		}
		QVERIFY2(left > 0.05f && right == 0.0f, qPrintable(QStringLiteral("left %1, right %2").arg(left).arg(right)));
	}
}

/*
 * The whole set over the lanes while zoomed (the evaluation of
 * 2026-12-24: the scroll bar was all that said where the view was;
 * rekordbox's overview above its zoomed waveform): every lane's track in
 * it, the part in view, and a press there brings the view, centred.
 * Fitted, it is not there.
 */
void embed_test::a_zoomed_set_has_an_overview_that_brings_the_view() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 60000000;
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	b_state.duration_us = 30000000;
	b_state.lane_start_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.move(0, 0);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *overview = node.findChild<QWidget *>(QStringLiteral("snurra-overview"));
	QVERIFY(overview);
	QVERIFY(!overview->isVisible());
	for (int i = 0; i < 3; ++i) QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QScrollBar *scroll = node.findChild<QScrollBar *>(QStringLiteral("snurra-timeline-scroll"));
	QVERIFY(scroll);
	QTRY_VERIFY_WITH_TIMEOUT(overview->isVisible() && scroll->maximum() > 0, 2000);
	QTest::qWait(100);
	auto view = [overview] {
		overview->repaint();
		return overview->property("view").toPointF();
	};
	/* Over the lanes, across the window, and the lanes not covered. */
	QVERIFY(overview->geometry().bottom() < a->geometry().top());
	QVERIFY(overview->width() >= node.width() - 8);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) node.grab().save(QStringLiteral("%1/overview.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	QPointF seen = view();
	QCOMPARE(overview->property("spans").toList().size(), 2);
	QVERIFY2(seen.x() >= 0 && seen.y() > seen.x() && seen.y() - seen.x() < 0.7 && seen.y() <= 1.0,
	         qPrintable(QStringLiteral("%1 to %2").arg(seen.x()).arg(seen.y())));
	const double wide = seen.y() - seen.x();
	/* Pressed three quarters along: the view there, centred, as wide. */
	QTest::mouseClick(overview, Qt::LeftButton, {}, QPoint(int(overview->width() * 0.75), overview->height() / 2));
	seen = view();
	QVERIFY2(std::abs((seen.x() + seen.y()) / 2 - 0.75) < 0.03 && std::abs(seen.y() - seen.x() - wide) < 0.03,
	         qPrintable(QStringLiteral("%1 to %2, %3 wide before").arg(seen.x()).arg(seen.y()).arg(wide)));
	QVERIFY(scroll->value() > 0);
	/* Dragged to the start: as far left as it goes. */
	QTest::mousePress(overview, Qt::LeftButton, {}, QPoint(int(overview->width() * 0.5), overview->height() / 2));
	QMouseEvent move(QEvent::MouseMove, QPointF(2, overview->height() / 2.0), overview->mapToGlobal(QPointF(2, overview->height() / 2.0)), Qt::NoButton,
	                 Qt::LeftButton, {});
	QCoreApplication::sendEvent(overview, &move);
	QTest::mouseRelease(overview, Qt::LeftButton, {}, QPoint(2, overview->height() / 2));
	QTRY_COMPARE_WITH_TIMEOUT(scroll->value(), 0, 1000);
	QVERIFY(view().x() < 0.02);
	/* Fitted again, it goes. */
	QTest::keyClick(&node, Qt::Key_F, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(!overview->isVisible(), 2000);
}

/*
 * A lane muted, or left out by another's solo, looks it: its waveforms
 * dimmed, as an arranger greys a muted track's clips (the evaluation of
 * 2026-12-24: only the strip's M said so, the lane as bright as the rest).
 */
void embed_test::a_lane_its_strip_silences_is_drawn_dimmed() {
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int i = 0; i < 3; ++i) tiles << node.add_tile(placed(QStringLiteral("%1").arg(i), i, 0));
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 3, 3000);
	const QList<QWidget *> strips = lane_strips(&node);
	auto button = [&](int lane, const char *name) { return strips.at(lane)->findChild<QToolButton *>(QLatin1String(name)); };
	QWidget *wave = waveform_of(tiles.at(1));
	QVERIFY(wave);
	const QImage clear = wave->grab().toImage();
	for (snurra_tile *tile : tiles) QVERIFY(!tile->lane_silenced());
	button(1, "snurra-lane-mute")->click();
	QVERIFY(tiles.at(1)->lane_silenced());
	QVERIFY(!tiles.at(0)->lane_silenced() && !tiles.at(2)->lane_silenced());
	QVERIFY(wave->grab().toImage() != clear);
	button(2, "snurra-lane-solo")->click();
	QVERIFY(tiles.at(0)->lane_silenced() && tiles.at(1)->lane_silenced());
	QVERIFY(!tiles.at(2)->lane_silenced());
	button(2, "snurra-lane-solo")->click();
	button(1, "snurra-lane-mute")->click();
	for (snurra_tile *tile : tiles) QVERIFY(!tile->lane_silenced());
	QCOMPARE(wave->grab().toImage(), clear);
}

/*
 * A lane let go after a Ctrl-drag while zoomed: the window as wide as it
 * was, and the lane where the hand left it. Its width not chosen -- the
 * window fitted itself -- the release took the zoom's width for overflow
 * and widened the window by it, every lane moving under the hand (seen
 * in the_timeline_zooms_about_the_pointer_and_scrolls, 2026-12-24: "B 355
 * px from A, was 182", 302 expected).
 */
void embed_test::a_lane_let_go_while_zoomed_leaves_the_window_as_wide() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.move(0, 0);
	node.show();   /* its width its own: never resized by a hand */
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QTest::qWait(100);
	for (int i = 0; i < 2; ++i) QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTest::qWait(100);
	const int width = node.width();
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);
	const int from_a = b->x() - a->x();
	const QPointF from(std::min(wave->width() / 2.0, 60.0), wave->height() / 2.0);
	/* On the screen, as the hand: the waveform moves under it. */
	const QPointF global_from = wave->mapToGlobal(from);
	auto send = [&](QEvent::Type type, double dx) {
		const QPointF global = global_from + QPointF(dx, 0);
		QMouseEvent event(type, wave->mapFromGlobal(global), global, Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier | Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	send(QEvent::MouseButtonPress, 0);
	for (int dx = 20; dx <= 60; dx += 20) {
		send(QEvent::MouseMove, dx);
		QTest::qWait(30);   /* laid out under the hand, the scale held */
	}
	send(QEvent::MouseButtonRelease, 60);
	QTest::qWait(300);
	QCOMPARE(node.width(), width);
	QVERIFY2(std::abs(b->x() - a->x() - from_a - 60) <= 3, qPrintable(QStringLiteral("B %1 px from A, was %2").arg(b->x() - a->x()).arg(from_a)));
}

/*
 * A tile's title row cuts a long title with an ellipsis, the whole in its
 * tooltip (2026-12-24: "The Very Long Named Orchestra of Unreasonabl", cut
 * at a letter's edge with nothing to say there was more).
 */
void embed_test::a_long_title_ends_in_an_ellipsis_the_whole_in_its_tooltip() {
	const QString name = QStringLiteral("The Very Long Named Orchestra of Unreasonable Length Plays Again");
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(name, 0, 0));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	/* No Q_OBJECT of its own: found as the label it is, then cast. */
	qtkit_elided_label *title = dynamic_cast<qtkit_elided_label *>(a->findChild<QLabel *>(QStringLiteral("snurra-handle")));
	QVERIFY(title);
	title->resize(title->fontMetrics().horizontalAdvance(name) / 3, title->height());
	QVERIFY2(title->shown().endsWith(QChar(0x2026)), qPrintable(title->shown()));
	QVERIFY(a->title_tip().contains(name));
}

/*
 * A strip at each lane's left (the evaluation of 2026-12-24): three lanes,
 * a strip beside each and left of every track -- outside the timeline,
 * whose scale it leaves alone. Muted, a lane's decks let nothing through;
 * soloed, only the lanes soloed are heard; its level scales it. Kept by
 * the lane's first track: in a set and through a handover, and a render
 * hears it as the window does. One lane alone, as it came: no strip.
 */
void embed_test::a_lanes_strip_mutes_solos_and_levels_it() {
	{
		snurra_node lone;
		lone.add_tile(placed(QStringLiteral("a"), 0, 0));
		lone.show();
		QVERIFY(QTest::qWaitForWindowExposed(&lone));
		QTest::qWait(50);
		QVERIFY(lane_strips(&lone).isEmpty());
	}
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	QStringList paths;
	for (int i = 0; i < 3; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 4, [i](int at) { return int(6000 * std::sin(at * 0.01 * (i + 1))); }));
	}
	snurra_node node;
	QList<snurra_tile *> tiles;
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state state = placed(paths.at(i), i, 0);
		tiles << node.add_tile(state);
	}
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 3, 3000);
	const QList<QWidget *> strips = lane_strips(&node);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	for (int i = 0; i < 3; ++i) {
		/* Beside its lane, left of every track and of the ruler. */
		QTRY_VERIFY_WITH_TIMEOUT(std::abs(strips.at(i)->geometry().center().y() - tiles.at(i)->geometry().center().y()) <= 2, 2000);
		for (snurra_tile *tile : tiles) QVERIFY(strips.at(i)->geometry().right() < tile->geometry().left());
		QVERIFY(strips.at(i)->geometry().right() < ruler->geometry().left());
	}
	/* The timeline's scale is the tracks': three of one length, one width. */
	QCOMPARE(tiles.at(0)->width(), tiles.at(2)->width());
	auto mixes = [&] {
		QString said;
		for (snurra_tile *tile : tiles) said += QString::number(double(tile->deck()->mix()), 'f', 2) + QLatin1Char(' ');
		return said.trimmed();
	};
	QCOMPARE(mixes(), QStringLiteral("1.00 1.00 1.00"));
	QToolButton *mute_b = strips.at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
	QToolButton *solo_c = strips.at(2)->findChild<QToolButton *>(QStringLiteral("snurra-lane-solo"));
	QSlider *level_a = strips.at(0)->findChild<QSlider *>(QStringLiteral("snurra-lane-level"));
	QVERIFY(mute_b && solo_c && level_a);
	QTest::mouseClick(mute_b, Qt::LeftButton);
	QCOMPARE(mixes(), QStringLiteral("1.00 0.00 1.00"));
	QVERIFY(tiles.at(1)->state().lane_muted);
	QTest::mouseClick(solo_c, Qt::LeftButton);
	QCOMPARE(mixes(), QStringLiteral("0.00 0.00 1.00"));
	QTest::mouseClick(mute_b, Qt::LeftButton);   /* unmuted, still not soloed */
	QCOMPARE(mixes(), QStringLiteral("0.00 0.00 1.00"));
	QTest::mouseClick(solo_c, Qt::LeftButton);
	level_a->setValue(50);
	QCOMPARE(mixes(), QStringLiteral("0.50 1.00 1.00"));
	QCOMPARE(tiles.at(0)->state().lane_level, 50);
	QTest::mouseClick(mute_b, Qt::LeftButton);
	/* Through a handover, as the tile's state goes. */
	{
		QByteArray bytes;
		{
			QDataStream out(&bytes, QIODevice::WriteOnly);
			out << tiles.at(1)->state() << tiles.at(0)->state();
		}
		snurra_tile_state b, a;
		QDataStream in(bytes);
		in >> b >> a;
		QVERIFY(in.status() == QDataStream::Ok);
		QVERIFY(b.lane_muted && !b.lane_solo && b.lane_level == 100);
		QVERIFY(!a.lane_muted && a.lane_level == 50);
	}
	/* Kept in the set, and heard so again. */
	const QString kept = dir.filePath(QStringLiteral("strips.snurraset"));
	QVERIFY(node.save_set(kept));
	{
		snurra_node again;
		QVERIFY(again.open_set(kept, false));
		again.show();
		QVERIFY(QTest::qWaitForWindowExposed(&again));
		const std::vector<snurra_tile_state> states = again.set_states();
		QCOMPARE(int(states.size()), 3);
		QVERIFY(states[1].lane_muted && states[0].lane_level == 50 && !states[2].lane_muted);
		QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&again).size(), 3, 3000);
		QToolButton *muted = lane_strips(&again).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
		QVERIFY(muted && muted->isChecked());
	}
	/* A render hears what the window does: B muted is A and C alone. */
	std::vector<snurra_tile_state> all = node.set_states(), without_b = { all[0], all[2] };
	without_b[1].row = 1;
	without_b[1].lane_level = 100;
	without_b[0].lane_level = 50;
	{
		const auto with = snurra_open_timeline(all, 48000), plain = snurra_open_timeline(without_b, 48000);
		std::vector<float> first(2 * 4800), second(2 * 4800);
		with->seek(48000);
		plain->seek(48000);
		QCOMPARE(with->read(first.data(), 4800), plain->read(second.data(), 4800));
		QVERIFY(first == second);
		float loudest = 0;
		for (float one : first) loudest = std::max(loudest, std::abs(one));
		QVERIFY(loudest > 0.05f);
	}
}

/*
 * A lane's M, S and level for a finger where there is one (the evaluation
 * of 2026-12-24: some 16 px, less than half a fingertip): whole, in the
 * window, not covered, and as large as the phone's own controls ask
 * (every_control_on_a_phone_is_whole_and_within_reach) -- and as compact
 * as they were under a mouse.
 */
void embed_test::a_lanes_strip_is_a_fingers_size_where_there_is_one() {
	struct reset {
		~reset() { qtkit_set_finger(-1); }
	} finger_back;
	for (const bool finger : { true, false }) {
		qtkit_set_finger(finger ? 1 : 0);
		snurra_node node;
		node.add_tile(placed(QStringLiteral("a"), 0, 0));
		node.add_tile(placed(QStringLiteral("b"), 1, 0));
		node.add_tile(placed(QStringLiteral("c"), 2, 0));
		node.resize(finger ? 380 : 700, 500);
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 3, 3000);
		QTest::qWait(100);
		if (qEnvironmentVariableIsSet("SNURRA_SHOTS"))
			node.grab().save(QStringLiteral("%1/strips-%2.png").arg(qEnvironmentVariable("SNURRA_SHOTS"), finger ? QStringLiteral("finger") : QStringLiteral("mouse")));
		constexpr int FINGER = 32;   /* as the phone's test asks */
		QStringList wrong;
		for (QWidget *strip : lane_strips(&node)) {
			for (const char *name : { "snurra-lane-mute", "snurra-lane-solo", "snurra-lane-level" }) {
				QWidget *one = strip->findChild<QWidget *>(QLatin1String(name));
				QVERIFY(one && one->isVisible());
				const QRect at(one->mapTo(&node, QPoint()), one->size());
				const QString said = QStringLiteral("%1 %2x%3 at %4,%5").arg(QLatin1String(name)).arg(at.width()).arg(at.height()).arg(at.x()).arg(at.y());
				if (finger) {
					if (std::max(at.width(), at.height()) < FINGER || std::min(at.width(), at.height()) < FINGER * 2 / 3) wrong << said + QStringLiteral(": small");
					if (!node.rect().contains(at)) wrong << said + QStringLiteral(": outside");
					if (one->visibleRegion().boundingRect() != one->rect()) wrong << said + QStringLiteral(": clipped");
					QWidget *hit = node.childAt(at.center());
					while (hit && hit != one) hit = hit->parentWidget();
					if (hit != one) wrong << said + QStringLiteral(": covered");
				} else if (qobject_cast<QToolButton *>(one) && at.height() >= 30) {
					wrong << said + QStringLiteral(": a finger's under a mouse");
				}
			}
		}
		QVERIFY2(wrong.isEmpty(), qPrintable((finger ? QStringLiteral("finger:\n") : QStringLiteral("mouse:\n")) + wrong.join(QLatin1Char('\n'))));
	}
}

/*
 * The timeline zoomed and scrolled inside the window (the evaluation of
 * 2026-12-24): Ctrl and the wheel over a lane zoom about the pointer --
 * the time under it stays there, the window keeps its width, the tracks
 * and the ruler's bars widen alike; the wheel then scrolls it, later to
 * the right. A Ctrl-drag at the zoom moves the lane by the pixels it is
 * dragged at the zoom's scale, and lands where it is shown; a drop's time
 * is read where the tracks are. Double-click on the ruler, or Ctrl+F,
 * fits it again.
 */
void embed_test::the_timeline_zooms_about_the_pointer_and_scrolls() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 10000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	/* On the screen whole, at its left: a window left where the test
	 * before put one, part off the screen, was moved and narrowed by it
	 * at the drag's release, and the scale with it. */
	node.move(0, 0);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	const int rate = a->deck()->rate();
	a->set_beats(snurra_beat_grid{ rate * 0.5, 0, 2, rate });
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	auto bar_gap = [&] {
		ruler->repaint();
		const QVariantList bars = ruler->property("bars").toList();
		return bars.size() >= 2 ? bars.at(1).toDouble() - bars.at(0).toDouble() : -1.0;
	};
	QTRY_VERIFY_WITH_TIMEOUT(bar_gap() > 0, 2000);
	const double gap = bar_gap();
	const int width = node.width(), a_width = a->width();
	auto wheel = [&](const QPoint &at, int notches, Qt::KeyboardModifiers held) {
		/* The window's to take: a waveform leaves the wheel to it (tried
		 * through the tile on Xvfb, where the window system's events go
		 * up from the waveform; a sent one is not passed on). */
		QWheelEvent event(QPointF(at), QPointF(node.mapToGlobal(at)), QPoint(), QPoint(0, 120 * notches), Qt::NoButton, held, Qt::NoScrollPhase, false);
		QCoreApplication::sendEvent(&node, &event);
	};
	/* A third of the way along A, at its middle's height. */
	const QPoint at(a->geometry().left() + a->width() / 3, a->geometry().center().y());
	const int64_t under = node.time_at_x(at.x());
	const int64_t pixel = node.time_at_x(at.x() + 1) - under;
	wheel(at, 3, Qt::ControlModifier);
	QCOMPARE(node.width(), width);
	QVERIFY2(a->width() > a_width * 1.8, qPrintable(QStringLiteral("%1 then %2").arg(a_width).arg(a->width())));
	QVERIFY2(std::abs(node.time_at_x(at.x()) - under) <= 2 * pixel, qPrintable(QStringLiteral("%1 under it, not %2").arg(node.time_at_x(at.x())).arg(under)));
	/* The ruler follows: its bars as much further apart as the tracks. */
	const double zoomed_gap = bar_gap();
	QVERIFY2(std::abs(zoomed_gap / gap - double(a->width()) / a_width) < 0.05, qPrintable(QStringLiteral("bars %1 then %2").arg(gap).arg(zoomed_gap)));
	/* A track scrolled left goes under the strips, not over them. */
	const int left_before = a->geometry().left();
	QWidget *strip = lane_strips(&node).first();
	QVERIFY(left_before < strip->geometry().right());
	QWidget *on_top = node.childAt(strip->geometry().center());
	QVERIFY(on_top == strip || strip->isAncestorOf(on_top));
	/* The wheel scrolls it: down, later. */
	const int64_t before_scroll = node.time_at_x(at.x());
	wheel(at, -2, {});
	QVERIFY(node.time_at_x(at.x()) > before_scroll);
	QCOMPARE(node.width(), width);
	/* A Ctrl-drag at the zoom: so many pixels, at the zoom's scale. */
	QWidget *wave = waveform_of(b);
	QVERIFY(wave && b->isVisible());
	const double us_a_pixel = 20000000.0 / b->width();
	const int x_before = b->mapTo(&node, QPoint(0, 0)).x();
	const int from_a = x_before - a->x();   /* against A, which stays: a scroll moves both */
	const qint64 start_before = b->lane_start_us();
	const QPointF from(std::min(wave->width() / 2.0, double(node.width() - x_before) / 2), wave->height() / 2.0);
	/* On the screen, as the hand: the waveform moves under it. */
	const QPoint global_from = wave->mapToGlobal(from).toPoint();
	auto send = [&](QEvent::Type type, int dx) {
		const QPoint global = global_from + QPoint(dx, 0);
		const QPointF local = wave->mapFromGlobal(QPointF(global));
		QMouseEvent event(type, local, QPointF(global), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier | Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	send(QEvent::MouseButtonPress, 0);
	for (int dx = 30; dx <= 120; dx += 30) {
		send(QEvent::MouseMove, dx);
		QTest::qWait(30);
	}
	send(QEvent::MouseButtonRelease, 120);
	QVERIFY2(std::abs(b->lane_start_us() - start_before - 120 * us_a_pixel) < 3 * us_a_pixel,
	         qPrintable(QStringLiteral("moved %1 us for 120 px of %2 us").arg(b->lane_start_us() - start_before).arg(us_a_pixel)));
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(b->x() - a->x() - from_a - 120) <= 3,
	                          qPrintable(QStringLiteral("B %1 px from A, was %2; at %3, was %4; A %5 wide").arg(b->x() - a->x()).arg(from_a).arg(b->x()).arg(x_before).arg(a->width())),
	                          2000);
	/* A drop's time where the tracks are: under a place on B in sight,
	 * B's own time there, within a few pixels' time. */
	const int on_b = std::clamp(b->geometry().center().x(), lane_strips(&node).first()->geometry().right() + 10, node.width() - 10);
	const double b_us = double(b->lane_start_us()) + (on_b - b->geometry().left()) * us_a_pixel;
	QVERIFY2(std::abs(snurra_frames_to_us(node.time_at_x(on_b), rate) - b_us) <= 3 * us_a_pixel,
	         qPrintable(QStringLiteral("%1 us read, %2 on B").arg(snurra_frames_to_us(node.time_at_x(on_b), rate)).arg(b_us)));
	/* Fitted again: by a double-click on the ruler, then by Ctrl+F. */
	QTest::mouseDClick(ruler, Qt::LeftButton, {}, ruler->rect().center());
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->width() - a_width) <= 2, 2000);
	QCOMPARE(node.width(), width);
	wheel(at, 2, Qt::ControlModifier);
	QVERIFY(a->width() > a_width * 1.3);
	QTest::keyClick(&node, Qt::Key_F, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->width() - a_width) <= 2, 2000);
	/* Fitted, the plain wheel moves nothing. */
	const int64_t fitted = node.time_at_x(at.x());
	wheel(at, -2, {});
	QCOMPARE(node.time_at_x(at.x()), fitted);
}

/*
 * Undo and redo of the arrangement (the evaluation of 2026-12-24): a lane
 * Ctrl-dragged later, then a fade in pulled on it that crosses the lane
 * above, then a track taken out of a train into a lane of its own. Ctrl+Z
 * takes each back in turn -- the fade with the crossing it made --
 * Ctrl+Shift+Z puts them back, and an edit after an undo leaves nothing
 * to redo.
 */
void embed_test::a_lanes_move_a_fade_and_a_lane_change_undo_and_redo() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state c_state = placed(QStringLiteral("c"), 0, 1);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	c_state.duration_us = 10000000;
	b_state.duration_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *c = node.add_tile(c_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0 && c->length_frames() > 0, 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);
	auto send = [&](QEvent::Type type, const QPointF &local, Qt::KeyboardModifiers held) {
		QMouseEvent event(type, local, wave->mapToGlobal(local), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave, &event);
	};
	/* B along by 150 px, with Ctrl (and Shift: where it is put). */
	const QPointF middle(wave->width() / 2.0, wave->height() / 2.0);
	send(QEvent::MouseButtonPress, middle, Qt::ControlModifier | Qt::ShiftModifier);
	send(QEvent::MouseMove, middle + QPointF(150, 0), Qt::ControlModifier | Qt::ShiftModifier);
	send(QEvent::MouseButtonRelease, middle + QPointF(150, 0), Qt::ControlModifier | Qt::ShiftModifier);
	const qint64 moved = b->lane_start_us();
	QVERIFY(moved > 1000000);
	/* Its fade in, pulled a quarter in: A, sounding there, crossed. */
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(b->mapTo(&node, QPoint()).x() - a->mapTo(&node, QPoint()).x()) > 100, 2000);
	const int w = wave->width();
	send(QEvent::MouseButtonPress, QPointF(3, 4), {});
	send(QEvent::MouseMove, QPointF(0.25 * w, 4), {});
	send(QEvent::MouseButtonRelease, QPointF(0.25 * w, 4), {});
	QVERIFY(!b->envelope().isEmpty());
	QVERIFY(!a->envelope().isEmpty());
	/* C out of A's train, into a lane of its own under B. */
	emit c->touched(c);
	const QPoint below = node.mapToGlobal(QPoint(b->geometry().center().x(), b->geometry().center().y() + b->height() / 3));
	emit c->handle_moved(c, node.mapToGlobal(c->geometry().center()));
	emit c->handle_moved(c, below);
	emit c->handle_released(c, below);
	QCOMPARE(c->row(), 2);
	auto undo = [&](bool back) { QTest::keyClick(&node, Qt::Key_Z, back ? Qt::ControlModifier : Qt::ControlModifier | Qt::ShiftModifier); };
	undo(true);
	QCOMPARE(c->row(), 0);
	QCOMPARE(c->column(), 1);
	QVERIFY(!b->envelope().isEmpty());
	undo(true);
	QVERIFY(b->envelope().isEmpty());
	QVERIFY2(a->envelope().isEmpty(), "the crossing went with the fade");
	QCOMPARE(b->lane_start_us(), moved);
	undo(true);
	QCOMPARE(b->lane_start_us(), qint64(0));
	undo(true);   /* nothing further back: nothing moves */
	QCOMPARE(b->lane_start_us(), qint64(0));
	undo(false);
	QCOMPARE(b->lane_start_us(), moved);
	undo(false);
	QVERIFY(!b->envelope().isEmpty() && !a->envelope().isEmpty());
	/* An edit now: what was undone is not redone after it. */
	undo(true);
	QVERIFY(b->envelope().isEmpty());
	send(QEvent::MouseButtonPress, middle, Qt::ControlModifier | Qt::ShiftModifier);
	send(QEvent::MouseMove, middle + QPointF(-50, 0), Qt::ControlModifier | Qt::ShiftModifier);
	send(QEvent::MouseButtonRelease, middle + QPointF(-50, 0), Qt::ControlModifier | Qt::ShiftModifier);
	const qint64 again = b->lane_start_us();
	QVERIFY(again < moved);
	undo(false);
	QCOMPARE(b->lane_start_us(), again);
	QVERIFY(b->envelope().isEmpty());
	QCOMPARE(c->row(), 0);
}

/*
 * Zoomed, the timeline still ends where its tracks do (the review of
 * 2026-12-24): at four times, scrolled to its start, a library play into
 * the window comes in at the end, not a quarter along where the window's
 * edge is. The zoom is kept to what the tracks allow: the long ones taken
 * out, the short one left is no closer than some 400 px a second; emptied
 * and filled again, the window is fitted.
 */
void embed_test::a_zoomed_timeline_ends_where_its_tracks_do() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("played.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 5));
	}
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QTest::qWait(100);
	const int fitted = a->width();
	QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTRY_VERIFY_WITH_TIMEOUT(a->width() > fitted * 3.5, 2000);
	/* Back to the start: the wheel up, far enough. */
	for (int i = 0; i < 40; ++i) {
		const QPoint at(node.width() / 2, a->geometry().center().y());
		QWheelEvent wheel(QPointF(at), QPointF(node.mapToGlobal(at)), QPoint(), QPoint(0, 120), Qt::NoButton, {}, Qt::NoScrollPhase, false);
		QCoreApplication::sendEvent(&node, &wheel);
	}
	QCOMPARE(node.time_at_x(a->geometry().left() + 1) < 48000, true);
	node.play_file(path);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 3, 3000);
	snurra_tile *played = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one->state().source == path) played = one;
	QVERIFY(played);
	QVERIFY2(std::abs(played->lane_start_us() - 60000000) < 100000, qPrintable(QStringLiteral("came in at %1 us").arg(played->lane_start_us())));
	/* As close as it goes, then the long tracks out. */
	for (int i = 0; i < 12; ++i) QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	emit a->close_requested(a);
	emit played->close_requested(played);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 1, 2000);
	QTRY_VERIFY2_WITH_TIMEOUT(b->width() <= 20 * 400 * 1.1, qPrintable(QStringLiteral("20 s over %1 px").arg(b->width())), 2000);
	/* Emptied and filled again: fitted. Kept open, as the library keeps
	 * it, rather than ending the process. */
	node.set_stays_open(true);
	emit b->close_requested(b);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 0, 2000);
	snurra_tile *again = node.add_tile(placed(QStringLiteral("c"), 0, 0));
	snurra_tile *beside = node.add_tile(placed(QStringLiteral("d"), 1, 0));
	node.show();
	QTRY_VERIFY_WITH_TIMEOUT(again->isVisible() && again->width() > 0, 2000);
	QTRY_VERIFY2_WITH_TIMEOUT(again->geometry().right() < node.width() && again->width() == beside->width(),
	                          qPrintable(QStringLiteral("%1 wide in %2").arg(again->width()).arg(node.width())), 2000);
}

/*
 * Undo leaves the strips alone and does not go back across tracks come
 * or gone (the review of 2026-12-24): B moved, then muted -- undone, B is
 * back where it was and still muted. Moved again and a track added: there
 * is nothing to undo (restored beside it, two tracks shared one cell of
 * the grid). And the mplayer keys Ctrl now takes over still work plain:
 * z is not an undo, f still asks for the picture full screen.
 */
void embed_test::undo_leaves_the_strips_and_forgets_across_tracks_come() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	auto move_b = [&](int by) {
		const QPointF from(wave->width() / 2.0, wave->height() / 2.0);
		const QPoint global = wave->mapToGlobal(from).toPoint();
		auto send = [&](QEvent::Type type, int dx) {
			const QPointF local = wave->mapFromGlobal(QPointF(global + QPoint(dx, 0)));
			QMouseEvent event(type, local, QPointF(global + QPoint(dx, 0)), Qt::LeftButton,
			                  type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::ControlModifier | Qt::ShiftModifier);
			QCoreApplication::sendEvent(wave, &event);
		};
		send(QEvent::MouseButtonPress, 0);
		send(QEvent::MouseMove, by);
		send(QEvent::MouseButtonRelease, by);
	};
	move_b(120);
	const qint64 moved = b->lane_start_us();
	QVERIFY(moved > 1000000);
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 2000);
	QToolButton *mute = lane_strips(&node).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
	QVERIFY(mute);
	QTest::mouseClick(mute, Qt::LeftButton);
	QVERIFY(b->lane_muted());
	/* Plain z: a subtitle's delay, as mplayer's, not an undo. */
	QTest::keyClick(&node, Qt::Key_Z);
	QCOMPARE(b->lane_start_us(), moved);
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QCOMPARE(b->lane_start_us(), qint64(0));
	QVERIFY2(b->lane_muted(), "the strip was undone with the move");
	QCOMPARE(b->deck()->mix(), 0.0f);
	/* Moved again, then a track comes: nothing to undo across it. */
	move_b(80);
	const qint64 again = b->lane_start_us();
	QVERIFY(again > 1000000);
	snurra_tile *c = node.add_tile(placed(QStringLiteral("c"), 2, 0));
	QTest::keyClick(&node, Qt::Key_Z, Qt::ControlModifier);
	QCOMPARE(b->lane_start_us(), again);
	QCOMPARE(c->row(), 2);
	QCOMPARE(b->row(), 1);
	/* Plain f: full screen asked of the track the keys are on, as before;
	 * Ctrl+F fits the timeline and asks nothing of it. */
	snurra_tile *keyed = a;
	emit keyed->touched(keyed);
	QVERIFY(!keyed->full_screen_wanted());
	QTest::keyClick(&node, Qt::Key_F, Qt::ControlModifier);
	QVERIFY(!keyed->full_screen_wanted());
	QTest::keyClick(&node, Qt::Key_F);
	QVERIFY(keyed->full_screen_wanted());
}

/*
 * The strips' column gives back what it took (the review of 2026-12-24):
 * a file dragged over a lone track brings the column with its preview,
 * the window growing to the right -- a drag and drop's target is not
 * moved under it; the drag gone, the window is where it was, its right
 * edge no further -- each time, not walking right. A
 * track arriving as a lane of its own comes with its strip as it comes:
 * muted where it was, it is heard here. The margins' covers, zoomed, take
 * a press themselves rather than passing it to a track under them.
 */
void embed_test::the_strips_column_gives_back_what_it_took() {
	const as_for_a_mouse mouse;
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("over.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 20));
	}
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	a_state.duration_us = 60000000;
	snurra_tile *a = node.add_tile(a_state);
	node.move(100, 100);   /* room on the screen to either side */
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 3000);
	QTest::qWait(300);
	const QRect before = node.geometry();
	QRect after_first;
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(path) });
	for (int round = 0; round < 2; ++round) {
		const QPoint at(a->geometry().center().x(), node.height() - 4);
		QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &enter);
		QDragMoveEvent move(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &move);
		QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 1, 3000);
		/* A drag and drop's: not moved under it. */
		QCOMPARE(node.geometry().left(), before.left());
		QDragLeaveEvent leave;
		QCoreApplication::sendEvent(&node, &leave);
		QTRY_VERIFY_WITH_TIMEOUT(lane_strips(&node).isEmpty(), 3000);
		QTest::qWait(200);
		/* Its left edge back, its right no further than it was -- the
		 * preview given up may fit it narrower -- and the same each time. */
		QVERIFY2(node.geometry().right() <= before.right() + 2 && std::abs(node.geometry().left() - before.left()) <= 2
		                 && (round == 0 || node.geometry() == after_first),
		         qPrintable(QStringLiteral("round %1: %2..%3, was %4..%5").arg(round).arg(node.geometry().left()).arg(node.geometry().right())
		                            .arg(before.left()).arg(before.right())));
		after_first = node.geometry();
	}
	/* A track muted where it was, joining as a lane: heard here. */
	snurra_tile_state muted;
	muted.source = path;
	muted.duration_us = 20000000;
	muted.sampled_at_us = snurra_clock_us();
	muted.lane_muted = true;
	muted.lane_level = 30;
	QLocalSocket giver;
	giver.connectToServer(node.socket_path());
	QVERIFY(giver.waitForConnected(2000));
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("strip-test");
	offer.states << muted;
	giver.write(snurra_wire::encode(offer));
	giver.flush();
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	snurra_tile *came = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a) came = one;
	QVERIFY(came);
	QVERIFY(!came->lane_muted() && came->lane_level() == 100);
	QCOMPARE(came->deck()->mix(), 1.0f);
	/* Zoomed: the cover over the left margin is what a press there finds. */
	QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTest::keyClick(&node, Qt::Key_1, Qt::ControlModifier);
	QTest::keyClick(&node, Qt::Key_3, Qt::ControlModifier);
	QWidget *cover = nullptr;
	for (QWidget *one : node.findChildren<QWidget *>(QStringLiteral("snurra-margin-cover")))
		if (one->isVisible() && one->width() > 0 && (!cover || one->x() < cover->x())) cover = one;
	QVERIFY(cover);
	QCOMPARE(node.childAt(cover->geometry().center()), cover);
}

void embed_test::a_file_dragged_over_a_player_is_shown_where_it_will_land() {
	QTemporaryDir dir;
	auto file_of = [&](const QString &name, int seconds) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav(48000 * seconds));
		return path;
	};
	const QString a_path = file_of(QStringLiteral("a.wav"), 60), b_path = file_of(QStringLiteral("dropped.wav"), 20);
	snurra_node node;
	snurra_tile_state a_state;
	a_state.source = a_path;
	a_state.duration_us = 60000000;
	a_state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(a_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 5000);
	QTest::qWait(300);
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(b_path) });
	/* Below A, where a drop adds: a fifth of the window from its bottom. */
	const QPoint at(a->geometry().left() + a->width() / 3, node.height() - 4);
	QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &enter);
	QDragMoveEvent move(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &move);
	QLabel *shown = node.findChild<QLabel *>(QStringLiteral("snurra-join-preview"));
	QVERIFY(shown && shown->isVisible());
	/* As it stands once the window has fitted itself to it. */
	QRect place = shown->geometry();
	for (int still = 0, i = 0; still < 6 && i < 60; ++i) {
		QTest::qWait(50);
		still = shown->geometry() == place ? still + 1 : 0;
		place = shown->geometry();
	}
	QCOMPARE(shown->text(), QStringLiteral("dropped"));
	QVERIFY(place.top() > a->geometry().bottom());
	const double per_px = 60.0 / a->width();
	QVERIFY2(std::abs(place.width() * per_px - 20) < 1.0, qPrintable(QString::number(place.width() * per_px)));
	QDropEvent drop(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &drop);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	snurra_tile *came = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a && one->state().source == b_path) came = one;
	QVERIFY(came);
	QVERIFY(!shown->isVisible());
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(came->geometry().left() - place.left()) <= 6 && std::abs(came->geometry().width() - place.width()) <= 6
	                                  && std::abs(came->geometry().top() - place.top()) <= 8,
	                          qPrintable(QStringLiteral("came at %1,%2 %3x%4, shown at %5,%6 %7x%8")
	                                             .arg(came->geometry().x()).arg(came->geometry().y()).arg(came->geometry().width()).arg(came->geometry().height())
	                                             .arg(place.x()).arg(place.y()).arg(place.width()).arg(place.height())),
	                          3000);
	/* Over a track's middle: that track is taken, outlined; no lane. */
	const QPoint over = came->geometry().center();
	QDragMoveEvent on_it(over, Qt::CopyAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &on_it);
	QVERIFY(!shown->isVisible());
	QDragLeaveEvent leave;
	QCoreApplication::sendEvent(&node, &leave);
}

/*
 * One rule for where a lane comes in (2026-12-24): the time under the
 * pointer, let go below the window the time it is over, past its right the
 * timeline's end, before its left the start. The old snap's right-or-below
 * sent one let go below to the start and one beside to the end, whatever
 * it was over.
 */
void embed_test::a_track_let_go_outside_a_window_comes_in_at_the_time_it_is_over() {
	QTemporaryDir dir;
	auto wav = [&dir](const char *name, int seconds) {
		QFile file(dir.filePath(QLatin1String(name)));
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav(48000 * seconds));
		return file.fileName();
	};
	const QString a_path = wav("a.wav", 20);
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile_state a_state;
	a_state.source = a_path;
	a_state.duration_us = 20000000;
	a_state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(a_state);
	node.move(300, 100);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 5000);
	QTest::qWait(200);
	int count = 1;
	auto let_go = [&](const char *name, const QPoint &local) -> qint64 {
		snurra_tile_state b;
		b.source = wav(name, 4);
		b.duration_us = 4000000;
		b.sampled_at_us = snurra_clock_us();
		QLocalSocket giver;
		giver.connectToServer(node.socket_path());
		if (!giver.waitForConnected(2000)) return -2;
		snurra_wire::message offer;
		offer.type = snurra_wire::OFFER;
		offer.token = QString::fromLatin1(name);
		offer.states << b;
		offer.frame = QRect(node.mapToGlobal(local), QSize(1, 1));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		++count;
		if (!QTest::qWaitFor([&] { return node.tile_count() == count; }, 3000)) return -3;
		for (snurra_tile *one : node.findChildren<snurra_tile *>())
			if (one->state().source == b.source) return one->lane_start_us();
		return -4;
	};
	const int x = a->geometry().left() + a->geometry().width() / 4;
	const qint64 expected = qint64(snurra_frames_to_us(node.time_at_x(x), 48000));
	const qint64 below = let_go("below.wav", QPoint(x, node.height() + 40));
	QVERIFY2(qAbs(below - expected) < 300000, qPrintable(QStringLiteral("let go below at %1 us, over %2 us").arg(below).arg(expected)));
	QVERIFY(expected > 2000000);   /* a quarter in, not the start */
	const qint64 right = let_go("right.wav", QPoint(node.width() + 40, a->geometry().center().y()));
	QVERIFY2(right >= 19000000, qPrintable(QStringLiteral("let go past the right at %1 us").arg(right)));
	const qint64 left = let_go("left.wav", QPoint(-40, a->geometry().center().y()));
	QCOMPARE(left, qint64(0));
}

/*
 * A window at the screen's left edge, a window dragged over it (sec 3b,
 * "A strip at each lane's left"): the strips' column coming with the
 * preview stands past the edge rather than move the lanes right under the
 * pointer; given up, the window stands where it stood; let go, the second
 * lane in, the column is on the screen again, nothing pointed at then.
 */
void embed_test::at_the_screens_left_edge_the_strips_leave_the_lanes_where_they_are() {
	QTemporaryDir dir;
	QStringList paths;
	for (int i = 0; i < 2; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * (i == 0 ? 40 : 15), [i](int at) { return int(6000 * std::sin(at * 0.01 * (i + 1))); }));
	}
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile_state a_state;
	a_state.source = paths.at(0);
	a_state.duration_us = 40000000;
	a_state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(a_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.move(node.screen()->availableGeometry().left() + (node.x() - node.frameGeometry().x()), 100);
	QTRY_COMPARE_WITH_TIMEOUT(node.frameGeometry().left(), node.screen()->availableGeometry().left(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0, 5000);
	QTest::qWait(300);
	QWidget *column = node.findChild<QWidget *>(QStringLiteral("snurra-strip-room"));
	QVERIFY(column && column->isHidden());
	const int a_left = a->mapToGlobal(QPoint()).x();
	const QRect before = node.geometry();
	snurra_tile_state b;
	b.source = paths.at(1);
	b.duration_us = 15000000;
	b.sampled_at_us = snurra_clock_us();
	snurra_wire::message preview;
	preview.type = snurra_wire::PREVIEW;
	preview.path = QStringLiteral("/nowhere");
	preview.states << b;
	preview.frame = QRect(node.mapToGlobal(QPoint(a->geometry().left() + a->width() / 4, a->geometry().center().y())), QSize(1, 1));
	QLocalSocket giver;
	giver.connectToServer(node.socket_path());
	QVERIFY(giver.waitForConnected(2000));
	giver.write(snurra_wire::encode(preview));
	giver.flush();
	QTRY_VERIFY_WITH_TIMEOUT(!column->isHidden(), 3000);
	QTest::qWait(300);
	QVERIFY2(std::abs(a->mapToGlobal(QPoint()).x() - a_left) <= 1,
	         qPrintable(QStringLiteral("A at %1 on the screen, was at %2; the column %3 wide").arg(a->mapToGlobal(QPoint()).x()).arg(a_left).arg(column->width())));
	/* Given up: where it stood. */
	snurra_wire::message gone;
	gone.type = snurra_wire::PREVIEW;
	gone.path = preview.path;
	giver.write(snurra_wire::encode(gone));
	giver.flush();
	QTRY_VERIFY_WITH_TIMEOUT(column->isHidden(), 3000);
	QTRY_COMPARE_WITH_TIMEOUT(node.geometry().topLeft(), before.topLeft(), 3000);
	QCOMPARE(a->mapToGlobal(QPoint()).x(), a_left);
	/* Shown again and let go: the column on the screen, beside two lanes. */
	giver.write(snurra_wire::encode(preview));
	giver.flush();
	QTRY_VERIFY_WITH_TIMEOUT(!column->isHidden(), 3000);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("left-edge");
	offer.states << b;
	offer.frame = preview.frame;
	giver.write(snurra_wire::encode(offer));
	giver.flush();
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QTRY_VERIFY2_WITH_TIMEOUT(node.frameGeometry().left() >= node.screen()->availableGeometry().left(),
	                          qPrintable(QStringLiteral("the window at %1").arg(node.frameGeometry().left())), 3000);
	QVERIFY(column->mapToGlobal(QPoint()).x() >= node.screen()->availableGeometry().left());
}

/*
 * A window dragged over a player is shown there before it is let go (the
 * holder, 2026-12-23: "the initial view before dropping the other process
 * should show where the waveform is going to end up and exactly what it
 * would look like. So almost nothing changes after it is dropped"): B,
 * 125 BPM and 20 s, over A's window -- the window as wide as it will be
 * with B, B below A from a beat of A's by the pointer, as long as its 20 s
 * last at A's tempo. Then let go there, B's tile is where its preview
 * was; and a preview that ends gives the window back as it was.
 */
void embed_test::a_window_dragged_over_a_player_is_shown_where_it_will_land() {
	QTemporaryDir dir;
	auto clicks = [&](const QString &name, int period, int seconds) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav_of(48000 * seconds, [period](int i) { return i % period < 96 ? 20000 : 0; }));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ double(period), 0, 10, 48000 });
		return path;
	};
	const QString a_path = clicks(QStringLiteral("a.wav"), 24000, 60), b_path = clicks(QStringLiteral("b.wav"), 23040, 20);
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile_state a_state;
	a_state.source = a_path;
	a_state.duration_us = 60000000;
	a_state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(a_state);
	/* As a window stands by itself: fitted to its timeline, not to a
	 * width a hand gave it -- and off the screen's left edge, so the
	 * lanes' strips, coming with the preview, grow it to the left and
	 * leave A under the pointer (at the edge A moves right by them). */
	node.move(500, 100);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid() && a->length_frames() > 0, 5000);
	QTest::qWait(300);
	const int x = a->geometry().left() + int(std::lround(10.1 / 60 * (a->geometry().width() - 1)));
	snurra_tile_state b;
	b.source = b_path;
	b.duration_us = 20000000;
	b.sampled_at_us = snurra_clock_us();
	snurra_wire::message preview;
	preview.type = snurra_wire::PREVIEW;
	preview.path = QStringLiteral("/nowhere");
	preview.states << b;
	preview.frame = QRect(node.mapToGlobal(QPoint(x, a->geometry().center().y())), QSize(1, 1));
	{
		QImage picture(200, 50, QImage::Format_RGB32);
		picture.fill(Qt::red);
		QBuffer png(&preview.image);
		png.open(QIODevice::WriteOnly);
		picture.save(&png, "PNG");
	}
	QLocalSocket giver;
	giver.connectToServer(node.socket_path());
	QVERIFY(giver.waitForConnected(2000));
	snurra_wire::message gone;
	gone.type = snurra_wire::PREVIEW;
	gone.path = preview.path;
	/* Once shown and gone, as a window stands once it has fitted itself
	 * to its timeline: what it comes back to. */
	giver.write(snurra_wire::encode(preview));
	giver.write(snurra_wire::encode(gone));
	giver.flush();
	QTest::qWait(500);
	const int height_before = node.height();
	const QRect a_place = a->geometry();
	giver.write(snurra_wire::encode(preview));
	giver.flush();
	QLabel *shown = nullptr;
	QTRY_VERIFY_WITH_TIMEOUT((shown = node.findChild<QLabel *>(QStringLiteral("snurra-join-preview"))) && shown->isVisible(), 3000);
	const QRect place = shown->geometry();
	/* The window as wide as it will be with B: A at that scale already. */
	const QRect a_now = a->geometry();
	const double per_px = 60.0 / a_now.width();
	qInfo("previewed at %d,%d %dx%d; A %d,%d %dx%d", place.x(), place.y(), place.width(), place.height(), a_place.x(), a_place.y(), a_place.width(),
	      a_place.height());
	/* From a beat of A's (every half second), within half a beat of the
	 * time the pointer is over at that scale. */
	const double starts = (place.left() - a_now.left()) * per_px, pointed = (node.mapFromGlobal(preview.frame.topLeft()).x() - a_now.left()) * per_px;
	QVERIFY2(std::abs(starts - pointed) < 0.25 + 2 * per_px, qPrintable(QStringLiteral("from %1 s, the pointer over %2 s").arg(starts).arg(pointed)));
	QVERIFY2(std::abs(starts * 2 - std::round(starts * 2)) < 2 * 2 * per_px, qPrintable(QStringLiteral("from %1 s").arg(starts)));
	QVERIFY2(std::abs(place.width() * per_px - 20.0 / 0.96) < 0.8, qPrintable(QString::number(place.width() * per_px)));
	QVERIFY(place.top() > a_now.bottom());
	QVERIFY2(place.bottom() < node.height(), qPrintable(QStringLiteral("%1 of %2").arg(place.bottom()).arg(node.height())));   /* room for it */
	QVERIFY(!shown->pixmap().isNull());
	/* It goes: the room given back. */
	giver.write(snurra_wire::encode(gone));
	giver.flush();
	/* Within a few pixels: the window's fit to its timeline settles so. */
	QTRY_VERIFY2_WITH_TIMEOUT(!shown->isVisible() && std::abs(node.height() - height_before) <= 4 && std::abs(a->width() - a_place.width()) <= 8,
	                          qPrintable(QStringLiteral("%1 high (was %2), A %3 wide (was %4)").arg(node.height()).arg(height_before).arg(a->width()).arg(a_place.width())),
	                          3000);
	/* Shown again, and let go there: B is where it was shown. */
	giver.write(snurra_wire::encode(preview));
	giver.flush();
	QTRY_VERIFY_WITH_TIMEOUT(shown->isVisible(), 3000);
	QTest::qWait(200);
	const QRect last = shown->geometry();   /* the preview as it stands when let go */
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("preview-test");
	offer.states << b;
	offer.frame = preview.frame;
	giver.write(snurra_wire::encode(offer));
	giver.flush();
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	snurra_tile *came = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a && one->state().source == b_path) came = one;
	QVERIFY(came);
	QTest::qWait(2000);

	QTRY_VERIFY_WITH_TIMEOUT(std::abs(came->tempo() - 0.96f) < 0.001f, 5000);
	/* Within a few pixels: the window's least width, a little other with
	 * the track in it than reckoned before. */
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(came->geometry().left() - last.left()) <= 6 && std::abs(came->geometry().width() - last.width()) <= 6
	                                  && std::abs(came->geometry().top() - last.top()) <= 8,
	                          qPrintable(QStringLiteral("came at %1,%2 %3x%4, shown at %5,%6 %7x%8")
	                                             .arg(came->geometry().x()).arg(came->geometry().y()).arg(came->geometry().width()).arg(came->geometry().height())
	                                             .arg(last.x()).arg(last.y()).arg(last.width()).arg(last.height())),
	                          5000);
	QVERIFY(!shown->isVisible());
}

/*
 * Lanes in time (the holder, 2026-12-23: "the tracks aren't exactly
 * playing aligned"): A clicks at 120 BPM, B at 125, put in as a lane four
 * seconds in, as a drop or the library's play puts one. It comes in on a
 * beat of A, and plays at A's tempo, so its clicks stay on A's all the
 * way -- in what goes out, within a few milliseconds. Its first beat on
 * one of A's and its tempo left, they part by a beat in 25 s.
 */
void embed_test::a_lane_put_in_plays_in_time_with_the_one_it_comes_in_on() {
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	auto clicks = [&](const QString &name, int period, double hz) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav_of(48000 * 30, [period, hz](int i) {
			const int into = i % period;
			return into < 96 ? int(20000 * std::sin(2 * M_PI * hz * into / 48000.0)) : 0;
		}));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ double(period), 0, 10, 48000 });
		return path;
	};
	const QString a_path = clicks(QStringLiteral("a.wav"), 24000, 1000), b_path = clicks(QStringLiteral("b.wav"), 23040, 6000);
	QVERIFY(!a_path.isEmpty() && !b_path.isEmpty());
	snurra_node node;
	snurra_tile_state state;
	state.source = a_path;
	state.duration_us = 30000000;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *a = node.add_tile(state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid() && a->length_frames() > 0, 5000);
	/* In 4.1 s: off A's beats by a tenth, which the snap takes away. */
	node.add_lanes({ b_path }, 4100 * 48);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	snurra_tile *b = nullptr;
	for (snurra_tile *one : node.findChildren<snurra_tile *>())
		if (one != a && one->state().source == b_path) b = one;
	QVERIFY(b);
	QTRY_VERIFY_WITH_TIMEOUT(b->beats().valid() && b->lane_start_us() != 4100000, 5000);
	qInfo("B in at %.3f s, tempo %.4f", double(b->lane_start_us()) / 1e6, double(b->tempo()));
	a->request_playing(true);
	QTest::qWait(14000);
	a->request_playing(false);
	QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
	QVERIFY(file.open(QIODevice::ReadOnly));
	const QByteArray all = file.readAll();
	std::vector<float> left;
	for (qsizetype at = 0; at + 12 <= all.size();) {
		int32_t frames = 0;
		std::memcpy(&frames, all.constData() + at + 8, 4);
		const qsizetype size = 12 + qsizetype(frames) * 8;
		if (at + size > all.size()) break;
		const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
		for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
		at += size;
	}
	/* Each click's onset by its band: a Goertzel's power over 1 ms windows. */
	auto onsets = [&left](double hz) {
		std::vector<double> at;
		const int n = 48;
		const double c = 2 * std::cos(2 * M_PI * hz / 48000);
		double last = -1;
		for (size_t from = 0; from + n <= left.size(); from += n) {
			double s1 = 0, s2 = 0;
			for (size_t i = from; i < from + n; ++i) {
				const double v = left[i] + c * s1 - s2;
				s2 = s1;
				s1 = v;
			}
			const double power = s1 * s1 + s2 * s2 - c * s1 * s2;
			const double t = double(from) / 48000;
			if (power > 5 && (last < 0 || t - last > 0.2)) {
				at.push_back(t);
				last = t;
			}
		}
		return at;
	};
	const std::vector<double> as = onsets(1000), bs = onsets(6000);
	QVERIFY2(as.size() > 20 && bs.size() > 15, qPrintable(QStringLiteral("%1 and %2 clicks").arg(as.size()).arg(bs.size())));
	double worst = 0;
	QStringList said;
	for (double t : bs) {
		double nearest = 1e9;
		for (double u : as) nearest = std::abs(t - u) < std::abs(nearest) ? t - u : nearest;
		worst = std::max(worst, std::abs(nearest));
		if (said.size() < 30) said << QString::number(nearest * 1000, 'f', 1);
	}
	qInfo("B's clicks from A's, ms: %s", qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(worst < 0.004, qPrintable(QStringLiteral("at worst %1 ms: %2").arg(worst * 1000).arg(said.join(QLatin1Char(' ')))));
}

/*
 * A track pulled out of a window (the evaluation of 2026-12-23): the
 * panel that was out on it stays out on another of the window it left;
 * and where it comes alone into a window of its own, it begins at that
 * timeline's start, not at the "+0:43.0" it came in at in the other.
 */
void embed_test::a_track_pulled_out_leaves_the_panel_and_starts_at_its_start() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.controls = true;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->controls(), 2000);
	emit a->close_requested(a);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 1, 2000);
	QVERIFY2(b->controls(), "the window it left has no panel");

	snurra_node alone;
	QVERIFY(alone.listen());
	snurra_tile_state late = placed(QStringLiteral("late"), 3, 0);
	late.lane_start_us = 43000000;
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("pulled-out");
	offer.states << late;
	QLocalSocket giver;
	giver.connectToServer(alone.socket_path());
	QVERIFY(giver.waitForConnected(2000));
	giver.write(snurra_wire::encode(offer));
	giver.flush();
	QTRY_COMPARE_WITH_TIMEOUT(alone.tile_count(), 1, 3000);
	QCOMPARE(alone.findChildren<snurra_tile *>().first()->lane_start_us(), qint64(0));
}

/*
 * A crossfade's other lane (the evaluation of 2026-12-23): A on top and C
 * under it both sound where B, below them, comes in at 20 s; B's fade in
 * crosses C, the nearest above, and leaves A as it was. B's lane moved 5 s
 * on, C's fade moves with it -- full again where it fell before.
 */
void embed_test::a_crossfade_takes_the_nearest_lane_and_moves_with_its_own() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0), c_state = placed(QStringLiteral("c"), 1, 0), b_state = placed(QStringLiteral("b"), 2, 0);
	a_state.duration_us = c_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *c = node.add_tile(c_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0 && c->length_frames() > 0, 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);
	auto gain_at = [](const QList<QPair<qint64, float>> &points, qint64 us) {
		if (points.isEmpty()) return 1.0;
		if (us <= points.first().first) return double(points.first().second);
		for (int i = 1; i < points.size(); ++i)
			if (us <= points.at(i).first) {
				const double t = double(us - points.at(i - 1).first) / double(std::max<qint64>(1, points.at(i).first - points.at(i - 1).first));
				return points.at(i - 1).second + t * (points.at(i).second - points.at(i - 1).second);
			}
		return double(points.last().second);
	};
	const QPointF from(3, 4), to(0.25 * wave->width(), 4);
	QMouseEvent press(QEvent::MouseButtonPress, from, wave->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(wave, &press);
	QMouseEvent move(QEvent::MouseMove, to, wave->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(wave, &move);
	QMouseEvent release(QEvent::MouseButtonRelease, to, wave->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, {});
	QCoreApplication::sendEvent(wave, &release);
	QVERIFY(a->envelope().isEmpty());   /* the top lane left as it was */
	QVERIFY2(std::abs(gain_at(c->envelope(), 22500000) - std::cos(M_PI / 4)) < 0.05, qPrintable(QString::number(gain_at(c->envelope(), 22500000))));
	/* B's lane on by 5 s: C falls from 25 s now, and is full at 22.5. */
	{
		/* Ctrl and Shift: where it is put, 5 s at the timeline's scale. */
		const double px = 5.0 * b->width() / 20.0;
		const QPoint global = wave->mapToGlobal(QPoint(wave->width() / 2, wave->height() / 2));
		auto ctrl = [&](QEvent::Type type, double dx) {
			const QPointF g(global.x() + dx, global.y());
			QMouseEvent event(type, wave->mapFromGlobal(g), g, Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
			                  Qt::ControlModifier | Qt::ShiftModifier);
			QCoreApplication::sendEvent(wave, &event);
		};
		ctrl(QEvent::MouseButtonPress, 0);
		ctrl(QEvent::MouseMove, px);
		ctrl(QEvent::MouseButtonRelease, px);
	}
	QVERIFY2(std::abs(b->lane_start_us() - 25000000) < 300000, qPrintable(QString::number(b->lane_start_us())));
	QVERIFY2(std::abs(gain_at(c->envelope(), 22500000) - 1) < 0.01, qPrintable(QString::number(gain_at(c->envelope(), 22500000))));
	QVERIFY2(std::abs(gain_at(c->envelope(), 27500000) - std::cos(M_PI / 4)) < 0.05, qPrintable(QString::number(gain_at(c->envelope(), 27500000))));
	QVERIFY(a->envelope().isEmpty());
}

/*
 * Fades by hand (the holder, 2026-12-23: "No way to do envelopes and
 * crossfades"): each track of a window has a handle at its top corners.
 * B, a lane coming in 20 s into A, its fade in pulled a quarter of the
 * way: B rises from silence over 5 s, and A, sounding there, falls to it
 * over the same 5 s and stays down; B's fade out pulled in at its end;
 * the fade in pushed back to nothing gives A its level back.
 */
void embed_test::a_fade_handle_fades_a_lane_and_crosses_the_one_under_it() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	b_state.lane_start_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	QTRY_VERIFY_WITH_TIMEOUT(wave->hasMouseTracking(), 2000);   /* its handles shown */
	auto pull = [&](QPointF from, double to_x) {
		const QPointF to(to_x, from.y());
		QMouseEvent press(QEvent::MouseButtonPress, from, wave->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, {});
		QCoreApplication::sendEvent(wave, &press);
		QMouseEvent move(QEvent::MouseMove, to, wave->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, {});
		QCoreApplication::sendEvent(wave, &move);
		QMouseEvent release(QEvent::MouseButtonRelease, to, wave->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, {});
		QCoreApplication::sendEvent(wave, &release);
	};
	auto gain_at = [](const QList<QPair<qint64, float>> &points, qint64 us) {
		if (points.isEmpty()) return 1.0;
		if (us <= points.first().first) return double(points.first().second);
		for (int i = 1; i < points.size(); ++i)
			if (us <= points.at(i).first) {
				const double t = double(us - points.at(i - 1).first) / double(std::max<qint64>(1, points.at(i).first - points.at(i - 1).first));
				return points.at(i - 1).second + t * (points.at(i).second - points.at(i - 1).second);
			}
		return double(points.last().second);
	};
	const int w = wave->width();
	pull(QPointF(3, 4), 0.25 * w);
	const qint64 fade = qint64(0.25 * 20000000);
	QVERIFY2(std::abs(gain_at(b->envelope(), 0)) < 0.01, qPrintable(QString::number(gain_at(b->envelope(), 0))));
	QVERIFY(std::abs(gain_at(b->envelope(), fade + 100000) - 1) < 0.01);
	QVERIFY(std::abs(gain_at(b->envelope(), fade / 2) - std::sin(M_PI / 4)) < 0.05);
	/* A, under it: full before, falling over the same five seconds, down after. */
	QVERIFY(std::abs(gain_at(a->envelope(), 19000000) - 1) < 0.01);
	QVERIFY2(std::abs(gain_at(a->envelope(), 20000000 + fade / 2) - std::cos(M_PI / 4)) < 0.05, qPrintable(QString::number(gain_at(a->envelope(), 22500000))));
	QVERIFY(gain_at(a->envelope(), 20000000 + fade + 100000) < 0.01);
	QVERIFY(gain_at(a->envelope(), 50000000) < 0.01);
	/* B's fade out, its last tenth. */
	pull(QPointF(w - 3, 4), 0.9 * w);
	QVERIFY(std::abs(gain_at(b->envelope(), 17000000) - 1) < 0.01);
	QVERIFY(gain_at(b->envelope(), 20000000) < 0.01);
	QVERIFY(std::abs(gain_at(b->envelope(), fade / 2) - std::sin(M_PI / 4)) < 0.05);   /* the fade in kept */
	/* The fade in pushed back to nothing: A as it was. */
	pull(QPointF(0.25 * w, 4), 0);
	QVERIFY(std::abs(gain_at(b->envelope(), 0) - 1) < 0.01);
	QVERIFY(std::abs(gain_at(a->envelope(), 30000000) - 1) < 0.01);
}

/*
 * A lane dragged along the timeline moves with the pointer as it goes
 * (the holder, 2026-12-23: "when dragging tracks against each other it
 * doesn't show anything while dragging"): its tile is where the pointer
 * has taken it before the release, the pointer and the waveform keep
 * together however the layout moves it under them, and the release keeps
 * where it was let go.
 */
void embed_test::a_lane_moves_with_the_pointer_as_it_is_dragged() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 60000000;
	b_state.duration_us = 20000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(900, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(b->width() > 0 && b->width() < a->width(), 3000);
	QWidget *wave = waveform_of(b);
	QVERIFY(wave);
	const int x_before = b->mapTo(&node, QPoint(0, 0)).x();
	/* The timeline's scale: B's twenty seconds over its width. */
	const double us_a_pixel = 20000000.0 / b->width();
	const QPointF from(wave->width() / 2.0, wave->height() / 2.0);
	const QPoint global_from = wave->mapToGlobal(from).toPoint();
	auto send = [&](QEvent::Type type, int dx) {
		const QPoint global = global_from + QPoint(dx, 0);
		const QPointF local = wave->mapFromGlobal(QPointF(global));
		QMouseEvent event(type, local, QPointF(global), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier | Qt::ShiftModifier);
		QCoreApplication::sendEvent(wave, &event);
	};
	send(QEvent::MouseButtonPress, 0);
	/* Along by 40 pixels at a time, the event loop let run between. */
	for (int dx = 40; dx <= 200; dx += 40) {
		send(QEvent::MouseMove, dx);
		QTest::qWait(30);
	}
	const qint64 held = b->lane_start_us();
	QVERIFY2(std::abs(held - 200 * us_a_pixel) < 3 * us_a_pixel, qPrintable(QStringLiteral("%1 us for 200 px").arg(held)));
	/* Shown where it is, before the release. */
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(b->mapTo(&node, QPoint(0, 0)).x() - x_before - 200) <= 3,
	                          qPrintable(QStringLiteral("at %1, from %2").arg(b->mapTo(&node, QPoint(0, 0)).x()).arg(x_before)), 2000);
	/* The pointer where it was, the waveform moved under it: no further. */
	send(QEvent::MouseMove, 200);
	QTest::qWait(30);
	QCOMPARE(b->lane_start_us(), held);
	send(QEvent::MouseButtonRelease, 200);
	QCOMPARE(b->lane_start_us(), held);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(b->mapTo(&node, QPoint(0, 0)).x() - x_before - 200) <= 3, 2000);
}

/*
 * Connecting on the beat (the holder, 2026-11-18): B after A in one lane,
 * both 60 s at 120 BPM, B's first beat 0.1 s in. B's waveform dragged
 * with Ctrl comes in where it is put, its first beat moved onto the
 * nearest of A's; with Shift exactly where it is put. Kept by a handover.
 */
void embed_test::a_trains_next_tile_dragged_comes_in_on_the_beat() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 0, 1);
	a_state.duration_us = b_state.duration_us = 60000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.resize(1000, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	const int rate = a->deck()->rate();
	a->set_beats(snurra_beat_grid{ rate * 0.5, 0, 2, rate });
	b->set_beats(snurra_beat_grid{ rate * 0.5, rate * 0.1, 2, rate });
	QCOMPARE(b->state().overlap_us, qint64(-1));   /* the train's own until dragged */
	QWidget *wave_b = waveform_of(b);
	QVERIFY(wave_b);
	auto drag = [&](qint64 by_us, Qt::KeyboardModifiers held) {
		/* The waveform's own scale: its track over its width. */
		const int w = wave_b->width();
		const QPointF from(w / 2.0, wave_b->height() / 2.0);
		const QPointF to = from + QPointF(double(by_us) / 60000000.0 * w, 0);
		QMouseEvent press(QEvent::MouseButtonPress, from, wave_b->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave_b, &press);
		QMouseEvent move(QEvent::MouseMove, to, wave_b->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave_b, &move);
		QMouseEvent release(QEvent::MouseButtonRelease, to, wave_b->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, held);
		QCoreApplication::sendEvent(wave_b, &release);
		return qint64(60000000.0 / w) + 1;   /* a pixel's time */
	};
	/* B's first beat, as a time in A: A's length less the overlap, plus
	 * B's first beat; a beat of A is a multiple of 0.5 s. */
	auto off_beat_us = [&] {
		const double at = 60.0 - b->state().overlap_us / 1e6 + 0.1;
		return std::abs(at / 0.5 - std::round(at / 0.5)) * 500000;
	};
	/* Dragged 4.13 s earlier than it came in by itself -- not a whole
	 * number of beats from where it was, which was on one: a longer crossing. */
	drag(-4130000, Qt::ControlModifier);
	QVERIFY2(b->state().overlap_us > 5000000, qPrintable(QString::number(b->state().overlap_us)));
	QVERIFY2(off_beat_us() < 25, qPrintable(QStringLiteral("%1 us off the beat").arg(off_beat_us())));
	const qint64 snapped = b->state().overlap_us;
	/* With Shift, where it is put: 0.13 s later is not on a beat. */
	const qint64 pixel_us = drag(130000, Qt::ControlModifier | Qt::ShiftModifier);
	QVERIFY2(std::abs(b->state().overlap_us - (snapped - 130000)) <= pixel_us,
	         qPrintable(QStringLiteral("%1, not %2").arg(b->state().overlap_us).arg(snapped - 130000)));
	QVERIFY(off_beat_us() > 25);
	/* Kept by a handover. */
	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << b->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.overlap_us, b->state().overlap_us);
	/* And the lane, Ctrl-dragged on its first tile, still moves as a lane. */
	QWidget *wave_a = waveform_of(a);
	const int wa = wave_a->width();
	const QPointF from(wa / 2.0, wave_a->height() / 2.0), to = from + QPointF(wa / 6.0, 0);
	QMouseEvent press(QEvent::MouseButtonPress, from, wave_a->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier);
	QCoreApplication::sendEvent(wave_a, &press);
	QMouseEvent move(QEvent::MouseMove, to, wave_a->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::ControlModifier);
	QCoreApplication::sendEvent(wave_a, &move);
	QMouseEvent release(QEvent::MouseButtonRelease, to, wave_a->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, Qt::ControlModifier);
	QCoreApplication::sendEvent(wave_a, &release);
	QVERIFY2(a->lane_start_us() > 5000000, qPrintable(QString::number(a->lane_start_us())));
}

/*
 * A train's head Ctrl-dragged along the timeline (the evaluation of
 * 2026-12-24: "the next tile jumps"): the lane is the train, so its later
 * tiles move with it, by as much, crossing as they did -- on the screen
 * while the pointer moves and in time once let go. A lane below keeps
 * the timeline from starting where the train does.
 */
void embed_test::a_trains_head_dragged_takes_the_train_with_it() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 0, 1);
	snurra_tile_state c_state = placed(QStringLiteral("c"), 1, 0);
	a_state.duration_us = 40000000;
	b_state.duration_us = 30000000;
	c_state.duration_us = 20000000;
	c_state.lane_start_us = 5000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	snurra_tile *c = node.add_tile(c_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0 && c->length_frames() > 0, 3000);
	const int rate = a->deck()->rate();
	a->set_beats(snurra_beat_grid{ rate * 0.5, rate * 0.05, 2, rate });
	b->set_beats(snurra_beat_grid{ rate * 0.5, rate * 0.1, 2, rate });
	c->set_beats(snurra_beat_grid{ rate * 0.5, 0, 2, rate });
	QTest::qWait(300);   /* laid out with its beats */
	QWidget *wave_a = waveform_of(a);
	QVERIFY(wave_a);
	auto left_of = [&node](QWidget *tile) { return tile->mapTo(&node, QPoint(0, 0)).x(); };
	const int a_x = left_of(a), b_x = left_of(b), b_w = b->width();
	const qint64 overlap_us = b->state().overlap_us;
	/* The timeline's scale: C's twenty seconds over its width. */
	const double us_a_pixel = 20000000.0 / c->width();
	const QPointF from(wave_a->width() / 2.0, wave_a->height() / 2.0);
	const QPoint global_from = wave_a->mapToGlobal(from).toPoint();
	auto send = [&](QEvent::Type type, int dx) {
		const QPoint global = global_from + QPoint(dx, 0);
		const QPointF local = wave_a->mapFromGlobal(QPointF(global));
		QMouseEvent event(type, local, QPointF(global), Qt::LeftButton, type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                  Qt::ControlModifier);
		QCoreApplication::sendEvent(wave_a, &event);
	};
	send(QEvent::MouseButtonPress, 0);
	for (int dx = 20; dx <= 100; dx += 20) {
		send(QEvent::MouseMove, dx);
		/* As the pointer goes, A with it and B with A: no jump on the
		 * screen. Laid out by the event loop, which under load took
		 * longer than a fixed 30 ms: waited for, not slept. */
		QTRY_VERIFY2_WITH_TIMEOUT(std::abs(left_of(a) - a_x - dx) <= 3,
		                          qPrintable(QStringLiteral("at %1 px: A moved %2").arg(dx).arg(left_of(a) - a_x)), 2000);
		const int moved = left_of(a) - a_x;
		QVERIFY2(std::abs(left_of(b) - b_x - moved) <= 3 && std::abs(b->width() - b_w) <= 3,
		         qPrintable(QStringLiteral("at %1 px: A moved %2, B moved %3, B %4 px wide, was %5")
		                            .arg(dx).arg(moved).arg(left_of(b) - b_x).arg(b->width()).arg(b_w)));
	}
	send(QEvent::MouseButtonRelease, 100);
	QTest::qWait(300);
	const int moved = left_of(a) - a_x;
	QVERIFY2(moved > 50, qPrintable(QString::number(moved)));
	QVERIFY2(std::abs(left_of(b) - b_x - moved) <= 3 && std::abs(b->width() - b_w) <= 3,
	         qPrintable(QStringLiteral("let go: A moved %1, B moved %2, B %3 px wide, was %4").arg(moved).arg(left_of(b) - b_x).arg(b->width()).arg(b_w)));
	/* In time: the crossing as it was, and the head as late as the
	 * pointer went at the scale the drag began at -- on a beat of C's,
	 * within half a beat of it. */
	QCOMPARE(b->state().overlap_us, overlap_us);
	QVERIFY2(std::abs(a->lane_start_us() - 100 * us_a_pixel) < 250000 + 3 * us_a_pixel,
	         qPrintable(QStringLiteral("%1 us for 100 px of %2 us").arg(a->lane_start_us()).arg(us_a_pixel)));
}

/*
 * The holder, 2026-11-18: "keep my width if I set it". A window left to
 * itself fits the timeline, a tile closed included -- not its tiles' least
 * widths. One resized from outside, as the grip or a window manager does,
 * keeps that width through a tile added, a lane moved and a tile closed.
 */
void embed_test::a_width_the_person_set_is_kept() {
	auto timed = [](const QString &name, int row, int column, qint64 seconds) {
		snurra_tile_state state = placed(name, row, column);
		state.duration_us = seconds * 1000000;
		return state;
	};
	{
		snurra_node node;
		snurra_tile *a = node.add_tile(timed(QStringLiteral("a"), 0, 0, 200));
		snurra_tile *b = node.add_tile(timed(QStringLiteral("b"), 0, 1, 20));
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
		QTest::qWait(300);
		const int fitted = node.width();
		QVERIFY2(fitted > a->minimumSizeHint().width() + b->minimumSizeHint().width() + 20, qPrintable(QString::number(fitted)));
		snurra_tile *c = node.add_tile(timed(QStringLiteral("c"), 0, 2, 20));
		QTRY_VERIFY_WITH_TIMEOUT(c->length_frames() > 0, 3000);
		QTest::qWait(300);
		emit c->close_requested(c);
		QTest::qWait(300);
		QVERIFY2(node.width() >= fitted - 2, qPrintable(QStringLiteral("%1 after a close, %2 fitted").arg(node.width()).arg(fitted)));
	}
	snurra_node node;
	snurra_tile *a = node.add_tile(timed(QStringLiteral("a"), 0, 0, 200));
	snurra_tile *b = node.add_tile(timed(QStringLiteral("b"), 0, 1, 20));
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QTest::qWait(300);
	const int chosen = std::max(node.minimumSizeHint().width() + 40, node.width() / 2);
	node.resize(chosen, node.height());   /* the person's */
	QCOMPARE(node.width(), chosen);
	snurra_tile *c = node.add_tile(timed(QStringLiteral("c"), 0, 2, 600));
	QTRY_VERIFY_WITH_TIMEOUT(c->length_frames() > 0, 3000);
	QTest::qWait(300);
	QVERIFY2(node.width() == chosen, qPrintable(QStringLiteral("%1 after a tile came, %2 chosen").arg(node.width()).arg(chosen)));
	b->set_tempo(0.5f);   /* twice as long on the timeline */
	QTest::qWait(300);
	QCOMPARE(node.width(), chosen);
	emit c->close_requested(c);
	QTest::qWait(300);
	QCOMPARE(node.width(), chosen);
}

/*
 * A window fitting itself is a third of the screen wide, at least 32 lines
 * of its text, at most two thirds (the evaluation of 2026-12-24: one with
 * one or two tracks opened at its tiles' least widths, too narrow to
 * use): fresh with one track or a train of two, and after a track is
 * taken out, which narrows it only that far.
 */
void embed_test::a_fresh_window_is_wide_enough_to_use() {
	auto timed = [](const QString &name, int row, int column, qint64 seconds) {
		snurra_tile_state state = placed(name, row, column);
		state.duration_us = seconds * 1000000;
		return state;
	};
	for (int tracks = 1; tracks <= 2; ++tracks) {
		snurra_node node;
		snurra_tile *a = node.add_tile(timed(QStringLiteral("a"), 0, 0, 40));
		snurra_tile *b = tracks > 1 ? node.add_tile(timed(QStringLiteral("b"), 0, 1, 30)) : nullptr;
		node.adjustSize();   /* as a launch does, before it is shown */
		node.show();
		QVERIFY(QTest::qWaitForWindowExposed(&node));
		QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && (!b || b->length_frames() > 0), 3000);
		QTest::qWait(300);
		const int screen = node.screen()->availableGeometry().width();
		const int least = std::min(screen * 2 / 3, std::max(screen / 3, 32 * node.fontMetrics().height()));
		QVERIFY2(node.width() >= least && node.width() <= screen,
		         qPrintable(QStringLiteral("%1 tracks: %2 px wide, least %3, the screen %4").arg(tracks).arg(node.width()).arg(least).arg(screen)));
		if (!b) continue;
		const int was = node.width();
		emit b->close_requested(b);
		QTest::qWait(300);
		QVERIFY2(node.width() >= least && node.width() <= was,
		         qPrintable(QStringLiteral("a track closed: %1 px wide, least %2, was %3").arg(node.width()).arg(least).arg(was)));
	}
}

void embed_test::a_lane_dragged_later_starts_later_on_the_beat() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 1, 0));
	/* Some 400 px of timeline beside the lanes' strips: the times below
	 * are read off tiles that wide, a waveform's margins a small share
	 * of them (at 250 px they moved a lane's begin by 70 ms). */
	node.resize(560, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *wave_a = waveform_of(a);
	QWidget *wave_b = waveform_of(b);
	QVERIFY(wave_a && wave_b);
	/* Its width as it is at each drag: a lane begun later is laid out
	 * further along the timeline, and its tile narrower. */
	const int w = wave_b->width();
	auto drag = [&](double fraction, Qt::KeyboardModifiers held) {
		const int w = wave_b->width();
		const QPointF from(w / 4.0, wave_b->height() / 2.0);
		const QPointF to = from + QPointF(fraction * w, 0);
		QMouseEvent press(QEvent::MouseButtonPress, from, wave_b->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave_b, &press);
		QMouseEvent move(QEvent::MouseMove, to, wave_b->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, held);
		QCoreApplication::sendEvent(wave_b, &move);
		QMouseEvent release(QEvent::MouseButtonRelease, to, wave_b->mapToGlobal(to), Qt::LeftButton, Qt::NoButton, held);
		QCoreApplication::sendEvent(wave_b, &release);
	};
	const qint64 pixel_us = 4000000 / w + 1;
	/* Pixels as the timeline's time: its four seconds over the tile's
	 * width, a little wider than its waveform. */
	const qint64 wanted_us = qint64(0.5 * w * 4000000.0 / b->width());
	drag(0.5, Qt::ControlModifier);
	QVERIFY2(qAbs(b->lane_start_us() - wanted_us) <= pixel_us, qPrintable(QStringLiteral("%1, not %2").arg(b->lane_start_us()).arg(wanted_us)));
	QCOMPARE(a->lane_start_us(), qint64(0));

	auto seek_a = [&](double fraction) {
		QTest::mouseClick(wave_a, Qt::LeftButton, {}, QPoint(int(fraction * wave_a->width()), wave_a->height() / 2));
	};
	seek_a(0.25);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(a->state().position_us - 1000000) < 50000, 2000);
	QCOMPARE(b->state().position_us, qint64(0));
	seek_a(0.75);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(b->state().position_us - 1000000) < 50000, 2000);

	seek_a(0);
	QTRY_VERIFY_WITH_TIMEOUT(b->state().position_us == 0 && a->state().position_us < 50000, 2000);
	a->request_playing(true);
	QTest::qWait(1000);
	QVERIFY2(b->playing(), "the late lane is not on its way");
	/* Said as how long before its start: a second, of the two. */
	QVERIFY2(qAbs(b->state().position_us + 1000000) < 150000, qPrintable(QString::number(b->state().position_us)));
	QTest::qWait(1600);
	QVERIFY2(qAbs(b->state().position_us - 600000) < 250000, qPrintable(QString::number(b->state().position_us)));
	a->request_playing(false);

	const int rate = b->deck()->rate();
	a->set_beats(snurra_beat_grid{ rate * 0.5, 0, 2, rate });
	b->set_beats(snurra_beat_grid{ rate * 0.5, rate * 0.1, 2, rate });
	b->set_lane_start_us(0);
	drag(0.325, Qt::ControlModifier);
	QVERIFY2(qAbs(b->lane_start_us() - 1400000) <= 25, qPrintable(QString::number(b->lane_start_us())));
	b->set_lane_start_us(0);
	QTest::qWait(250);   /* laid out again where it now begins */
	const qint64 put_us = qint64(0.325 * wave_b->width() * 4000000.0 / b->width());
	drag(0.325, Qt::ControlModifier | Qt::ShiftModifier);
	QVERIFY2(qAbs(b->lane_start_us() - put_us) <= pixel_us, qPrintable(QStringLiteral("%1, not %2").arg(b->lane_start_us()).arg(put_us)));

	/* A handover keeps it. */
	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << b->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.lane_start_us, b->lane_start_us());

	/* The lane's first closed: the next keeps the lane's begin. */
	snurra_tile_state after = placed(QStringLiteral("c"), 1, 1);
	snurra_tile *c = node.add_tile(after);
	const qint64 begin = b->lane_start_us();
	QVERIFY(begin > 0);
	emit b->close_requested(b);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 2000);
	QCOMPARE(c->lane_start_us(), begin);
}

/*
 * mplayer's -loop: a 1 s tile, looped twice, plays again from its start
 * as it ends and then stops; for ever (0), it is still playing after
 * three of its lengths; paused by hand, it stays paused.
 */
void embed_test::loop_plays_again_from_the_start() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.duration_us = 1000000;
	snurra_tile *a = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.set_loop(2);
	a->request_playing(true);
	QTest::qWait(1500);
	QVERIFY2(a->playing(), "the second play did not begin");
	QVERIFY2(a->state().position_us < 700000, qPrintable(QString::number(a->state().position_us)));
	QTRY_VERIFY_WITH_TIMEOUT(!a->playing(), 2000);
	QTest::qWait(600);
	QVERIFY2(!a->playing(), "played a third time");
	/* Played at its end, it plays from the start. */
	node.set_loop(1);
	a->request_playing(true);
	QTest::qWait(400);
	QVERIFY2(a->playing() && a->state().position_us < 500000, "a play at the end did not start again");
	QTRY_VERIFY_WITH_TIMEOUT(!a->playing(), 2000);

	node.set_loop(0);
	QTest::mouseClick(waveform_of(a), Qt::LeftButton, {}, QPoint(0, 5));
	QTRY_COMPARE_WITH_TIMEOUT(a->state().position_us, qint64(0), 2000);
	a->request_playing(true);
	QTest::qWait(3300);
	QVERIFY2(a->playing(), "for ever ended");
	a->request_playing(false);
	QTest::qWait(1500);
	QVERIFY2(!a->playing(), "a pause was taken for an end");
}

/*
 * The set's own clock (the evaluation of 2026-12-24: no clock said where
 * the set was, only each track's its own): on the ruler, its time and its
 * length -- from 0 to the last lane's end -- where there is more than one
 * track. Played to its end, the group stops there and its clock stands at
 * the end, not where the track touched last stopped; played again, it
 * plays from the start.
 */
void embed_test::the_set_has_a_clock_and_stands_at_its_end() {
	snurra_node node;
	snurra_tile_state a_state = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b_state = placed(QStringLiteral("b"), 1, 0);
	a_state.duration_us = 2000000;
	b_state.duration_us = 2000000;
	b_state.lane_start_us = 1000000;
	snurra_tile *a = node.add_tile(a_state);
	snurra_tile *b = node.add_tile(b_state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QTRY_VERIFY_WITH_TIMEOUT(a->length_frames() > 0 && b->length_frames() > 0, 3000);
	QWidget *ruler = node.findChild<QWidget *>(QStringLiteral("snurra-ruler"));
	QVERIFY(ruler);
	auto clock = [ruler] {
		ruler->repaint();
		return ruler->property("clock").toString();
	};
	QCOMPARE(clock(), QStringLiteral("0:00 / 0:03"));
	a->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(b->playing(), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(!a->playing() && !b->playing(), 6000);
	QTest::qWait(300);
	QCOMPARE(clock(), QStringLiteral("0:03 / 0:03"));
	a->request_playing(true);
	QTest::qWait(400);
	QVERIFY2(a->playing() && a->state().position_us < 900000, qPrintable(QString::number(a->state().position_us)));
	a->request_playing(false);
}

/*
 * The library's three views (sec 3b; the holder, 2026-12-12: folders "a
 * first class citizen, easily switchable", entered and left, and a
 * tree): a button or Ctrl+1, 2, 3 switches; a folder is entered by a
 * double-click and left by Backspace or the arrow, the one come out of
 * chosen; the search narrows the folders to those with a tune found;
 * the tree lists every tune under its folders; the view chosen is the
 * next library's.
 */
/*
 * The holder, 2026-12-13, on the Fold3: "snurra can't play most songs".
 * A finger's swipe on the list started a drag, which Qt cannot do on
 * Android, so the list never scrolled and only the first screen of some
 * 15,000 tunes could be reached. For a finger it scrolls, and no row is
 * dragged; the status no longer offers dragging out.
 */
void embed_test::a_fingers_library_scrolls_rather_than_drags() {
	QTemporaryDir dir;
	for (int i = 0; i < 60; ++i) {
		QFile file(dir.filePath(QStringLiteral("tune%1.wav").arg(i, 2, 10, QLatin1Char('0'))));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	snurra_library library(dir.path());
	library.resize(400, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	library.set_touch(true);
	QTreeView *view = library.findChild<QTreeView *>();
	QVERIFY(view && !view->dragEnabled());
	QWidget *port = view->viewport();
	QCOMPARE(view->verticalScrollBar()->value(), 0);
	/* A finger drawn up the list, as a mouse held down: Qt's scroller
	 * takes the left button here as it takes a finger there. */
	QPoint at(port->width() / 2, port->height() - 20);
	QTest::mousePress(port, Qt::LeftButton, {}, at);
	for (int step = 0; step < 20; ++step) {
		at.ry() -= 15;
		QMouseEvent move(QEvent::MouseMove, at, port->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(port, &move);
		QTest::qWait(16);
	}
	QTest::mouseRelease(port, Qt::LeftButton, {}, at);
	QTRY_VERIFY_WITH_TIMEOUT(view->verticalScrollBar()->value() > 0, 2000);
	QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	QVERIFY(status);
	QVERIFY2(status->text().contains(QLatin1String("double-tap to play")) && !status->text().contains(QLatin1String("drag")), qPrintable(status->text()));
	/* A tap chooses at once, and a double tap plays, through the
	 * scroller as without it. */
	{
		QTRY_VERIFY_WITH_TIMEOUT(QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
		QSignalSpy played(&library, &snurra_library::play_requested);
		const QPoint row(port->width() / 2, port->height() / 2);
		QVERIFY(view->indexAt(row).isValid());
		const QString before = library.current();
		QVERIFY(view->indexAt(row).siblingAtColumn(0) != view->currentIndex().siblingAtColumn(0));
		QElapsedTimer tapped;
		tapped.start();
		QTest::mouseClick(port, Qt::LeftButton, {}, row);
		QTRY_VERIFY_WITH_TIMEOUT(library.current() != before, 2000);
		qInfo("a tap chose its row after %lld ms", tapped.elapsed());
		QTest::qWait(600);
		QTest::mouseDClick(port, Qt::LeftButton, {}, row);
		QTRY_COMPARE_WITH_TIMEOUT(played.size(), 1, 2000);
	}
	/* In the deck view a double tap loads a deck, and says so. */
	library.set_double_click_loads(true);
	QVERIFY2(status->text().contains(QLatin1String("double-tap to load onto a deck")), qPrintable(status->text()));
	/* A finger held on a tune asks its menu, as a right-click does: on a
	 * phone it was out of reach (2026-12-13). The menu is shut once seen. */
	QStringList offered;
	QString styled;
	bool shut = false;
	auto held = [&] {
		offered.clear();
		styled.clear();
		/* Once the list has stopped gliding: a press while it glides
		 * only stops it. */
		QTRY_VERIFY_WITH_TIMEOUT(!QScroller::hasScroller(port) || QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
		/* Shut once it is open, however late: a busy machine's hold
		 * comes late on purpose (controls.cpp), and a menu opened after
		 * a closer that had already looked was never shut, the test
		 * waiting in it until killed (2026-12-24). Looked for until the
		 * library goes, for a mouse's too, where none should come. */
		shut = false;
		QTimer *closer = new QTimer(&library);
		closer->setInterval(20);
		connect(closer, &QTimer::timeout, closer, [closer, &offered, &styled, &shut] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu || !menu->isVisible()) return;
			styled = menu->styleSheet();
			for (QAction *action : menu->actions()) offered << action->objectName();
			closer->stop();
			shut = true;
			menu->close();
		});
		closer->start();
		const QPoint row(port->width() / 2, 10);
		QTest::mousePress(port, Qt::LeftButton, {}, row);
		QTest::qWait(1100);
		QTest::mouseRelease(port, Qt::LeftButton, {}, row);
	};
	held();
	/* The menu shut, as late as it may have come. */
	QTRY_VERIFY_WITH_TIMEOUT(shut, 10000);
	QVERIFY2(offered.contains(QStringLiteral("snurra-mark-played")), qPrintable(offered.join(QLatin1Char(' '))));
	QVERIFY2(styled.contains(QLatin1String("padding")), "the menu's rows too small for a finger");
	library.set_touch(false);
	QVERIFY(view->dragEnabled());
	QVERIFY2(status->text().contains(QLatin1String("double-click to load onto a deck")), qPrintable(status->text()));
	/* For a mouse a held press is the start of a drag: no menu. */
	held();
	QVERIFY2(offered.isEmpty(), qPrintable(offered.join(QLatin1Char(' '))));
}

/*
 * Tags read as a folder is shown, under folders: the list is not made
 * anew for them -- no reset, a folder open stays open and the tune chosen
 * stays chosen -- and sorted by name, each folder's tunes come into the
 * order of their titles. Made anew for each batch, ten thousand tunes were reset 79
 * times in the first two minutes (the holder, 2026-12-18: "the huge dir
 * loading slowdown when snurra is started").
 */
void embed_test::tags_coming_in_move_tunes_within_their_folders() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	QTemporaryDir dir;
	/* Named in one order, titled in the other. */
	const QStringList files{ QStringLiteral("a/1.mp3"), QStringLiteral("a/2.mp3"), QStringLiteral("a/3.mp3"), QStringLiteral("b/4.mp3") };
	const QStringList titles{ QStringLiteral("zulu"), QStringLiteral("yankee"), QStringLiteral("xray"), QStringLiteral("whiskey") };
	for (int i = 0; i < files.size(); ++i) {
		QVERIFY(QDir(dir.path()).mkpath(QFileInfo(files[i]).path()));
		QCOMPARE(QProcess::execute(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
		                                     QStringLiteral("sine=440:d=1"), QStringLiteral("-metadata"), QStringLiteral("title=") + titles[i], dir.filePath(files[i]) }),
		         0);
	}
	snurra_library library;
	library.resize(900, 500);
	library.set_view(snurra_library::tree_view);
	library.set_folder(dir.path());
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning() && model->rowCount() == 2, 5000);
	const QModelIndex a = model->index(0, 0);
	QCOMPARE(a.data().toString(), QStringLiteral("a"));
	view->expand(a);
	view->sortByColumn(0, Qt::AscendingOrder);   /* by name, as its header pressed */
	QSignalSpy reset(model, &QAbstractItemModel::modelAboutToBeReset);
	auto in_a = [&] {
		QStringList seen;
		for (int row = 0; row < model->rowCount(model->index(0, 0)); ++row) seen << model->index(row, 0, model->index(0, 0)).data().toString();
		return seen;
	};
	/* The tune of 1.mp3 chosen, wherever its tags have put it by now. */
	for (int row = 0; row < model->rowCount(a); ++row)
		if (model->index(row, 0, a).data(Qt::ToolTipRole).toString().endsWith(QLatin1String("1.mp3")) || model->index(row, 0, a).data().toString() == QLatin1String("zulu")
		    || model->index(row, 0, a).data().toString() == QLatin1String("1"))
			view->setCurrentIndex(model->index(row, 0, a));
	const QString chosen = view->currentIndex().data().toString();
	QVERIFY2(chosen == QLatin1String("1") || chosen == QLatin1String("zulu"), qPrintable(chosen));
	QTRY_COMPARE_WITH_TIMEOUT(in_a(), (QStringList{ "xray", "yankee", "zulu" }), 10000);
	QCOMPARE(reset.size(), 0);
	QVERIFY(view->isExpanded(model->index(0, 0)));
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("zulu"));
}

/*
 * A folder opened again is shown as it was kept (store.h), its titles with
 * it, and only then each file looked at; one changed since is read again
 * in its place, and does not move though its new title sorts it elsewhere
 * (the holder, 2026-12-18: "It should not move or jump around if a file
 * is updated").
 */
void embed_test::a_folder_opened_again_is_shown_as_kept_and_holds_still() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	if (!snurra_store_ready()) QSKIP("no SQLite store");
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	QTemporaryDir dir;
	auto make = [&](const QString &name, const QString &title) {
		return QProcess::execute(ffmpeg, { QStringLiteral("-v"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"),
		                                   QStringLiteral("sine=440:d=1"), QStringLiteral("-metadata"), QStringLiteral("title=") + title, dir.filePath(name) });
	};
	QCOMPARE(make(QStringLiteral("1.mp3"), QStringLiteral("alpha")), 0);
	QCOMPARE(make(QStringLiteral("2.mp3"), QStringLiteral("bravo")), 0);
	QCOMPARE(make(QStringLiteral("3.mp3"), QStringLiteral("charlie")), 0);
	const QStringList order{ dir.filePath(QStringLiteral("1.mp3")), dir.filePath(QStringLiteral("2.mp3")), dir.filePath(QStringLiteral("3.mp3")) };
	auto title_of = [](snurra_library &library, int row) {
		QTreeView *view = library.findChild<QTreeView *>();
		return view->model()->index(row, 0).data().toString();
	};
	{
		snurra_library first;
		first.set_view(snurra_library::list_view);
		first.set_folder(dir.path());
		first.show();
		QTRY_VERIFY_WITH_TIMEOUT(!first.scanning() && first.shown().size() == 3, 5000);
		first.findChild<QTreeView *>()->sortByColumn(0, Qt::AscendingOrder);
		QTRY_COMPARE_WITH_TIMEOUT(title_of(first, 0), QStringLiteral("alpha"), 5000);
		QCOMPARE(first.shown(), order);
		QTest::qWait(300);   /* the listing kept as the reading ends */
	}
	/* Changed while no list was open: its title now last of all. */
	QTest::qWait(1100);   /* a new time, whatever the file system's grain */
	QCOMPARE(make(QStringLiteral("1.mp3"), QStringLiteral("zulu")), 0);
	snurra_library again;
	again.set_view(snurra_library::list_view);
	again.findChild<QTreeView *>()->sortByColumn(0, Qt::AscendingOrder);
	QSignalSpy moved(again.findChild<QTreeView *>()->model(), &QAbstractItemModel::layoutChanged);
	again.set_folder(dir.path());
	again.show();
	/* As kept: the old title, in the kept order. */
	QTRY_VERIFY_WITH_TIMEOUT(again.shown().size() == 3 && !title_of(again, 0).isEmpty(), 5000);
	QCOMPARE(again.shown(), order);
	/* Read again in its place: zulu where alpha was, nothing moved. */
	QTRY_COMPARE_WITH_TIMEOUT(title_of(again, 0), QStringLiteral("zulu"), 5000);
	const int sorts = int(moved.size());
	QTest::qWait(2000);
	QCOMPARE(again.shown(), order);
	QCOMPARE(int(moved.size()), sorts);
	/* Sorted when asked: now last. */
	again.findChild<QTreeView *>()->sortByColumn(0, Qt::AscendingOrder);
	QCOMPARE(again.shown().last(), order.first());
}

/*
 * A genre given by hand (the holder, 2026-12-18: the Genre column "not
 * filled in or manually filled in"): shown at once over the file's own,
 * kept beside the tune, there in a list opened after; and the file's own
 * again when taken away. The file itself is not written.
 */
void embed_test::a_genre_given_by_hand_is_kept_beside_and_shown_over_the_files() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	auto clean = qScopeGuard([beside] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
		back.remove(QStringLiteral("library/view"));
	});
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("one.mp3"));
	QCOMPARE(QProcess::execute(ffmpeg, { "-v", "error", "-y", "-f", "lavfi", "-i", "sine=440:d=1", "-metadata", "title=one", "-metadata", "genre=Pop", path }), 0);
	const QByteArray before = [&path] {
		QFile file(path);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	}();
	auto genre_shown = [](snurra_library &library) {
		QTreeView *view = library.findChild<QTreeView *>();
		return view->model()->index(0, 8).data().toString();   /* GENRE */
	};
	{
		snurra_library library;
		library.set_view(snurra_library::list_view);
		library.set_folder(dir.path());
		library.show();
		QTRY_COMPARE_WITH_TIMEOUT(genre_shown(library), QStringLiteral("Pop"), 5000);
		library.set_genre({ path }, QStringLiteral("Deep House"));
		QCOMPARE(genre_shown(library), QStringLiteral("Deep House"));
		QCOMPARE(snurra_read_genre_beside(path), QStringLiteral("Deep House"));
		/* Something made for it by the scanner leaves the genre as it is. */
		emit snurra_scanner::shared().made(path, { QStringLiteral("genre") });
		QCOMPARE(genre_shown(library), QStringLiteral("Deep House"));
	}
	{
		snurra_library again;
		again.set_view(snurra_library::list_view);
		again.set_folder(dir.path());
		again.show();
		QTRY_COMPARE_WITH_TIMEOUT(genre_shown(again), QStringLiteral("Deep House"), 5000);
		again.set_genre({ path }, QString());
		QCOMPARE(genre_shown(again), QStringLiteral("Pop"));
		QVERIFY(snurra_read_genre_beside(path).isEmpty());
	}
	QFile file(path);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), before);
}

void embed_test::the_library_shows_its_folders_entered_or_as_a_tree() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/view")); });
	settings.remove(QStringLiteral("library/view"));
	QTemporaryDir dir;
	const QStringList names{ QStringLiteral("top.wav"), QStringLiteral("live/one.wav"), QStringLiteral("live/2024/two.wav"),
		                 QStringLiteral("studio/three.wav") };
	for (const QString &name : names) {
		QVERIFY(QDir(dir.path()).mkpath(QFileInfo(name).path()));
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	auto at = [&](int i) { return dir.filePath(names[i]); };
	snurra_library library(dir.path());
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QCOMPARE(library.view(), snurra_library::list_view);
	QCOMPARE(library.shown().size(), 4);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QWidget *bar = library.findChild<QWidget *>(QStringLiteral("snurra-folder-bar"));
	QVERIFY(bar && !bar->isVisible());

	/* Folders: the top folder's own, its folders first. */
	library.findChild<QToolButton *>(QStringLiteral("snurra-view-folders"))->click();
	QCOMPARE(library.view(), snurra_library::folder_view);
	QVERIFY(bar->isVisible());
	QCOMPARE(library.shown(), QStringList{ at(0) });
	auto row_names = [&] {
		QStringList seen;
		for (int row = 0; row < model->rowCount(view->rootIndex()); ++row) seen << model->index(row, 0, view->rootIndex()).data().toString();
		return seen;
	};
	QCOMPARE(row_names(), (QStringList{ "live", "studio", "top" }));
	auto double_click = [&](const QString &name) {
		const QModelIndex row = model->index(int(row_names().indexOf(name)), 0, view->rootIndex());
		QVERIFY(row.isValid());
		const QRect place = view->visualRect(row);
		/* A press first: the view counts a double-click on what it saw pressed. */
		QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, place.center());
		QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, place.center());
	};
	double_click(QStringLiteral("live"));
	QCOMPARE(library.open_folder(), QStringLiteral("live"));
	QCOMPARE(row_names(), (QStringList{ "2024", "one" }));
	QCOMPARE(library.shown(), QStringList{ at(1) });
	double_click(QStringLiteral("2024"));
	QCOMPARE(library.open_folder(), QStringLiteral("live/2024"));
	QCOMPARE(library.shown(), QStringList{ at(2) });
	QToolButton *up = library.findChild<QToolButton *>(QStringLiteral("snurra-folder-up"));
	up->click();
	QCOMPARE(library.open_folder(), QStringLiteral("live"));
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("2024"));   /* the one come out of */
	view->setFocus();
	QTest::keyClick(view, Qt::Key_Backspace);
	QCOMPARE(library.open_folder(), QString());
	QVERIFY(!up->isEnabled());
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("live"));
	/* The way out reads as a button (the holder, 2026-12-13: "the folder
	 * view has no back entry/button?"): a word beside its icon. */
	QCOMPARE(up->text(), QStringLiteral("Up"));
	QVERIFY(!up->icon().isNull() && !up->autoRaise());
	/* A mouse's back button out, as a file manager's. */
	library.enter_folder(QStringLiteral("live/2024"));
	QTest::mouseClick(view->viewport(), Qt::BackButton, {}, QPoint(5, 5));
	QCOMPARE(library.open_folder(), QStringLiteral("live"));
	/* And a phone's Back, sent as it comes there: out of the folder, and
	 * at the top not taken, so Android puts the player behind. */
	{
		qtkit_back_key back(*qApp, [&library] { return snurra_step_back(&library); });
		library.activateWindow();
		QTRY_VERIFY_WITH_TIMEOUT(QApplication::activeWindow() == &library, 2000);
		auto press = [&library] {
			bool taken = false;
			for (const QEvent::Type type : { QEvent::KeyPress, QEvent::KeyRelease }) {
				QKeyEvent key(type, Qt::Key_Back, Qt::NoModifier);
				QCoreApplication::sendEvent(library.windowHandle(), &key);
				taken = taken || key.isAccepted();
			}
			return taken;
		};
		QVERIFY(press());
		QCOMPARE(library.open_folder(), QString());
		QVERIFY(!press());
	}
	/* Enter on a folder goes in, on a tune asks to play it. */
	QSignalSpy asked(&library, &snurra_library::play_requested);
	QTest::keyClick(view, Qt::Key_Return);
	QCOMPARE(library.open_folder(), QStringLiteral("live"));
	library.choose_row(1);
	QTest::keyClick(view, Qt::Key_Return);
	QCOMPARE(asked.size(), 1);
	QCOMPARE(asked.first().first().toString(), at(1));
	QCOMPARE(library.chosen(), QStringList{ at(1) });
	library.leave_folder();

	/* The search: only folders with a tune found, and in them. */
	library.set_search(QStringLiteral("two"));
	QCOMPARE(row_names(), QStringList{ "live" });
	QVERIFY(library.shown().isEmpty());
	library.enter_folder(QStringLiteral("live/2024"));
	QCOMPARE(library.shown(), QStringList{ at(2) });
	library.set_search(QString());
	QCOMPARE(library.open_folder(), QStringLiteral("live/2024"));   /* stays where it was */
	library.leave_folder();
	library.leave_folder();

	/* The tree, by its key: every tune, under its folders, folders first. */
	view->setFocus();
	QTest::keyClick(view, Qt::Key_3, Qt::ControlModifier);
	QCOMPARE(library.view(), snurra_library::tree_view);
	QVERIFY(!bar->isVisible());
	QCOMPARE(library.shown(), (QStringList{ at(2), at(1), at(3), at(0) }));
	QCOMPARE(row_names(), (QStringList{ "live", "studio", "top" }));
	const QModelIndex live = model->index(0, 0);
	QVERIFY(!view->isExpanded(live));
	view->setCurrentIndex(live);
	QTest::keyClick(view, Qt::Key_Return);   /* opened in place, and closed */
	QVERIFY(view->isExpanded(live));
	QTest::keyClick(view, Qt::Key_Return);
	QVERIFY(!view->isExpanded(live));
	QTest::keyClick(view, Qt::Key_Return);
	QCOMPARE(library.view(), snurra_library::tree_view);
	/* Kept open as the rows are remade, by a search and back. */
	library.set_search(QStringLiteral("o"));
	library.set_search(QString());
	QVERIFY(view->isExpanded(model->index(0, 0)));
	/* The browse knob goes down the rows as they are seen. */
	library.choose_row(0);
	library.step_choice(1);
	QCOMPARE(view->currentIndex().data().toString(), QStringLiteral("2024"));

	/* Back to the list, by its key; the next library opens as chosen. */
	QTest::keyClick(view, Qt::Key_2, Qt::ControlModifier);
	QCOMPARE(library.view(), snurra_library::folder_view);
	{
		snurra_library next(dir.path());
		QCOMPARE(next.view(), snurra_library::folder_view);
	}
	QTest::keyClick(view, Qt::Key_1, Qt::ControlModifier);
	QCOMPARE(library.view(), snurra_library::list_view);
	QCOMPARE(library.shown().size(), 4);
	QCOMPARE(model->rowCount(), 4);   /* no folder rows */
	/* For a finger, the three are the first lines of "more", the one
	 * shown ticked. */
	library.set_touch(true);
	QVERIFY(!library.findChild<QToolButton *>(QStringLiteral("snurra-view-tree"))->isVisible());
	QPushButton *more = library.findChild<QPushButton *>(QStringLiteral("snurra-library-more"));
	QVERIFY(more && more->isVisible());
	emit more->menu()->aboutToShow();
	QAction *list_line = more->menu()->findChild<QAction *>(QStringLiteral("snurra-view-list-line"));
	QVERIFY(list_line && list_line->isChecked());
	more->menu()->findChild<QAction *>(QStringLiteral("snurra-view-tree-line"))->trigger();
	QCOMPARE(library.view(), snurra_library::tree_view);
	/* Android's storage is "Phone" above the list, not its last part "0"
	 * (2026-12-13). */
	library.set_view(snurra_library::folder_view);
	library.set_folder(QStringLiteral("/storage/emulated/0"));
	QCOMPARE(library.findChild<QLabel *>(QStringLiteral("snurra-folder-where"))->text(), QStringLiteral("Phone"));
}

/*
 * Every column dragged wider or narrower by the person, and kept so:
 * through the list's resizes, which fitted them again, and for the next
 * start (the holder, 2026-12-12: "the columns to be resizable, there are
 * bugs now" -- Name was Qt's Stretch, which cannot be dragged).
 */
void embed_test::the_librarys_columns_keep_the_widths_dragged() {
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/columns")); });
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/columns"));
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(900, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QHeaderView *header = library.findChild<QTreeView *>()->header();
	for (int column = 0; column < header->count(); ++column) QCOMPARE(header->sectionResizeMode(column), QHeaderView::Interactive);
	/* Fitted: the name the most room. */
	QVERIFY(header->sectionSize(0) > header->sectionSize(1));
	/* Name's border dragged, as a hand does it: pressed, moved, let go. */
	const int border = header->sectionViewportPosition(0) + header->sectionSize(0) - 1;
	const int y = header->height() / 2;
	QTest::mousePress(header->viewport(), Qt::LeftButton, {}, QPoint(border, y));
	QMouseEvent moved(QEvent::MouseMove, QPointF(200, y), header->viewport()->mapToGlobal(QPointF(200, y)), Qt::NoButton, Qt::LeftButton, {});
	QCoreApplication::sendEvent(header->viewport(), &moved);
	QTest::mouseRelease(header->viewport(), Qt::LeftButton, {}, QPoint(200, y));
	const int dragged = header->sectionSize(0);
	QVERIFY2(std::abs(dragged - 200) < 8, qPrintable(QString::number(dragged)));
	const int artist = header->sectionSize(1);
	library.resize(1000, 400);
	QTRY_COMPARE_WITH_TIMEOUT(library.findChild<QTreeView *>()->viewport()->width() > 900, true, 2000);
	QCOMPARE(header->sectionSize(0), dragged);
	QCOMPARE(header->sectionSize(1), artist);
	snurra_library next(dir.path());
	next.resize(700, 400);
	next.show();
	QVERIFY(QTest::qWaitForWindowExposed(&next));
	QCOMPARE(next.findChild<QTreeView *>()->header()->sectionSize(0), dragged);
}

/*
 * The header's menu, opened by a right press, takes the release: the header
 * stayed held, and the next resize of the window was kept as widths the
 * person had dragged -- fitted no more, the name cut beside an empty
 * Released (Xvfb, 2026-12-24).
 */
void embed_test::a_right_click_on_the_librarys_header_drags_no_width() {
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/columns")); });
	kept.remove(QStringLiteral("library/columns"));
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(700, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QHeaderView *header = library.findChild<QTreeView *>()->header();
	const int y = header->height() / 2;
	/* A right press, its release gone to a menu as Qt's is. */
	QTest::mousePress(header->viewport(), Qt::RightButton, {}, QPoint(header->sectionSize(0) + 10, y));
	/* A width Qt changes itself meanwhile -- the last column stretched
	 * to a window made wider -- is not the person's. */
	header->resizeSection(1, header->sectionSize(1) + 30);
	QVERIFY2(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("library/columns")), "a width Qt set kept as one dragged");
	const int name = header->sectionSize(0);
	library.resize(1300, 400);
	QTRY_VERIFY_WITH_TIMEOUT(library.findChild<QTreeView *>()->viewport()->width() > 1200, 2000);
	QCoreApplication::processEvents();
	QVERIFY2(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("library/columns")), "a resize kept as widths dragged");
	QVERIFY2(header->sectionSize(0) > name + 400, qPrintable(QStringLiteral("the name %1 wide, was %2").arg(header->sectionSize(0)).arg(name)));
}

/*
 * A window of its own made narrow: what has no room goes into "More", and
 * whatever the width it lands at, each button is either in the row or
 * behind "More" -- narrowed from wide, the row's least width put the window
 * back at 682 px with the buttons hidden and "More" not shown (Xvfb,
 * 2026-12-24).
 */
void embed_test::the_librarys_buttons_fold_into_more_as_its_window_narrows() {
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(1300, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QPushButton *more = library.findChild<QPushButton *>(QStringLiteral("snurra-library-more"));
	QPushButton *scan = library.findChild<QPushButton *>(QStringLiteral("snurra-find-tempos"));
	QVERIFY(more && scan);
	QTRY_VERIFY(scan->isVisible() && !more->isVisible());
	for (const int wide : { 1000, 700, 600, 500, 420, 900 }) {
		library.resize(wide, 400);
		QTest::qWait(50);
		QCoreApplication::processEvents();
		const QString at = QStringLiteral("asked %1, %2 wide").arg(wide).arg(library.width());
		QVERIFY2(scan->isVisible() != more->isVisible(), qPrintable(at + QStringLiteral(": Scan and More both ") + (scan->isVisible() ? "shown" : "hidden")));
		/* What is shown is inside the window. */
		for (QPushButton *one : library.findChildren<QPushButton *>())
			if (one->isVisible())
				QVERIFY2(library.rect().contains(QRect(one->mapTo(&library, QPoint(0, 0)), one->size())), qPrintable(at + QStringLiteral(": ") + one->text() + QStringLiteral(" cut off")));
		/* Narrower than the row unfolded is folded, not held wide. */
		if (wide <= 600) QVERIFY2(library.width() <= 600, qPrintable(at));
	}
}

/*
 * One word for one thing (code-style.md): "Playlists" on the button, so
 * the status says playlist too, not crate; and "More" as the other buttons
 * are written, and as the player's bar calls its own.
 */
void embed_test::the_librarys_words_are_one_for_each_thing() {
	QTemporaryDir dir;
	snurra_library library(dir.path());
	library.resize(500, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QPushButton *more = library.findChild<QPushButton *>(QStringLiteral("snurra-library-more"));
	QVERIFY(more);
	QCOMPARE(more->text(), QStringLiteral("More"));
	const QString name = QStringLiteral("snurra-test-%1").arg(QCoreApplication::applicationPid());
	auto clean = qScopeGuard([&] { QFile::remove(snurra_library::crate_file(name)); });
	QVERIFY(library.add_to_crate(name, {}));
	library.set_folder(snurra_library::crate_file(name));
	QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	QTRY_VERIFY(status->text().contains(name));
	QVERIFY2(!status->text().contains(QStringLiteral("crate"), Qt::CaseInsensitive), qPrintable(status->text()));
	QVERIFY2(status->text().contains(QStringLiteral("playlist")), qPrintable(status->text()));
	/* Under a mouse, "More"'s rows are a menu's: no finger's padding. */
	QMenu *menu = more->findChild<QMenu *>();
	QVERIFY(menu);
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QVERIFY2(menu->styleSheet().isEmpty(), qPrintable(menu->styleSheet()));
	library.set_touch(true);
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QVERIFY(!menu->styleSheet().isEmpty());
}

/*
 * The search as Mixxx's and Engine DJ's are read: a column by its name,
 * a tempo or a year by number or range, a key whole, "quoted words" as
 * they stand, -word without, and a colon in a title still a word.
 */
void embed_test::the_librarys_search_reads_columns_ranges_and_quotes() {
	snurra_library library;
	library.set_view(snurra_library::list_view);
	library.show();
	struct row_t {
		const char *name, *artist, *bpm, *key, *released;
	} rows[] = {
		{ "night drive", "Kavinsky", "122.0", "8A Am", "2010-03-01" },
		{ "drive slow", "Kanye", "128.0", "11A F#m", "2004" },
		{ "Remix: Part 2", "Moby", "64.5", "1A Abm", "1999" },
		{ "untagged", "", "", "", "" },
	};
	std::vector<snurra_library_entry> entries;
	for (const row_t &row : rows) {
		snurra_library_entry one;
		one.name = QStringLiteral("host:") + QLatin1String(row.name);
		one.title = QLatin1String(row.name);
		one.artist = QLatin1String(row.artist);
		entries.push_back(one);
	}
	library.set_entries(QStringLiteral("host"), entries);
	QStandardItemModel *model = library.findChild<QStandardItemModel *>();
	QVERIFY(model);
	/* The columns as the scans fill them: BPM 2, Key 3, Released 6. */
	for (int at = 0; at < model->rowCount(); ++at) {
		const QString title = model->item(at, 0)->text();
		for (const row_t &row : rows)
			if (title == QLatin1String(row.name)) {
				model->item(at, 2)->setText(QLatin1String(row.bpm));
				model->item(at, 3)->setText(QLatin1String(row.key));
				if (*row.key) model->item(at, 3)->setData(snurra_key_parse(QLatin1String(row.key)), Qt::UserRole + 2);
				model->item(at, 6)->setText(QLatin1String(row.released));
			}
	}
	auto found = [&](const char *typed) {
		library.set_search(QString::fromUtf8(typed));
		QStringList names = library.shown();
		for (QString &name : names) name.remove(QStringLiteral("host:"));
		names.sort();
		return names.join(QLatin1Char('|'));
	};
	QCOMPARE(found("drive"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("\"night drive\""), QStringLiteral("night drive"));
	QCOMPARE(found("drive -kanye"), QStringLiteral("night drive"));
	QCOMPARE(found("artist:ka"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("artist:moby"), QStringLiteral("Remix: Part 2"));
	QCOMPARE(found("bpm:122"), QStringLiteral("night drive"));
	QCOMPARE(found("bpm:120-130"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("bpm:130-120"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("bpm:>122"), QStringLiteral("drive slow"));
	QCOMPARE(found("bpm:<=122"), QStringLiteral("Remix: Part 2|night drive"));
	QCOMPARE(found("key:8a"), QStringLiteral("night drive"));
	QCOMPARE(found("key:1A"), QStringLiteral("Remix: Part 2"));   /* not 11A */
	/* What mixes, round the wheel: 12A's are 11A and 1A. */
	QCOMPARE(found("key:~12A"), QStringLiteral("Remix: Part 2|drive slow"));
	QCOMPARE(found("key:~Am"), QStringLiteral("night drive"));
	QCOMPARE(found("released:2000-2010"), QStringLiteral("drive slow|night drive"));
	QCOMPARE(found("-released:<2005"), QStringLiteral("night drive|untagged"));
	/* No column's name, or no number: words as typed. */
	QCOMPARE(found("remix:"), QStringLiteral("Remix: Part 2"));
	QCOMPARE(found("bpm:fast"), QString());
	library.set_search(QString());
	QCOMPARE(library.shown().size(), 4);
}

/*
 * A search kept by name (library.h, smart playlists): listed with the
 * playlists and not among the lists tunes are added to, shown over the
 * library's folder with its words, a tune come into the folder since
 * found in it, what is typed narrowing it, kept for the next start,
 * renamed and removed as a playlist is -- and one name for one list.
 */
void embed_test::a_search_kept_as_a_smart_playlist_finds_its_tunes_again() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QString name = QStringLiteral("snurra-test-smart-%1").arg(QCoreApplication::applicationPid());
	const QString renamed = name + QStringLiteral(" deep");
	auto clean = qScopeGuard([&] {
		for (const QString &one : { name, renamed }) {
			QFile::remove(snurra_library::smart_file(one));
			QFile::remove(snurra_library::crate_file(one));
		}
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		back.remove(QStringLiteral("library/folder"));
		back.remove(QStringLiteral("library/before_crate"));
		back.remove(QStringLiteral("library/view"));
	});
	QTemporaryDir dir;
	auto put = [&](const QString &file) {
		QFile out(dir.filePath(file));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	};
	for (const char *file : { "deep one.wav", "deep two.wav", "pop.wav" }) put(QLatin1String(file));
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
	QVERIFY(!library.keep_search(name, QString()));   /* nothing searched */
	QVERIFY(!library.keep_search(QStringLiteral("../out"), QStringLiteral("deep")));
	QVERIFY(library.keep_search(name, QStringLiteral("deep -bpm:>300")));
	QVERIFY(QFileInfo(snurra_library::smart_file(name)).isFile());
	QCOMPARE(snurra_library::smart_search(name), QStringLiteral("deep -bpm:>300"));
	QVERIFY(snurra_library::smart_playlists().contains(name));
	QVERIFY(!snurra_library::crates().contains(name));   /* tunes are not added to it */
	QVERIFY(!library.add_to_crate(name, { dir.filePath(QStringLiteral("pop.wav")) }));

	library.set_folder(snurra_library::smart_file(name), true);
	QCOMPARE(library.smart(), name);
	QCOMPARE(library.folder(), QDir(dir.path()).absolutePath());
	QTRY_COMPARE(library.shown().size(), 2);
	QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	QTRY_VERIFY2(status->text().contains(QStringLiteral("smart playlist ") + name), qPrintable(status->text()));
	/* Listed with the playlists, ticked; renamed and removed from there. */
	QPushButton *button = library.findChild<QPushButton *>(QStringLiteral("snurra-crates"));
	QMenu *menu = button->findChild<QMenu *>();
	QMetaObject::invokeMethod(menu, "aboutToShow");
	QAction *line = menu->findChild<QAction *>(QStringLiteral("snurra-smart-") + name);
	QVERIFY(line && line->isChecked());
	QVERIFY(menu->findChild<QAction *>(QStringLiteral("snurra-rename-playlist")));
	QVERIFY(menu->findChild<QAction *>(QStringLiteral("snurra-remove-playlist")));

	/* A tune come into the folder is in it, found as the folder is. */
	put(QStringLiteral("deep three.wav"));
	QTRY_VERIFY_WITH_TIMEOUT((library.look_again(), library.shown().size() == 3), 10000);
	/* What is typed narrows it further. */
	library.set_search(QStringLiteral("two"));
	QCOMPARE(library.shown(), QStringList{ dir.filePath(QStringLiteral("deep two.wav")) });
	library.set_search(QString());

	/* Started again, in it. */
	{
		snurra_library again;
		again.set_view(snurra_library::list_view);
		QCOMPARE(again.smart(), name);
		QTRY_VERIFY_WITH_TIMEOUT(!again.loading() && again.shown().size() == 3, 5000);
	}
	/* Renamed: the new name's, shown still and started in; a name taken
	 * by a playlist refused. */
	QVERIFY(library.add_to_crate(renamed, {}));
	QVERIFY(!library.rename_playlist(name, renamed));
	QVERIFY(!library.keep_search(renamed, QStringLiteral("deep")));
	QVERIFY(library.remove_playlist(renamed));
	QVERIFY(!QFileInfo(snurra_library::crate_file(renamed)).exists());
	QVERIFY(library.rename_playlist(name, renamed));
	QVERIFY(!QFileInfo(snurra_library::smart_file(name)).exists());
	QCOMPARE(library.smart(), renamed);
	QCOMPARE(settings.value(QStringLiteral("library/folder")).toString(), snurra_library::smart_file(renamed));
	QTRY_COMPARE(library.shown().size(), 3);
	/* Back out of it, to the whole folder. */
	QVERIFY(library.go_back());
	QVERIFY(library.smart().isEmpty());
	QTRY_COMPARE(library.shown().size(), 4);
	library.set_folder(snurra_library::smart_file(renamed));
	QTRY_COMPARE(library.shown().size(), 3);
	/* Removed while shown: the folder again. */
	QVERIFY(library.remove_playlist(renamed));
	QVERIFY(!snurra_library::smart_playlists().contains(renamed));
	QVERIFY(library.smart().isEmpty());
	QTRY_COMPARE(library.shown().size(), 4);
}

/*
 * Plays, last played and added (library.h, marks.h): a tune counted as
 * played is one more of its plays, a mark by hand is not; the three are
 * columns hidden until asked for, sorted by their numbers -- never played
 * after those played -- and searched by: plays:>1, played:<1d, -played,
 * added:<1d, added by its year.
 */
void embed_test::the_library_counts_plays_and_says_when_played_and_added() {
	QTemporaryDir dir;
	for (const char *file : { "often.wav", "once.wav", "never.wav" }) {
		QFile out(dir.filePath(QLatin1String(file)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	const QString often = dir.filePath(QStringLiteral("often.wav")), once = dir.filePath(QStringLiteral("once.wav"));
	auto clean = qScopeGuard([&] {
		for (const QString &path : { often, once }) {
			snurra_clear_mark(path, QStringLiteral("played"));
			snurra_clear_mark(path, QStringLiteral("plays"));
		}
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/fields"));
	});
	snurra_mark_played(often);
	snurra_mark_played(often);
	snurra_mark_played(often);
	snurra_mark_played(once);
	QCOMPARE(snurra_plays_of(snurra_marks_of(often)), 3);
	snurra_library library(dir.path());
	library.set_view(snurra_library::list_view);
	library.resize(900, 500);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
	/* By hand: played, not one more play. */
	library.mark_played({ once }, true);
	QCOMPARE(snurra_plays_of(snurra_marks_of(once)), 1);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	enum { PLAYS = 11, PLAYED = 12, ADDED = 13 };
	QCOMPARE(model->headerData(PLAYS, Qt::Horizontal).toString(), QStringLiteral("Plays"));
	QCOMPARE(model->headerData(PLAYED, Qt::Horizontal).toString(), QStringLiteral("Last played"));
	QCOMPARE(model->headerData(ADDED, Qt::Horizontal).toString(), QStringLiteral("Added"));
	for (int column : { PLAYS, PLAYED, ADDED }) QVERIFY(view->header()->isSectionHidden(column));
	auto cell = [&](const QString &path, int column) {
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data(Qt::UserRole + 1).toString() == path) return model->index(row, column).data().toString();
		return QStringLiteral("(not listed)");
	};
	QCOMPARE(cell(often, PLAYS), QStringLiteral("3"));
	QCOMPARE(cell(once, PLAYS), QStringLiteral("1"));
	QCOMPARE(cell(dir.filePath(QStringLiteral("never.wav")), PLAYS), QString());
	QVERIFY(!cell(often, PLAYED).isEmpty());
	QVERIFY(cell(dir.filePath(QStringLiteral("never.wav")), PLAYED).isEmpty());
	QTRY_VERIFY(!cell(often, ADDED).isEmpty());
	auto names = [&] {
		QStringList all = library.shown();
		for (QString &one : all) one = QFileInfo(one).completeBaseName();
		return all.join(QLatin1Char('|'));
	};
	/* Sorted by plays, most first; never played last either way. */
	view->sortByColumn(PLAYS, Qt::DescendingOrder);
	QCOMPARE(names(), QStringLiteral("often|once|never"));
	view->sortByColumn(PLAYS, Qt::AscendingOrder);
	QCOMPARE(names(), QStringLiteral("once|often|never"));
	view->sortByColumn(0, Qt::AscendingOrder);
	auto found = [&](const char *typed) {
		library.set_search(QString::fromUtf8(typed));
		QStringList all = library.shown();
		for (QString &one : all) one = QFileInfo(one).completeBaseName();
		all.sort();
		return all.join(QLatin1Char('|'));
	};
	QCOMPARE(found("plays:>1"), QStringLiteral("often"));
	QCOMPARE(found("plays:0"), QStringLiteral("never"));
	QCOMPARE(found("plays:1-5"), QStringLiteral("often|once"));
	QCOMPARE(found("played:<1d"), QStringLiteral("often|once"));
	QCOMPARE(found("played:>1d"), QString());
	QCOMPARE(found("-played:<30d"), QStringLiteral("never"));
	const QString today = QDate::currentDate().toString(Qt::ISODate);
	QCOMPARE(found(qPrintable(QStringLiteral("played:") + today)), QStringLiteral("often|once"));
	QCOMPARE(found("added:<1d"), QStringLiteral("never|often|once"));
	QCOMPARE(found("added:>2w"), QString());
	QCOMPARE(found(qPrintable(QStringLiteral("added:>=") + today.left(4))), QStringLiteral("never|often|once"));
	QCOMPARE(found("added:<2000"), QString());
	QCOMPARE(found("added:soon"), QString());   /* no moment: a word, found nowhere */
	library.set_search(QString());
}

/*
 * A person's stars and colour tag for a tune (library.h, beside.h): set by
 * hand and by the keys, shown in their columns and the colour before the
 * name, written beside the tunes and not into them, found again by a list
 * opened anew, sorted and searched by -- rating:>=4, colour:red, -colour.
 */
void embed_test::a_tunes_stars_and_colour_are_kept_beside_it_and_searched_by() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	auto clean = qScopeGuard([beside] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
	});
	QTemporaryDir dir;
	for (const char *file : { "a.wav", "b.wav", "c.wav" }) {
		QFile out(dir.filePath(QLatin1String(file)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	const QString a = dir.filePath(QStringLiteral("a.wav")), b = dir.filePath(QStringLiteral("b.wav")), c = dir.filePath(QStringLiteral("c.wav"));
	const QByteArray before = [&a] {
		QFile file(a);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	}();
	enum { RATING = 14, COLOUR = 15 };
	auto cell = [](snurra_library &library, const QString &path, int column, int role = Qt::DisplayRole) {
		QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data(Qt::UserRole + 1).toString() == path) return model->index(row, column).data(role);
		return QVariant();
	};
	auto sign = [&](snurra_library &library, const QString &path) { return cell(library, path, 0, Qt::DecorationRole).value<QPixmap>().toImage(); };
	{
		snurra_library library(dir.path());
		library.set_view(snurra_library::list_view);
		library.resize(1200, 500);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 5000);
		QTreeView *view = library.findChild<QTreeView *>();
		QCOMPARE(view->model()->headerData(RATING, Qt::Horizontal).toString(), QStringLiteral("Rating"));
		QCOMPARE(view->model()->headerData(COLOUR, Qt::Horizontal).toString(), QStringLiteral("Colour"));
		QVERIFY(!view->header()->isSectionHidden(RATING));   /* where there is room */
		QVERIFY(view->header()->isSectionHidden(COLOUR));    /* before the name already */
		const QImage plain = sign(library, a);
		library.set_rating({ a }, 4);
		library.set_colour({ a, b }, QStringLiteral("red"));
		QCOMPARE(cell(library, a, RATING).toString(), QString(4, QChar(0x2605)) + QChar(0x2606));
		QVERIFY(cell(library, c, RATING).toString().isEmpty());
		QCOMPARE(cell(library, a, COLOUR).toString(), QStringLiteral("Red"));
		QVERIFY(sign(library, a) != plain);
		QVERIFY(sign(library, c) == plain);
		QCOMPARE(snurra_read_rating_beside(a), 4);
		QCOMPARE(snurra_read_colour_beside(b), QStringLiteral("red"));
		QVERIFY(QFileInfo(dir.filePath(QLatin1String(SNURRA_BESIDE_NAME))).isFile());
		/* By the keys, on the tune chosen. */
		library.activateWindow();
		QVERIFY(QTest::qWaitForWindowActive(&library));
		view->setFocus();
		library.show_tune(c);
		QCOMPARE(library.chosen(), QStringList{ c });
		QTest::keyClick(view, Qt::Key_2, Qt::AltModifier);
		QTRY_COMPARE(snurra_read_rating_beside(c), 2);
		QTest::keyClick(view, Qt::Key_7, Qt::ControlModifier | Qt::AltModifier);
		QTRY_COMPARE(snurra_read_colour_beside(c), QStringLiteral("blue"));
		QTest::keyClick(view, Qt::Key_0, Qt::ControlModifier | Qt::AltModifier);
		QTRY_VERIFY(snurra_read_colour_beside(c).isEmpty());
		auto found = [&](const char *typed) {
			library.set_search(QString::fromUtf8(typed));
			QStringList all = library.shown();
			for (QString &one : all) one = QFileInfo(one).completeBaseName();
			all.sort();
			return all.join(QLatin1Char('|'));
		};
		QCOMPARE(found("rating:>=4"), QStringLiteral("a"));
		QCOMPARE(found("rating:1-3"), QStringLiteral("c"));
		QCOMPARE(found("rating:0"), QStringLiteral("b"));
		QCOMPARE(found("colour:red"), QStringLiteral("a|b"));
		QCOMPARE(found("color:Red"), QStringLiteral("a|b"));
		QCOMPARE(found("-colour:red"), QStringLiteral("c"));
		library.set_search(QString());
		view->sortByColumn(RATING, Qt::DescendingOrder);
		QStringList order = library.shown();
		for (QString &one : order) one = QFileInfo(one).completeBaseName();
		QCOMPARE(order.join(QLatin1Char('|')), QStringLiteral("a|c|b"));
	}
	{
		snurra_library again(dir.path());
		again.set_view(snurra_library::list_view);
		again.show();
		QTRY_VERIFY_WITH_TIMEOUT(!again.loading() && again.shown().size() == 3, 5000);
		QTRY_COMPARE(cell(again, a, RATING).toString(), QString(4, QChar(0x2605)) + QChar(0x2606));
		QCOMPARE(cell(again, b, COLOUR).toString(), QStringLiteral("Red"));
		/* Taken away: gone from beside them too. */
		again.set_rating({ a }, 0);
		again.set_colour({ a, b }, QString());
		QVERIFY(cell(again, a, RATING).toString().isEmpty());
		QCOMPARE(snurra_read_rating_beside(a), 0);
		QVERIFY(snurra_read_colour_beside(b).isEmpty());
	}
	QFile file(a);
	QVERIFY(file.open(QIODevice::ReadOnly));
	QCOMPARE(file.readAll(), before);
}

/*
 * A smart playlist of what is known of the tunes rather than their names
 * (library.h): started in, its rows come before their stars, and must be
 * found again as those come -- it said 0 of 6 -- and a play counted
 * while it is shown brings a tune into "played:<1d". Its words above the
 * list.
 */
void embed_test::a_smart_playlist_started_in_waits_for_its_tunes_tags() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	const QVariant beside = settings.value(QStringLiteral("scan/beside"));
	settings.setValue(QStringLiteral("scan/beside"), true);
	const QString starred = QStringLiteral("snurra-test-starred-%1").arg(QCoreApplication::applicationPid());
	const QString lately = QStringLiteral("snurra-test-lately-%1").arg(QCoreApplication::applicationPid());
	QTemporaryDir dir;
	const QString a = dir.filePath(QStringLiteral("a.wav")), b = dir.filePath(QStringLiteral("b.wav"));
	auto clean = qScopeGuard([&] {
		QSettings back(QStringLiteral("snurra"), QStringLiteral("snurra"));
		if (beside.isValid()) back.setValue(QStringLiteral("scan/beside"), beside);
		else back.remove(QStringLiteral("scan/beside"));
		back.remove(QStringLiteral("library/folder"));
		back.remove(QStringLiteral("library/before_crate"));
		for (const QString &one : { starred, lately }) QFile::remove(snurra_library::smart_file(one));
		for (const QString &path : { a, b }) {
			snurra_clear_mark(path, QStringLiteral("played"));
			snurra_clear_mark(path, QStringLiteral("plays"));
		}
	});
	for (const QString &path : { a, b }) {
		QFile out(path);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(make_wav(4800));
	}
	{
		snurra_library library(dir.path());
		library.set_view(snurra_library::list_view);
		library.show();
		QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 2, 5000);
		library.set_rating({ a }, 4);
		QVERIFY(library.keep_search(starred, QStringLiteral("rating:>=3")));
		QVERIFY(library.keep_search(lately, QStringLiteral("played:<1d")));
		library.set_folder(snurra_library::smart_file(starred), true);
		QTRY_COMPARE(library.shown(), QStringList{ a });
		QLabel *where = library.findChild<QLabel *>(QStringLiteral("snurra-folder-where"));
		QVERIFY2(where->text().contains(QStringLiteral("rating:>=3")), qPrintable(where->text()));
	}
	{
		snurra_library again;
		again.set_view(snurra_library::list_view);
		again.show();
		QCOMPARE(again.smart(), starred);
		QTRY_VERIFY_WITH_TIMEOUT(!again.loading(), 5000);
		QTRY_COMPARE(again.shown(), QStringList{ a });
		/* Its way up, and its words, from the start. */
		QWidget *bar = again.findChild<QWidget *>(QStringLiteral("snurra-folder-bar"));
		QVERIFY(bar && bar->isVisible());
		QVERIFY(again.findChild<QLabel *>(QStringLiteral("snurra-folder-where"))->text().contains(QStringLiteral("rating:>=3")));
		again.set_folder(snurra_library::smart_file(lately));
		QTRY_VERIFY(again.shown().isEmpty());
		snurra_mark_played(b);
		again.show_marks();
		QCOMPARE(again.shown(), QStringList{ b });
	}
}

/*
 * The related tunes (#related-pane), rekordbox's Related Tracks: under
 * the list, those listed that mix with the one chosen -- a key round the
 * wheel, a tempo within 6 % or its half or double -- nearest first by
 * tempo, key, genre and year; with none chosen, the deck heard. Shown
 * for a mouse and hidden for a finger until chosen, and the choice kept
 * only once made.
 */
void embed_test::the_library_lists_the_tunes_that_mix_with_the_one_chosen() {
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/related"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/related")); });
	snurra_library library;
	library.set_view(snurra_library::list_view);
	library.resize(900, 600);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	struct row_t {
		const char *name, *bpm, *key, *genre, *released;
	} rows[] = {
		{ "anchor", "124.0", "8A Am", "House", "2010" },
		{ "same key near", "125.0", "8A Am", "House", "2011" },
		{ "next key", "122.0", "9A Em", "House", "2009" },
		{ "half time", "62.5", "8A Am", "Dub", "2015" },
		{ "relative", "126.0", "8B C", "Pop", "1990" },
		{ "wrong key", "124.0", "3A Bbm", "House", "2010" },
		{ "too fast", "140.0", "8A Am", "House", "2010" },
		{ "no tempo", "", "8A Am", "House", "2010" },
	};
	std::vector<snurra_library_entry> entries;
	for (const row_t &row : rows) {
		snurra_library_entry one;
		one.name = QStringLiteral("host:") + QLatin1String(row.name);
		one.title = QLatin1String(row.name);
		entries.push_back(one);
	}
	library.set_entries(QStringLiteral("host"), entries);
	QStandardItemModel *model = library.findChild<QStandardItemModel *>();
	QVERIFY(model);
	/* As the scans and tags fill them: BPM 2, Key 3, Released 6, Genre 8. */
	for (int at = 0; at < model->rowCount(); ++at)
		for (const row_t &row : rows)
			if (model->item(at, 0)->text() == QLatin1String(row.name)) {
				model->item(at, 2)->setText(QLatin1String(row.bpm));
				model->item(at, 3)->setText(QLatin1String(row.key));
				model->item(at, 3)->setData(snurra_key_parse(QLatin1String(row.key)), Qt::UserRole + 2);
				model->item(at, 6)->setText(QLatin1String(row.released));
				model->item(at, 8)->setText(QLatin1String(row.genre));
			}
	QWidget *pane = library.findChild<QWidget *>(QStringLiteral("snurra-library-related"));
	QLabel *title = library.findChild<QLabel *>(QStringLiteral("snurra-related-title"));
	QTableWidget *list = library.findChild<QTableWidget *>(QStringLiteral("snurra-related-list"));
	QVERIFY(pane && title && list);
	/* For a mouse, shown, and nothing written for it. */
	QVERIFY(library.related_visible() && pane->isVisible());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("library/related")));
	QTRY_VERIFY2(title->text().contains(QLatin1String("Choose a tune")), qPrintable(title->text()));
	QVERIFY(library.related().isEmpty());
	/* The list's own first QTreeView still the list, not the pane. */
	QCOMPARE(static_cast<QWidget *>(library.findChild<QTreeView *>()), library.list());

	/* A tune chosen: what mixes with it, nearest first. */
	QVERIFY(library.show_tune(QStringLiteral("host:anchor")));
	const QStringList expected{ QStringLiteral("host:same key near"), QStringLiteral("host:half time"), QStringLiteral("host:next key"), QStringLiteral("host:relative") };
	QTRY_COMPARE(library.related(), expected);
	QCOMPARE(library.related_to(), QStringLiteral("host:anchor"));
	QVERIFY2(title->text().contains(QLatin1String("anchor")) && title->text().contains(QLatin1String("124.0 BPM")), qPrintable(title->text()));
	QVERIFY2(list->item(1, 0)->toolTip().contains(QLatin1String("double")), qPrintable(list->item(1, 0)->toolTip()));
	QCOMPARE(library.related_words(), QStringLiteral("key:~8A bpm:116.5-131.5"));
	/* Double-clicked, asked to play as the list's are. */
	QSignalSpy asked(&library, &snurra_library::play_requested);
	const QRect first = list->visualRect(list->model()->index(0, 0));
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, first.center());
	QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, first.center());
	QCOMPARE(asked.size(), 1);
	QCOMPARE(asked.first().first().toString(), QStringLiteral("host:same key near"));
	/* And dragged as the list's are: the snurra files type. */
	{
		std::unique_ptr<QMimeData> mime(snurra_library::mime_for({ library.related().first() }));
		QCOMPARE(snurra_dropped(mime.get()), QStringList{ QStringLiteral("host:same key near") });
	}

	/* None chosen: the deck heard's, 3A at 124. */
	library.list()->setFocus();
	static_cast<QTreeView *>(library.list())->selectionModel()->clear();
	QVERIFY(library.current().isEmpty());
	library.set_match(snurra_key_parse(QStringLiteral("3A")), 124, QStringLiteral("Deck A"));
	QTRY_COMPARE(library.related(), QStringList{ QStringLiteral("host:wrong key") });
	QCOMPARE(library.related_to(), QStringLiteral("Deck A"));
	QVERIFY2(title->text().contains(QLatin1String("Deck A")), qPrintable(title->text()));
	/* Its words are the search's: the same one found. */
	library.set_search(library.related_words());
	QCOMPARE(library.shown(), QStringList{ QStringLiteral("host:wrong key") });
	library.set_search(QString());

	/* Hidden for a finger while followed; shown once chosen, from "More". */
	library.set_touch(true);
	QVERIFY(!library.related_visible() && !pane->isVisible());
	QPushButton *more = library.findChild<QPushButton *>(QStringLiteral("snurra-library-more"));
	QVERIFY(more && more->isVisible());
	emit more->menu()->aboutToShow();
	QAction *followed = more->menu()->findChild<QAction *>(QStringLiteral("snurra-related-default"));
	QVERIFY(followed && followed->isChecked() && followed->text().contains(QLatin1String("hidden")));
	more->menu()->findChild<QAction *>(QStringLiteral("snurra-related-shown"))->trigger();
	QVERIFY(pane->isVisible());
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("library/related")).toString(), QStringLiteral("shown"));
	library.set_touch(false);
	library.set_related_choice(snurra_library::related_off);
	QVERIFY(!pane->isVisible());
	{
		snurra_library next;
		QCOMPARE(next.related_choice(), snurra_library::related_off);
	}
	/* Back to following: nothing kept, and shown for the mouse. */
	library.set_related_choice(snurra_library::related_follow);
	QVERIFY(pane->isVisible());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("library/related")));
}

/*
 * The library (project.md sec 3b), what snurra opens with no file: under
 * a folder, a/2.wav, a/10.wav and b/song.flac are listed -- 2 before 10 --
 * and a cover and a playlist are not. Every word typed must be found. A
 * double-click asks to play; a drag carries the snurra files type, which
 * a window takes as a drop and a desktop cannot copy; let go over nothing
 * it asks for a tile there. The window then plays a tune in place of its
 * one tile, and with several takes it as a lane of its own, paused.
 */
/*
 * The list sorted only when asked (library.h) is still in its order once
 * a search is cleared: the rows a search let back came back in the order
 * they were added -- a folder's own reading order -- which a NAS gave
 * otherwise than a local disk, and 10.wav stood before 2.wav there.
 */
void embed_test::a_search_cleared_leaves_the_list_in_its_order() {
	snurra_library library;
	library.set_view(snurra_library::list_view);
	library.show();
	std::vector<snurra_library_entry> entries;
	for (const char *name : { "delta", "charlie", "bravo", "alpha" }) {
		snurra_library_entry one;
		one.name = QStringLiteral("host:") + QLatin1String(name);
		one.title = QLatin1String(name);
		entries.push_back(one);
	}
	library.set_entries(QStringLiteral("host"), entries);
	library.findChild<QTreeView *>()->sortByColumn(0, Qt::AscendingOrder);
	const QStringList sorted{ "host:alpha", "host:bravo", "host:charlie", "host:delta" };
	QCOMPARE(library.shown(), sorted);
	library.set_search(QStringLiteral("charlie"));
	QCOMPARE(library.shown(), QStringList{ "host:charlie" });
	library.set_search(QString());
	QCOMPARE(library.shown(), sorted);
}

void embed_test::the_library_lists_finds_and_hands_out_tunes() {
	QTemporaryDir dir;
	const QStringList names{ QStringLiteral("a/2.wav"), QStringLiteral("a/10.wav"), QStringLiteral("b/song.flac"),
		                 QStringLiteral("a/cover.jpg"), QStringLiteral("a/list.m3u") };
	for (const QString &name : names) {
		QVERIFY(QDir(dir.path()).mkpath(QFileInfo(name).path()));
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		/* Long enough to be playing still when looked at: a tenth of a
		 * second, under load it had ended by then (2026-12-24). */
		file.write(make_wav(48000 * 30));
	}
	const QStringList tunes{ dir.filePath(names[0]), dir.filePath(names[1]), dir.filePath(names[2]) };
	snurra_library library(dir.path());
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	/* Their rows come with their tags, after the folder is looked through. */
	QTRY_VERIFY_WITH_TIMEOUT(!library.loading() && library.shown().size() == 3, 10000);
	QCOMPARE(library.shown(), tunes);
	library.set_search(QStringLiteral("A 10"));
	QCOMPARE(library.shown(), QStringList{ tunes[1] });
	library.set_search(QStringLiteral("song"));
	QCOMPARE(library.shown(), QStringList{ tunes[2] });
	library.set_search(QString());

	QString asked;
	connect(&library, &snurra_library::play_requested, this, [&asked](const QString &path) { asked = path; });
	QTreeView *view = library.findChild<QTreeView *>();
	QVERIFY(view);
	const QRect row = view->visualRect(view->model()->index(1, 0));
	auto rows_now = [&] {
		QStringList seen;
		for (int i = 0; i < view->model()->rowCount(); ++i) seen << view->model()->index(i, 0).data().toString();
		return seen.join(QLatin1Char(' '));
	};
	qInfo("before the click: %s", qPrintable(rows_now()));
	QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, row.center());
	QVERIFY2(asked.isEmpty(), "one click played");
	QTest::mouseDClick(view->viewport(), Qt::LeftButton, {}, row.center());
	qInfo("after it: %s, at %d %d of %d", qPrintable(rows_now()), row.center().x(), row.center().y(), view->viewport()->height());
	QCOMPARE(asked, tunes[1]);
	asked.clear();
	QTest::keyClick(view, Qt::Key_Return);
	QCOMPARE(asked, tunes[1]);

	std::unique_ptr<QMimeData> mime(snurra_library::mime_for({ tunes[0], tunes[2] }));
	QVERIFY(!mime->hasUrls());
	QVERIFY(snurra_drop_offers(mime.get()));
	QCOMPARE(snurra_dropped(mime.get()), (QStringList{ tunes[0], tunes[2] }));
	QStringList placed_out;
	library.on_dropped_nowhere = [&placed_out](const QStringList &paths, const QPoint &) { placed_out = paths; };
	library.dragged_out({ tunes[0] }, true, QPoint(-10000, -10000));
	QVERIFY2(placed_out.isEmpty(), "a drag a window took was placed as well");
	library.dragged_out({ tunes[0] }, false, library.mapToGlobal(library.rect().center()));
	QVERIFY2(placed_out.isEmpty(), "a drag let go over the library was placed");
	library.dragged_out({ tunes[0] }, false, QPoint(-10000, -10000));
	QCOMPARE(placed_out, QStringList{ tunes[0] });

	snurra_node node;
	node.play_file(tunes[0]);
	QCOMPARE(node.tile_count(), 1);
	node.play_file(tunes[1]);
	QCOMPARE(node.tile_count(), 1);
	snurra_tile *only = node.findChildren<snurra_tile *>().first();
	QTRY_COMPARE_WITH_TIMEOUT(node.findChildren<snurra_tile *>().size(), 1, 2000);
	only = node.findChildren<snurra_tile *>().first();
	QCOMPARE(only->state().source, tunes[1]);
	QVERIFY(only->playing());
	node.add_lanes({ tunes[0] }, 0);
	node.play_file(tunes[2]);
	QCOMPARE(node.tile_count(), 3);
	/* Into a window of several, a lane of its own below, coming in where
	 * the timeline ends -- "library play makes a lane" (2026-12-12). */
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->state().source == tunes[2]) {
			QCOMPARE(qMakePair(tile->row(), tile->column()), qMakePair(2, 0));
			QVERIFY(!tile->playing());
			QVERIFY(tile->lane_start_us() > 0);
		}
}

/*
 * A file dropped on a tile replaces it (the holder, 2026-11-13): A, B, C
 * in a train; a file dropped on B's middle is in B's place, between A and
 * C, at B's level, and B is gone. At the right edge it still joins the
 * train after C.
 */
void embed_test::a_file_dropped_on_a_tile_takes_its_place() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("new.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav(4800));
	file.close();
	snurra_node node;
	node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	node.add_tile(placed(QStringLiteral("c"), 0, 2));
	b->set_level(40);
	node.resize(900, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	auto drop_at = [&node, &path](const QPoint &at) {
		QMimeData mime;
		mime.setUrls({ QUrl::fromLocalFile(path) });
		QDragEnterEvent enter(at, Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &enter);
		if (!enter.isAccepted()) return false;
		QDropEvent event(QPointF(at), Qt::CopyAction, &mime, Qt::LeftButton, {});
		QCoreApplication::sendEvent(&node, &event);
		return event.isAccepted();
	};
	const QPoint middle_of_b = b->geometry().center();
	QVERIFY(drop_at(middle_of_b));
	QTRY_COMPARE_WITH_TIMEOUT(node.findChildren<snurra_tile *>().size(), 3, 2000);
	QMap<int, snurra_tile *> train;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) train.insert(tile->column(), tile);
	QCOMPARE(train.value(0)->state().source, QStringLiteral("a"));
	QCOMPARE(train.value(1)->state().source, path);
	QCOMPARE(train.value(1)->level(), 40);
	QCOMPARE(train.value(2)->state().source, QStringLiteral("c"));

	QVERIFY(drop_at(QPoint(node.width() - 2, node.height() / 3)));
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 4, 2000);
}

/*
 * A track let go over the middle of another of its window goes to a lane
 * of its own below it, keeping its time (2026-12-23; until then the two
 * traded places, the lanes' begins staying with the places, which moved
 * the track not touched along the timeline): A and B in a train, C below
 * beginning 1 s late. A let go over C's middle: a lane of its own under
 * C, at its own time, C where it was. Then, as Wayland's drag and drop, B
 * dropped on A's middle: a lane under A's.
 */
void embed_test::a_tile_dropped_on_another_trades_places() {
	snurra_node node;
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	snurra_tile *b = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	snurra_tile *c = node.add_tile(placed(QStringLiteral("c"), 1, 0));
	c->set_lane_start_us(1000000);
	node.resize(600, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	const qint64 a_at = a->lane_start_us(), c_at = c->lane_start_us();
	const QPoint on_c = node.mapToGlobal(c->geometry().center());
	emit a->handle_moved(a, node.mapToGlobal(a->geometry().center()));
	emit a->handle_moved(a, on_c);
	emit a->handle_released(a, on_c);
	QCOMPARE(c->row(), 1);
	QCOMPARE(a->row(), 2);
	QCOMPARE(c->lane_start_us(), c_at);
	QCOMPARE(a->lane_start_us(), a_at);

	/* As Wayland's drag and drop: B, its window's second tile added. */
	QTRY_VERIFY_WITH_TIMEOUT(a->geometry().top() > c->geometry().top(), 2000);
	QMimeData mime;
	mime.setData(QStringLiteral("application/x-snurra-tile"), (node.socket_path() + QStringLiteral("\n1")).toUtf8());
	const QPoint on_a = a->geometry().center();
	QDragEnterEvent enter(on_a, Qt::MoveAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &enter);
	QVERIFY(enter.isAccepted());
	QDropEvent drop(QPointF(on_a), Qt::MoveAction, &mime, Qt::LeftButton, {});
	QCoreApplication::sendEvent(&node, &drop);
	QVERIFY(drop.isAccepted());
	QCOMPARE(b->row(), a->row() + 1);
	QCOMPARE(c->lane_start_us(), c_at);
}

void embed_test::the_tempo_reaches_16_and_snaps_to_the_middle() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	QSlider *tempo = node.findChild<QSlider *>(QStringLiteral("snurra-tempo"));
	QVERIFY(tempo);
	QCOMPARE(tempo->maximum(), 160);
	QCOMPARE(tempo->minimum(), -160);
	QVERIFY2(tile->key_lock(), "key lock is off by default");
	tempo->setSliderDown(true);
	tempo->setValue(4);
	QCOMPARE(tile->tempo(), 1.0f);
	tempo->setValue(-5);
	QCOMPARE(tile->tempo(), 1.0f);
	tempo->setValue(12);
	QVERIFY(qAbs(tile->tempo() - 1.012f) < 1e-5f);
	tempo->setValue(160);
	QVERIFY(qAbs(tile->tempo() - 1.16f) < 1e-5f);
	tempo->setSliderDown(false);
	tempo->setValue(3);
	QVERIFY(qAbs(tile->tempo() - 1.003f) < 1e-5f);
}

/*
 * A jump while playing is seamless (the holder, 2026-11-13: "the jump 4
 * bars isn't transparent"): the track goes on from exactly its step past
 * where it would have been -- not short by the time the switch takes to
 * be heard, which put a 4 bar jump off the beat.
 */
void embed_test::a_jump_while_playing_lands_exactly_its_step_on() {
#ifdef CONFIG_SNURRA_DJ
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.duration_us = 60000000;
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	tile->request_playing(true);
	QTest::qWait(800);
	const int rate = tile->deck()->rate();
	const qint64 before_us = snurra_clock_us();
	const int64_t before = tile->frame_now();
	tile->jump(1, false);   /* 10 s, a track under ten minutes */
	QTest::qWait(800);
	const qint64 after_us = snurra_clock_us();
	const int64_t after = tile->frame_now();
	const int64_t expected = before + snurra_us_to_frames(after_us - before_us, rate) + snurra_us_to_frames(10000000, rate);
	const double off_ms = double(after - expected) * 1000 / rate;
	qInfo("after the jump: %.1f ms off where it would be", off_ms);
	QVERIFY2(std::abs(off_ms) < 5, qPrintable(QStringLiteral("%1 ms off its step").arg(off_ms)));

	/* A tile on its own, as a DJ player's deck: the same. */
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	/* Steady, so no beat is found and the step is 10 s, not 4 bars:
	 * make_wav repeats each 65536 frames, which reads as one. */
	file.write(make_wav_of(48000 * 40, [](int) { return 1000; }));
	file.close();
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 3000);
	deck->set_playing(true);
	QTest::qWait(800);
	const int deck_rate = deck->deck()->rate();
	const qint64 deck_before_us = snurra_clock_us();
	const int64_t deck_before = deck->frame_now();
	deck->jump(1, false);
	QTest::qWait(800);
	const int64_t deck_expected = deck_before + snurra_us_to_frames(snurra_clock_us() - deck_before_us, deck_rate)
	                              + snurra_us_to_frames(10000000, deck_rate);
	const double deck_off_ms = double(deck->frame_now() - deck_expected) * 1000 / deck_rate;
	qInfo("a deck after the jump: %.1f ms off where it would be", deck_off_ms);
	QVERIFY2(std::abs(deck_off_ms) < 5, qPrintable(QStringLiteral("a deck %1 ms off its step").arg(deck_off_ms)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Learning which control the hand moves (project.md sec 3f): a pot that
 * chatters untouched is set aside, the knob turned is bound and called
 * absolute; a note is a button; an encoder stepping about 64 relative; a
 * controller with its partner 32 above one fine control; two knobs at
 * once, or nothing, bind nothing and say so -- and only at the end.
 */
void embed_test::the_control_moved_is_told_from_the_noise() {
	qint64 now = 1000000000;
	auto event = [&now](int number, int value, snurra_midi_event::kind_t kind = snurra_midi_event::cc) {
		snurra_midi_event made;
		made.port = QStringLiteral("Controller:Port 1");
		made.number = number;
		made.value = value;
		made.kind = kind;
		made.at_us = (now += 10000);
		return made;
	};
	snurra_midi_learn learn;
	for (int i = 0; i < 30; ++i) learn.see(event(1, 40 + (i % 3) * 7));   /* a worn pot, untouched, wandering 14 */
	learn.start(now);
	QCOMPARE(learn.decide(false).state, snurra_midi_learn::verdict::waiting);
	for (int i = 0; i < 10; ++i) {
		learn.see(event(1, 40 + (i % 3) * 7));
		learn.see(event(7, i * 8));
	}
	snurra_midi_learn::verdict found = learn.decide(false);
	QCOMPARE(found.state, snurra_midi_learn::verdict::clear);
	QCOMPARE(found.control, QStringLiteral("Controller:Port 1/ch1/cc7"));
	QCOMPARE(found.kind, snurra_control_kind::absolute);
	learn.stop();

	learn.start(now);
	learn.see(event(36, 100, snurra_midi_event::note_on));
	found = learn.decide(false);
	QCOMPARE(found.kind, snurra_control_kind::button);
	QCOMPARE(found.control, QStringLiteral("Controller:Port 1/ch1/note36"));
	learn.stop();

	learn.start(now);
	for (int i = 0; i < 6; ++i) learn.see(event(20, i % 2 ? 65 : 63));
	QCOMPARE(learn.decide(false).kind, snurra_control_kind::relative);
	learn.stop();

	learn.start(now);
	for (int i = 0; i < 8; ++i) {
		learn.see(event(2, i * 15));
		learn.see(event(34, (i * 37) % 128));
	}
	found = learn.decide(false);
	QCOMPARE(found.kind, snurra_control_kind::fine);
	QCOMPARE(found.control, QStringLiteral("Controller:Port 1/ch1/cc2"));
	learn.stop();

	learn.start(now);
	for (int i = 0; i < 8; ++i) {
		learn.see(event(7, i * 15));
		learn.see(event(10, 127 - i * 15));
	}
	QCOMPARE(learn.decide(false).state, snurra_midi_learn::verdict::waiting);
	QCOMPARE(learn.decide(true).state, snurra_midi_learn::verdict::unsure);
	learn.stop();
	learn.start(now);
	QCOMPARE(learn.decide(true).state, snurra_midi_learn::verdict::unsure);
	learn.stop();

	/* The bindings as text, a name the person gave read back through it. */
	snurra_bindings bindings;
	bindings.set_alias(QStringLiteral("Controller:Port 1/ch1/cc7"), QStringLiteral("ch_a_gain"));
	bindings.bind(QStringLiteral("Controller:Port 1/ch1/cc7"), QStringLiteral("ch_1_level"), snurra_control_kind::absolute);
	bindings.bind(QStringLiteral("Controller:Port 1/ch1/note36"), QStringLiteral("ch_1_play"), snurra_control_kind::button);
	const QStringList text = bindings.lines();
	QVERIFY2(text.contains(QStringLiteral("ch_a_gain -> ch_1_level (absolute)")), qPrintable(text.join(QLatin1Char('|'))));
	snurra_bindings again;
	again.set_alias(QStringLiteral("Controller:Port 1/ch1/cc7"), QStringLiteral("ch_a_gain"));
	QVERIFY(again.read(text));
	snurra_control_kind kind = snurra_control_kind::absolute;
	QCOMPARE(again.control_for(QStringLiteral("Controller:Port 1/ch1/note36"), &kind), QStringLiteral("ch_1_play"));
	QCOMPARE(kind, snurra_control_kind::button);
	QCOMPARE(again.control_for(QStringLiteral("Controller:Port 1/ch1/cc7")), QStringLiteral("ch_1_level"));
	QVERIFY(!again.read({ QStringLiteral("not a binding") }));
	/* Both ends named (the holder: ch_a_gain -> ch_1_gain): written by the
	 * names, read back through them, kept in the settings. */
	again.set_control_name(QStringLiteral("ch_1_level"), QStringLiteral("deck_a_volume"));
	QVERIFY(again.lines().contains(QStringLiteral("ch_a_gain -> deck_a_volume (absolute)")));
	snurra_bindings named;
	named.set_alias(QStringLiteral("Controller:Port 1/ch1/cc7"), QStringLiteral("ch_a_gain"));
	named.set_control_name(QStringLiteral("ch_1_level"), QStringLiteral("deck_a_volume"));
	QVERIFY(named.read({ QStringLiteral("ch_a_gain -> deck_a_volume (absolute)") }));
	QCOMPARE(named.control_for(QStringLiteral("Controller:Port 1/ch1/cc7")), QStringLiteral("ch_1_level"));
	{
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
		named.save();
		snurra_bindings loaded;
		loaded.load();
		QCOMPARE(loaded.control_for(QStringLiteral("Controller:Port 1/ch1/cc7")), QStringLiteral("ch_1_level"));
		QCOMPARE(loaded.control_name(QStringLiteral("ch_1_level")), QStringLiteral("deck_a_volume"));
		QCOMPARE(loaded.name_of(QStringLiteral("Controller:Port 1/ch1/cc7")), QStringLiteral("ch_a_gain"));
		/* Nothing chosen writes nothing. */
		snurra_bindings().save();
		QVERIFY(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).childGroups().contains(QStringLiteral("controllers")) == false
		        || QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("controllers/bindings")).isNull());
	}
	/* A fine control: its two halves one value of 14 bits. */
	{
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
		QList<int> given;
		snurra_controller controller(
		        QString(), [&given](const QString &control, snurra_control_kind kind, const snurra_midi_event &moved) {
			        QCOMPARE(control, QStringLiteral("ch_1_tempo"));
			        QCOMPARE(kind, snurra_control_kind::fine);
			        QCOMPARE(moved.kind, snurra_midi_event::bend);
			        given << moved.value;
		        },
		        nullptr);
		controller.bindings().bind(QStringLiteral("Controller:Port 1/ch1/cc2"), QStringLiteral("ch_1_tempo"), snurra_control_kind::fine);
		controller.bindings().save();   /* it reads them again as events come */
		controller.take(event(2, 64));
		controller.take(event(34, 0));
		controller.take(event(34, 127));
		controller.take(event(2, 65));
		QCOMPARE(given, (QList<int>{ 64 * 128, 64 * 128, 64 * 128 + 127, 65 * 128 + 127 }));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	}
	/* Bound again elsewhere, a control leaves its old hardware control. */
	again.bind(QStringLiteral("Controller:Port 1/ch1/cc8"), QStringLiteral("ch_1_level"), snurra_control_kind::absolute);
	QVERIFY(again.control_for(QStringLiteral("Controller:Port 1/ch1/cc7")).isEmpty());
}

/*
 * The whole way, through ALSA's sequencer (skipped without one): a
 * sender of the test's own, deck A's level held with Alt while a worn pot
 * chatters and a fader moves -- the fader is bound, and then moves the
 * level; the pot moves nothing. The binding is kept in the settings.
 */
#ifdef CONFIG_SNURRA_DJ
/* Two decks, each with a minute of a tune, its sound opened. */
static void two_decks_loaded(snurra_dj &dj, const QTemporaryDir &dir) {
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

static snurra_tile *deck_tile(snurra_dj &dj, int deck) {
	QWidget *place = dj.findChild<QWidget *>(deck == 0 ? QStringLiteral("snurra-deck-a") : QStringLiteral("snurra-deck-b"));
	return place ? place->findChild<snurra_tile *>() : nullptr;
}

/* A key pressed, held (as many presses again as `repeats`, the
 * keyboard's own) and let go, where `widget` has the focus. */
static void hold_key(QWidget *widget, Qt::Key key, Qt::KeyboardModifiers modifiers, int repeats) {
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
#endif

/*
 * The decks' keys (project.md sec 3f, "Keys"): Mixxx's map, deck 1 under
 * the left hand and deck 2 under the right; held, play does not repeat
 * and a tempo step does.
 */
void embed_test::the_decks_keys_play_the_deck_they_name() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	snurra_tile *a = deck_tile(dj, 0);
	snurra_tile *b = deck_tile(dj, 1);
	/* Wherever in the view: on a button of its row, too. */
	QWidget *row = dj.findChild<QToolButton *>(QStringLiteral("snurra-keys-button"));
	QVERIFY(row);
	hold_key(row, Qt::Key_D, Qt::NoModifier, 5);
	QTRY_VERIFY(a->playing());
	QTest::qWait(50);
	QVERIFY(a->playing() && !b->playing());   /* once, held or not */
	QTest::keyClick(&dj, Qt::Key_L);
	QTRY_VERIFY(b->playing());
	QTest::keyClick(&dj, Qt::Key_D);
	QTRY_VERIFY(!a->playing());
	QVERIFY(b->playing());
	QTest::keyClick(&dj, Qt::Key_L);
	QTRY_VERIFY(!b->playing());
	/* The tempo, a per cent a press and held again; Shift a tenth. */
	hold_key(&dj, Qt::Key_F2, Qt::NoModifier, 2);
	QCOMPARE(std::lround(a->tempo() * 1000), 1030L);
	QCOMPARE(b->tempo(), 1.0f);
	hold_key(&dj, Qt::Key_F5, Qt::ShiftModifier, 0);
	QCOMPARE(std::lround(b->tempo() * 1000), 999L);
	/* Hot cues: Z deck 1's first, "," deck 2's second; Shift clears. */
	QCOMPARE(a->hot_cue_us(0), -1);
	QTest::keyClick(&dj, Qt::Key_Z);
	QVERIFY(a->hot_cue_us(0) >= 0);
	QTest::keyClick(&dj, Qt::Key_Comma);
	QVERIFY(b->hot_cue_us(1) >= 0 && b->hot_cue_us(0) < 0);
	QTest::keyClick(&dj, Qt::Key_Z, Qt::ShiftModifier);
	QCOMPARE(a->hot_cue_us(0), -1);
	/* A loop of 4 beats on Q, halved on W; off on 4. */
	QTest::keyClick(&dj, Qt::Key_Q);
	QVERIFY(a->looping() && !b->looping());
	QCOMPARE(a->loop_size(), 2);
	QTest::keyClick(&dj, Qt::Key_W);
	QCOMPARE(a->loop_size(), 1);
	QTest::keyClick(&dj, Qt::Key_4);
	QVERIFY(!a->looping());
	/* The crossfader: G a tenth of the way left, held further; Ctrl+G the
	 * middle; H right. */
	dj.set_crossfader(0);
	hold_key(&dj, Qt::Key_G, Qt::NoModifier, 1);
	QCOMPARE(std::lround(dj.crossfader() * 100), -40L);
	QTest::keyClick(&dj, Qt::Key_G, Qt::ControlModifier);
	QCOMPARE(dj.crossfader(), 0.0);
	QTest::keyClick(&dj, Qt::Key_H);
	QCOMPARE(std::lround(dj.crossfader() * 100), 20L);
	/* Deck 3's keys, Ctrl and deck 1's, reach no deck the view lacks:
	 * the key goes on as it would. */
	QCOMPARE(dj.deck_count(), 2);
	QTest::keyClick(&dj, Qt::Key_D, Qt::ControlModifier);
	QVERIFY(!a->playing() && !b->playing());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* A key typed into the browser's search is a letter of the search. */
void embed_test::a_key_typed_into_the_search_is_the_searchs() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	snurra_library *browser = dj.findChild<snurra_library *>();
	QLineEdit *search = nullptr;
	for (QLineEdit *one : browser->findChildren<QLineEdit *>())
		if (one->isVisible() && !search) search = one;
	QVERIFY(search);
	search->setFocus();
	QTest::keyClicks(search, QStringLiteral("dl"));
	QCOMPARE(search->text(), QStringLiteral("dl"));
	QTest::qWait(50);
	QVERIFY(!deck_tile(dj, 0)->playing() && !deck_tile(dj, 1)->playing());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Only a choice is written (the config rule, working-practice): the
 * keys' window opened and closed writes nothing; a key chosen there is
 * one line, and the key it had plays nothing more.
 */
void embed_test::a_deck_key_chosen_is_written_and_one_left_is_not() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys")); });
	auto written = [] {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.beginGroup(QStringLiteral("keys"));
		return kept.childKeys();
	};
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-keys-button"));
	QVERIFY(button);
	button->click();
	snurra_key_dialog *dialog = dj.findChild<snurra_key_dialog *>();
	QVERIFY(dialog);
	QKeySequenceEdit *play = dialog->findChild<QKeySequenceEdit *>(QStringLiteral("snurra-key-ch_1_play"));
	QVERIFY(play);
	QCOMPARE(play->keySequence(), QKeySequence(QStringLiteral("D")));
	QTest::qWait(20);
	QVERIFY2(written().isEmpty(), qPrintable(written().join(QLatin1Char(' '))));
	/* Chosen: P, which no action had. */
	play->setKeySequence(QKeySequence(QStringLiteral("P")));
	QCOMPARE(written(), QStringList{ QStringLiteral("ch_1_play") });
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("keys/ch_1_play")).toString(), QStringLiteral("P"));
	dialog->reject();
	QTest::keyClick(&dj, Qt::Key_D);
	QTest::qWait(30);
	QVERIFY(!deck_tile(dj, 0)->playing());
	QTest::keyClick(&dj, Qt::Key_P);
	QTRY_VERIFY(deck_tile(dj, 0)->playing());
	QTest::keyClick(&dj, Qt::Key_P);
	QTRY_VERIFY(!deck_tile(dj, 0)->playing());
	/* A key another action has: that one has none, as chosen too. */
	snurra_key_map keys;
	QCOMPARE(keys.key_of(QStringLiteral("ch_1_play")), QKeySequence(QStringLiteral("P")));
	QCOMPARE(keys.choose(QStringLiteral("ch_1_play"), QKeySequence(QStringLiteral("F"))), QStringLiteral("ch_1_cue"));
	QCOMPARE(keys.key_of(QStringLiteral("ch_1_cue")), QKeySequence());
	QCOMPARE(written().size(), 2);
	/* Restore Defaults: nothing written, D plays again. */
	QTRY_VERIFY(!dj.findChild<snurra_key_dialog *>());   /* the first gone */
	button->click();
	dialog = dj.findChild<snurra_key_dialog *>();
	QVERIFY(dialog);
	dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
	QVERIFY(written().isEmpty());
	dialog->reject();
	QTest::keyClick(&dj, Qt::Key_D);
	QTRY_VERIFY(deck_tile(dj, 0)->playing());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A key the build moves reaches whoever left that action alone; one
 * chosen stays, even chosen as the build's key was then.
 */
void embed_test::a_deck_key_the_build_moves_reaches_who_left_it() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys")); });
	auto build = [](const char *play, const char *cue, const char *sync) {
		QList<snurra_key_action> all = snurra_key_map::built_in(2);
		for (snurra_key_action &one : all) {
			if (one.control == QLatin1String("ch_1_play")) one.key = QKeySequence(QLatin1String(play));
			if (one.control == QLatin1String("ch_1_cue")) one.key = QKeySequence(QLatin1String(cue));
			if (one.control == QLatin1String("ch_1_sync")) one.key = QKeySequence(QLatin1String(sync));
		}
		return all;
	};
	{
		snurra_key_map old_build(build("D", "F", "1"));
		/* Play chosen as the build had it; cue another; sync left. */
		old_build.choose(QStringLiteral("ch_1_play"), QKeySequence(QStringLiteral("D")));
		old_build.choose(QStringLiteral("ch_1_cue"), QKeySequence(QStringLiteral("Ctrl+P")));
	}
	snurra_key_map new_build(build("Shift+D", "Shift+F", "Shift+1"));
	QCOMPARE(new_build.key_of(QStringLiteral("ch_1_play")), QKeySequence(QStringLiteral("D")));
	QCOMPARE(new_build.key_of(QStringLiteral("ch_1_cue")), QKeySequence(QStringLiteral("Ctrl+P")));
	QCOMPARE(new_build.key_of(QStringLiteral("ch_1_sync")), QKeySequence(QStringLiteral("Shift+1")));
	QCOMPARE(new_build.control_for(QKeyCombination(Qt::ShiftModifier, Qt::Key_1)), QStringLiteral("ch_1_sync"));
	QVERIFY(!new_build.chosen(QStringLiteral("ch_1_sync")));
	/* Followed again: the new build's. */
	new_build.follow_build(QStringLiteral("ch_1_play"));
	QCOMPARE(new_build.key_of(QStringLiteral("ch_1_play")), QKeySequence(QStringLiteral("Shift+D")));
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("keys/ch_1_play")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * As a controller's knob is learned (sec 3f): "learn" on, the pointer
 * held on a control, and a key pressed -- the key is that control's,
 * one the build gives no key too.
 */
void embed_test::a_key_pressed_while_learning_is_bound_to_the_control() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("keys")); });
	QTemporaryDir dir;
	snurra_dj dj;
	two_decks_loaded(dj, dir);
	if (!dj.take_controllers()) QSKIP("no ALSA sequencer");
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_tile *a = deck_tile(dj, 0);
	QAbstractButton *lock = nullptr;
	for (QAbstractButton *one : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QAbstractButton *>())
		if (one->accessibleName() == QLatin1String("Key lock") && one->property("snurra_control").toString() == QLatin1String("ch_1_key_lock")) lock = one;
	QVERIFY(lock);
	const bool was = a->key_lock();
	controller->set_learning(true);
	QTest::mousePress(lock, Qt::LeftButton, Qt::NoModifier, lock->rect().center());
	QVERIFY(controller->learning_now());
	QTest::keyClick(&dj, Qt::Key_P);
	QVERIFY(!controller->learning_now());
	QTest::mouseRelease(lock, Qt::LeftButton, Qt::NoModifier, lock->rect().center());
	controller->set_learning(false);
	QCOMPARE(a->key_lock(), was);   /* a learn, not a press */
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("keys/ch_1_key_lock")).toString(), QStringLiteral("P"));
	QTest::keyClick(&dj, Qt::Key_P);
	QCOMPARE(a->key_lock(), !was);
	/* A fader: no key, since a key goes one way. */
	QSlider *level = nullptr;
	for (QSlider *slider : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QSlider *>())
		if (slider->property("snurra_control").toString() == QLatin1String("ch_1_level")) level = slider;
	QVERIFY(level);
	controller->set_learning(true);
	QTest::mousePress(level, Qt::LeftButton, Qt::NoModifier, level->rect().center());
	QTest::keyClick(&dj, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
	QTest::mouseRelease(level, Qt::LeftButton, Qt::NoModifier, level->rect().center());
	controller->set_learning(false);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("keys/ch_1_level")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_controller_learned_by_holding_moves_the_deck() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *sender = nullptr;
	if (snd_seq_open(&sender, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) QSKIP("no ALSA sequencer");
	auto close_sender = qScopeGuard([sender] { snd_seq_close(sender); });
	snd_seq_set_client_name(sender, "snurra test controller");
	/* Not exported: snurra connects to it only as told, so no event comes
	 * twice. */
	const int out = snd_seq_create_simple_port(sender, "fader", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(out >= 0);

	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(sender, out, in->client(), in->port()) >= 0);
	auto send = [sender, out](int number, int value) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		snd_seq_ev_set_controller(&event, 0, number, value);
		snd_seq_event_output_direct(sender, &event);
		QTest::qWait(10);
	};
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QSlider *level = nullptr;
	for (QSlider *slider : place->findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Level")) level = slider;
	QVERIFY(level);
	QCOMPARE(level->property("snurra_control").toString(), QStringLiteral("ch_1_level"));

	for (int i = 0; i < 20; ++i) send(1, 40 + (i % 3) * 7);   /* the worn pot, wandering 14 */
	/* Learned without Alt -- the Learn button on, as where the window
	 * manager takes Alt with the pointer -- the same as with it. */
	QToolButton *learn = nullptr;
	for (QToolButton *button : dj.findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Learn controller bindings")) learn = button;
	/* On the row, or folded into its "more" where the row is full. */
	QVERIFY(learn && (learn->isVisible() || learn->property("snurra_folded").toBool()));
	learn->setChecked(true);
	QTest::mousePress(level, Qt::LeftButton, Qt::NoModifier, level->rect().center());
	for (int i = 0; i < 12; ++i) {
		send(1, 40 + (i % 3) * 7);
		send(7, 10 + i * 8);
	}
	QTest::mouseRelease(level, Qt::LeftButton, Qt::NoModifier, level->rect().center());
	learn->setChecked(false);
	snurra_bindings kept;
	kept.load();
	const QString fader = QStringLiteral("snurra test controller:fader/ch1/cc7");
	QVERIFY2(kept.control_for(fader) == QLatin1String("ch_1_level"), qPrintable(kept.lines().join(QLatin1Char('|'))));
	QVERIFY(kept.control_for(QStringLiteral("snurra test controller:fader/ch1/cc1")).isEmpty());

	send(7, 32);
	QTRY_COMPARE_WITH_TIMEOUT(tile->level(), 25, 2000);
	const int before = tile->level();
	send(1, 120);
	QTest::qWait(100);
	QCOMPARE(tile->level(), before);

	/* A cue button: a note learned onto deck A's socket plugs the
	 * listener in there, and out again. */
	QCOMPARE(dj.add_listener(QStringLiteral("null")), 0);
	QToolButton *socket = nullptr;
	for (QToolButton *button : place->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Listen here")) socket = button;
	QVERIFY(socket && socket->isVisible());
	QCOMPARE(socket->property("snurra_control").toString(), QStringLiteral("ch_1_listen"));
	auto note = [sender, out](int number) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		snd_seq_ev_set_noteon(&event, 0, number, 100);
		snd_seq_event_output_direct(sender, &event);
		snd_seq_ev_set_noteoff(&event, 0, number, 0);
		snd_seq_event_output_direct(sender, &event);
		QTest::qWait(30);
	};
	QTest::mousePress(socket, Qt::LeftButton, Qt::AltModifier, socket->rect().center());
	note(48);
	QTest::mouseRelease(socket, Qt::LeftButton, Qt::AltModifier, socket->rect().center());
	QCOMPARE(dj.plugged(0), -1);
	note(48);
	QTRY_COMPARE_WITH_TIMEOUT(dj.plugged(0), 0, 2000);
	note(48);
	QTRY_COMPARE_WITH_TIMEOUT(dj.plugged(0), -1, 2000);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The level match inside a player (project.md sec 3f): a track whose
 * analysis is kept, with the match on, plays nested at the gain its deck
 * would give it -- here a tune kept as -20 LUFS, so +6 dB toward -14 --
 * and as it is with the match off.
 */
void embed_test::a_nested_track_is_brought_to_the_level_its_deck_would_give() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("quiet.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.loudness = -20;
	grid.loudness_known = true;
	grid.peak = 0.1;
	snurra_cache_beats(path, -1, grid);
	snurra_beat_grid kept;
	QVERIFY(snurra_cached_beats(path, -1, 48000, kept));
	const float gain = snurra_loudness_gain(kept, SNURRA_LOUDNESS_REFERENCE);
	QVERIFY2(gain > 1.5f, qPrintable(QString::number(gain)));

	std::vector<snurra_tile_state> player(1);
	player[0].source = path;
	player[0].duration_us = 1000000;
	auto rendered = [&player] {
		std::unique_ptr<snurra_source> source = snurra_open_timeline(player, 48000);
		std::vector<float> out(2 * 48000);
		source->read(out.data(), 48000);
		return out;
	};
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.setValue(QStringLiteral("loudness/match"), false);
	const std::vector<float> plain = rendered();
	settings.setValue(QStringLiteral("loudness/match"), true);
	const std::vector<float> matched = rendered();
	settings.setValue(QStringLiteral("loudness/match"), false);   /* as the suite keeps it */
	int compared = 0;
	for (size_t i = 0; i < plain.size(); ++i) {
		if (std::abs(plain[i]) < 1e-3f) continue;
		QVERIFY2(std::abs(matched[i] / plain[i] - gain) < 1e-3f, qPrintable(QStringLiteral("at %1: %2").arg(i).arg(matched[i] / plain[i])));
		++compared;
	}
	QVERIFY(compared > 1000);
}

#ifdef CONFIG_SNURRA_FX
/*
 * A set through an effect plays on past its end until it has rung out,
 * its tracks closed by then. Sought back into it -- a click on its
 * waveform, play from the start -- it plays its tracks again, through
 * the effect again, where it read past the end of the closed ones.
 */
void embed_test::a_set_rung_out_plays_again_when_sought_back() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("short.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 / 2));
	}
	std::vector<snurra_tile_state> player(1);
	player[0].source = path;
	player[0].duration_us = 500000;
	snurra_desk desk;
	desk.master.kind = snurra_fx::reverb;
	desk.master.on = true;
	std::unique_ptr<snurra_source> source = snurra_open_timeline(player, 48000, desk);
	QVERIFY(source);
	std::vector<float> out(2 * 1024);
	int64_t read = 0;
	while (!source->at_end() && read < int64_t(48000) * 400) read += source->read(out.data(), 1024);
	QVERIFY(source->at_end());
	QVERIFY2(read > source->length(), qPrintable(QString::number(read)));
	source->seek(0);
	QVERIFY(!source->at_end());
	float loudest = 0;
	int64_t again = 0;
	while (again < source->length()) {
		const int n = source->read(out.data(), 1024);
		QVERIFY(n > 0 && n <= 1024);
		for (int i = 0; i < 2 * n; ++i) loudest = std::max(loudest, std::abs(out[size_t(i)]));
		again += n;
	}
	QVERIFY2(loudest > 0.05f, qPrintable(QString::number(loudest)));
}
#endif

/*
 * Sync with a player in a deck (project.md sec 3f: "sync follows the beat
 * of whichever track sounds at that moment"): two tunes with kept grids,
 * 120 BPM and 128 BPM played at 1.25, as a player in a tile. Standing in
 * the first, the tile's beat is the first's; in the second, the second's,
 * where it falls in the player's time.
 */
void embed_test::a_player_in_a_tile_beats_with_the_track_it_sounds() {
	QTemporaryDir dir;
	std::vector<snurra_tile_state> player(2);
	const double periods[2] = { 24000, 22500 };
	const double firsts[2] = { 1000, 3000 };
	for (int i = 0; i < 2; ++i) {
		const QString path = dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4 * 48000));
		file.close();
		snurra_beat_grid grid;
		grid.period = periods[i];
		grid.first = firsts[i];
		grid.confidence = 10;
		grid.rate = 48000;
		snurra_cache_beats(path, -1, grid);
		player[size_t(i)].source = path;
		player[size_t(i)].duration_us = 4000000;
		player[size_t(i)].column = i;
	}
	player[1].tempo = 1.25f;
	const snurra_timeline timeline = snurra_timeline_from(player, 48000);
	const int64_t second = timeline.start(1);
	for (int at = 0; at < 2; ++at) {
		snurra_node node;
		snurra_tile_state state;
		state.source = QStringLiteral("2 tracks");
		state.player = player;
		state.duration_us = snurra_frames_to_us(timeline.end(1), 48000);
		state.position_us = at == 0 ? 1000000 : snurra_frames_to_us(second + 48000, 48000);
		state.sampled_at_us = snurra_clock_us();
		snurra_tile *tile = node.add_tile(state);
		const double period = at == 0 ? 24000 : 22500 / 1.25;
		QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->beats().period - period) < 1e-6, 2000);
		const double first = at == 0 ? 1000 : double(second) + 3000 / 1.25;
		QVERIFY2(qAbs(tile->beats().first - first) < 1e-6, qPrintable(QStringLiteral("first beat at %1, meant %2").arg(tile->beats().first).arg(first)));
		QVERIFY(!tile->beats().loudness_known);
	}
}

/*
 * A follower behind a deck playing a whole player (project.md sec 3g):
 * it reads ahead the track the player sounds now, in that track's own
 * frames and grid, at the deck's tempo times the track's and the track's
 * key moved as the player moves it. Two tunes as a player in a tile,
 * standing in the second, played at 1.25 and two semitones up: the lead
 * is the second's file where the second is, not nothing.
 */
void embed_test::a_follower_reads_the_track_a_players_deck_sounds() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	QTemporaryDir dir;
	std::vector<snurra_tile_state> player(2);
	const double periods[2] = { 24000, 22500 };
	for (int i = 0; i < 2; ++i) {
		const QString path = dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(8 * 48000));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ periods[i], 1000.0 * (i + 1), 10, 48000 });
		player[size_t(i)].source = path;
		player[size_t(i)].duration_us = 8000000;
		player[size_t(i)].column = i;
	}
	player[1].tempo = 1.25f;
	player[1].key_shift = 2;
	const snurra_timeline timeline = snurra_timeline_from(player, 48000);
	const int64_t second = timeline.start(1);
	snurra_node node;
	snurra_tile_state state;
	state.source = QStringLiteral("2 tracks");
	state.player = player;
	state.duration_us = snurra_frames_to_us(timeline.end(1), 48000);
	state.position_us = snurra_frames_to_us(second + 48000, 48000);
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = node.add_tile(state);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(tile->beats().period - 22500 / 1.25) < 1e-6, 2000);
	tile->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->playing() && tile->deck()->heard_gain() > 0, 3000);
	const snurra_follower::lead_t lead = snurra_follower_lead({ tile });
	QVERIFY2(lead.playing, "a deck playing a player leads nothing");
	QCOMPARE(lead.source, player[1].source);
	QCOMPARE(lead.grid.period, 22500.0);
	QCOMPARE(lead.grid.first, 2000.0);
	QVERIFY2(qAbs(lead.tempo - double(tile->deck()->tempo()) * 1.25) < 1e-6, qPrintable(QString::number(lead.tempo)));
	QCOMPARE(lead.semitones, tile->key_shift() + 2);
	/* Where the second track is: a second into the player's time past
	 * its start is 1.25 s of its own, and the deck has moved on since. */
	const double expected = (double(tile->deck()->position_at(lead.at_us)) - double(second)) * 1.25;
	QVERIFY2(qAbs(double(lead.frame) - expected) < 2, qPrintable(QStringLiteral("at %1, meant %2").arg(lead.frame).arg(expected)));
	QVERIFY2(lead.frame > 0 && lead.frame < 8 * 48000, qPrintable(QString::number(lead.frame)));
#endif
}

/*
 * Two decks heard alike -- a crossfader in the middle, a controller's
 * fader a step either way -- do not turn the followers from one to the
 * other and back: each turn opened the other file, forgot the bars and
 * sought the first beat again. The deck followed is held until another is
 * heard 3 dB over it, and a quiet one is passed over.
 */
void embed_test::the_followers_keep_to_their_deck_as_another_comes_level() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_node node;
	snurra_tile *tiles[2] = {};
	for (int i = 0; i < 2; ++i) {
		const QString path = dir.filePath(QStringLiteral("tune%1.wav").arg(i));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(20 * 48000));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
		snurra_tile_state state;
		state.source = path;
		state.duration_us = 20000000;
		state.sampled_at_us = snurra_clock_us();
		tiles[i] = node.add_tile(state);
		QTRY_VERIFY_WITH_TIMEOUT(tiles[i]->beats().valid(), 2000);
		tiles[i]->set_playing(true);
	}
	const QList<snurra_tile *> both{ tiles[0], tiles[1] };
	QTRY_VERIFY_WITH_TIMEOUT(tiles[0]->deck()->heard_gain() > 0 && tiles[1]->deck()->heard_gain() > 0, 3000);
	tiles[0]->set_level(80);
	tiles[1]->set_level(60);
	QTRY_VERIFY_WITH_TIMEOUT(tiles[1]->deck()->heard_gain() < tiles[0]->deck()->heard_gain(), 2000);
	snurra_tile *led = nullptr;
	QCOMPARE(snurra_follower_lead(both, nullptr, &led).source, tiles[0]->state().source);
	QCOMPARE(led, tiles[0]);
	/* B a step over A, then under, then over: still A. */
	int turns = 0;
	for (const int b : { 82, 78, 83, 79, 84 }) {
		tiles[1]->set_level(b);
		/* Heard so by the next callback's end. */
		QTest::qWait(80);
		QVERIFY2((tiles[1]->deck()->heard_gain() > tiles[0]->deck()->heard_gain()) == (b > 80), qPrintable(QString::number(b)));
		snurra_tile *now = nullptr;
		snurra_follower_lead(both, led, &now);
		turns += now != led;
		led = now ? now : led;
	}
	QCOMPARE(turns, 0);
	QCOMPARE(led, tiles[0]);
	/* Without the deck held, the loudest of the moment: B. */
	snurra_tile *free = nullptr;
	snurra_follower_lead(both, nullptr, &free);
	QCOMPARE(free, tiles[1]);
	/* A taken well down, B clearly over it: B. */
	tiles[0]->set_level(30);
	QTRY_VERIFY_WITH_TIMEOUT(tiles[0]->deck()->heard_gain() * SNURRA_FOLLOW_OVER < tiles[1]->deck()->heard_gain(), 2000);
	QCOMPARE(snurra_follower_lead(both, led, &led).source, tiles[1]->state().source);
	QCOMPARE(led, tiles[1]);
	/* The one held stopped: the other, however quiet. */
	tiles[1]->set_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(!tiles[1]->playing(), 2000);
	snurra_follower_lead(both, led, &led);
	QCOMPARE(led, tiles[0]);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A controller's browse knob and load buttons (project.md sec 3f): a
 * relative encoder bound to browse steps the browser's choice down and
 * up the list, and deck B's load puts the chosen tune on deck B.
 */
void embed_test::a_browse_knob_and_load_buttons_fill_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	for (const QString &name : { QStringLiteral("a.wav"), QStringLiteral("b.wav"), QStringLiteral("c.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc20"), QStringLiteral("browse"), snurra_control_kind::relative);
		bindings.bind(QStringLiteral("pads/ch1/note40"), QStringLiteral("ch_2_load"), snurra_control_kind::button);
		bindings.save();
	}
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.show();
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 3, 5000);
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	qint64 at = snurra_clock_us();
	auto event = [&at](snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (at += 2000000);   /* each a second apart: the bindings read again */
		return made;
	};
	controller->take(event(snurra_midi_event::cc, 20, 1));   /* one step down: the first */
	controller->take(event(snurra_midi_event::cc, 20, 1));   /* the second */
	controller->take(event(snurra_midi_event::cc, 20, 1));   /* the third */
	controller->take(event(snurra_midi_event::cc, 20, 127)); /* one back up: the second */
	QCOMPARE(browser->chosen(), QStringList{ browser->shown().at(1) });
	controller->take(event(snurra_midi_event::note_on, 40, 100));
	QCOMPARE(dj.loaded(1), snurra_shown_name(browser->shown().at(1)));
	QVERIFY(dj.loaded(0).isEmpty());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * An encoder sending about 64 -- 65 up one, 63 down one, as many do --
 * steps the browser down three and back up one. Read as two's complement
 * only, 63 was 63 steps down, and the choice ran to the list's end.
 */
void embed_test::an_encoder_about_64_steps_both_ways() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	for (const QString &name : { QStringLiteral("a.wav"), QStringLiteral("b.wav"), QStringLiteral("c.wav"), QStringLiteral("d.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc20"), QStringLiteral("browse"), snurra_control_kind::relative);
		bindings.save();
	}
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.show();
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 4, 5000);
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	qint64 at = snurra_clock_us();
	for (int value : { 65, 65, 65, 63 }) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.number = 20;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	}
	QCOMPARE(browser->chosen(), QStringList{ browser->shown().at(1) });
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* Recordings into `dir` while it lives: the setting, taken back. */
struct recording_into {
	explicit recording_into(const QString &dir) { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("record/folder"), dir); }
	~recording_into() { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("record/folder")); }
};

/*
 * A Mixxx mapping imported (project.md sec 3f; the holder, 2026-11-21:
 * plain mappings, no JavaScript): its plain bindings move the decks from
 * whatever port sends them; a script's control and one snurra has not
 * are skipped, saying so; a binding learned for a port wins over the
 * import, and a second import replaces the first's.
 */
void embed_test::a_mixxx_mappings_plain_bindings_move_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	const QByteArray mapping = R"(<?xml version="1.0" encoding="utf-8"?>
<MixxxControllerPreset schemaVersion="1" mixxxVersion="2.5.0">
 <info><name>Test controller</name></info>
 <controller id="Test">
  <scriptfiles><file filename="Test-scripts.js" functionprefix="Test"/></scriptfiles>
  <controls>
   <control><group>[Channel1]</group><key>volume</key><status>0xB0</status><midino>0x07</midino><options><normal/></options></control>
   <control><group>[Channel2]</group><key>volume</key><status>0xB1</status><midino>0x07</midino><options><normal/></options></control>
   <control><group>[Channel2]</group><key>play</key><status>0x91</status><midino>0x3B</midino><options><normal/></options></control>
   <control><group>[Channel2]</group><key>play</key><status>0x81</status><midino>0x3B</midino><options><normal/></options></control>
   <control><group>[Channel1]</group><key>keylock</key><status>0x90</status><midino>0x40</midino><options><normal/></options></control>
   <control><group>[Master]</group><key>crossfader</key><status>0xB0</status><midino>0x08</midino><options><normal/></options></control>
   <control><group>[Channel1]</group><key>rate</key><status>0xB0</status><midino>0x09</midino><options><invert/></options></control>
   <control><group>[EqualizerRack1_[Channel1]_Effect1]</group><key>parameter1</key><status>0xB0</status><midino>16</midino></control>
   <control><group>[Channel1]</group><key>jog</key><status>0xB0</status><midino>0x20</midino><options><Script-Binding/></options></control>
   <control><group>[Channel2]</group><key>jog</key><status>0xB1</status><midino>0x13</midino><options><spread64/></options></control>
   <control><group>[QuickEffectRack1_[Channel1]]</group><key>super1</key><status>0xB0</status><midino>0x21</midino><options><normal/></options></control>
   <control><group>[Channel1]</group><key>hotcue_1_activate</key><status>0x90</status><midino>0x01</midino><options><normal/></options></control>
   <control><group>[Recording]</group><key>toggle_recording</key><status>0x90</status><midino>0x50</midino><options><normal/></options></control>
  </controls>
  <outputs>
   <output><group>[Channel2]</group><key>play_indicator</key><status>0x91</status><midino>0x3B</midino><minimum>0.5</minimum></output>
  </outputs>
 </controller>
</MixxxControllerPreset>
)";
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		QCOMPARE(bindings.import_mixxx("<html><body/></html>"), -1);
		/* Learned for one port: deck B's level from its cc 7. */
		bindings.bind(QStringLiteral("pads/ch2/cc7"), QStringLiteral("ch_2_tempo"), snurra_control_kind::absolute);
		bindings.bind(QStringLiteral("*/ch16/cc1"), QStringLiteral("crossfader"), snurra_control_kind::absolute);
		QStringList skipped;
		QCOMPARE(bindings.import_mixxx(mapping, &skipped), 11);
		QVERIFY(bindings.lines().contains(QStringLiteral("*/ch1/cc9 -> ch_1_tempo (absolute, inverted)")));
		QVERIFY(skipped.contains(QStringLiteral("[Channel1] jog: a script's")));
		QCOMPARE(skipped.size(), 1);
		QCOMPARE(bindings.control_for(QStringLiteral("Test/ch1/note1")), QStringLiteral("ch_1_hotcue_1"));
		snurra_control_kind jog_kind = snurra_control_kind::absolute;
		QCOMPARE(bindings.control_for(QStringLiteral("Test/ch2/cc19"), &jog_kind), QStringLiteral("ch_2_jog"));
		QCOMPARE(jog_kind, snurra_control_kind::relative);
		QCOMPARE(bindings.control_for(QStringLiteral("Test/ch1/cc33")), QStringLiteral("ch_1_filter"));
		/* An earlier import's binding is gone, the learned one stays. */
		QVERIFY(bindings.control_for(QStringLiteral("any/ch16/cc1")).isEmpty());
		QCOMPARE(bindings.control_for(QStringLiteral("pads/ch2/cc7")), QStringLiteral("ch_2_tempo"));
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.load(1, media));
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(a && b);
	qint64 at = snurra_clock_us();
	auto send = [&](const QString &port, int channel, snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = port;
		made.channel = channel;
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	};
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::cc, 7, 0);
	QCOMPARE(a->level(), 0);
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::cc, 8, 127);
	QCOMPARE(dj.crossfader(), 1.0);
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::cc, 16, 0);
	QVERIFY(a->state().eq.part_db(0) <= SNURRA_EQ_KILL);
	/* The tempo fader made the other way: at its top, the slowest. */
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::cc, 9, 127);
	QCOMPARE(a->tempo(), float(1 - a->tempo_range()));
	const bool playing = b->playing();
	send(QStringLiteral("Some Controller:MIDI 1"), 2, snurra_midi_event::note_on, 0x3b, 127);
	QTRY_COMPARE_WITH_TIMEOUT(b->playing(), !playing, 2000);
	/* Key lock, pressed and released: turned over once. */
	const bool locked = a->key_lock();
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::note_on, 0x40, 127);
	send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::note_off, 0x40, 0);
	QCOMPARE(a->key_lock(), !locked);
	/* Its record button: on at a press, off at the next. */
	{
		QTemporaryDir recordings;
		recording_into folder(recordings.path());
		snurra_record_button *record = dj.findChild<snurra_record_button *>();
		QVERIFY(record);
		for (bool on : { true, false }) {
			send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::note_on, 0x50, 127);
			send(QStringLiteral("Some Controller:MIDI 1"), 1, snurra_midi_event::note_off, 0x50, 0);
			QCOMPARE(record->isChecked(), on);
			QTest::qWait(60);
		}
		QCOMPARE(QDir(recordings.path()).entryList({ QStringLiteral("*.flac") }).size(), 1);
	}
	/* The port learned for moves what it was learned to, not the import's. */
	const int level = b->level();
	send(QStringLiteral("pads"), 2, snurra_midi_event::cc, 7, 0);
	QCOMPARE(b->level(), level);
	send(QStringLiteral("elsewhere"), 2, snurra_midi_event::cc, 7, 0);
	QCOMPARE(b->level(), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The rest of a DJ controller's plain controls (2026-12-10), each on the
 * screen before and out of a controller's reach: a channel's gain, its
 * EQ's kills, the loop, the jumps of bars, a bend held, the master's
 * level. Bound by a Mixxx mapping's names; the knobs on the screen named
 * so that they can be learned.
 */
void embed_test::a_mappings_mixer_and_transport_reach_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	auto control = [](const char *group, const char *key, int status, int number) {
		return QStringLiteral("<control><group>%1</group><key>%2</key><status>%3</status><midino>%4</midino></control>")
		        .arg(QLatin1String(group), QLatin1String(key)).arg(status).arg(number);
	};
	const QString mapping = QStringLiteral("<MixxxControllerPreset schemaVersion=\"1\"><controller id=\"T\"><controls>")
	                        + control("[Channel1]", "pregain", 0xB0, 10) + control("[Master]", "volume", 0xB0, 11)
	                        + control("[Channel1]", "filterLowKill", 0x90, 20) + control("[Channel1]", "reloop_exit", 0x90, 21)
	                        + control("[Channel1]", "beatjump_16_forward", 0x90, 22) + control("[Channel1]", "rate_temp_up", 0x90, 23)
	                        + control("[Channel1]", "beatloop_4_toggle", 0x90, 24) + control("[Channel1]", "beatloop_3_toggle", 0x90, 25)
	                        + control("[Channel1]", "loop_halve", 0x90, 26) + control("[Channel1]", "loop_in", 0x90, 27)
	                        + control("[Channel1]", "loop_out", 0x90, 28) + control("[Channel1]", "beatjump_size_double", 0x90, 29)
	                        + control("[Channel1]", "beatjump_1_backward", 0x90, 30) + control("[Channel1]", "slip_enabled", 0x90, 31)
	                        + control("[Channel1]", "beats_set_double", 0x90, 32)
	                        + QStringLiteral("</controls></controller></MixxxControllerPreset>");
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		QStringList skipped;
		QCOMPARE(bindings.import_mixxx(mapping.toUtf8(), &skipped), 14);
		QCOMPARE(skipped.size(), 1);   /* a loop of a length no power of two */
		bindings.save();
	}
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(60 * 48000));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(controller && a);
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->opened() && a->deck()->length() == 60 * 48000, 5000);
	qint64 at = snurra_clock_us();
	auto send = [&](snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	};
	send(snurra_midi_event::cc, 10, 127);
	QCOMPARE(a->gain_db(), 12.0f);
	send(snurra_midi_event::cc, 10, 64);
	QCOMPARE(a->gain_db(), 0.0f);
	/* A kill, and back, its knob where it was all the while. */
	a->set_eq(-6, 0, 0);
	send(snurra_midi_event::note_on, 20, 127);
	send(snurra_midi_event::note_off, 20, 0);
	QVERIFY(a->state().eq.killed(0) && !a->state().eq.killed(1));
	QCOMPARE(a->state().eq.level(0), SNURRA_EQ_KILL);
	QCOMPARE(a->state().eq.part_db(0), -6.0f);
	send(snurra_midi_event::note_on, 20, 127);
	QVERIFY(!a->state().eq.killed(0));
	QCOMPARE(a->state().eq.level(0), -6.0f);
	a->set_eq(0, 0, 0);
	/* The jump is the tile's own step, 10 s where no beat is known. */
	const int64_t from = a->frame_now();
	send(snurra_midi_event::note_on, 22, 127);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->frame_now() - from - 10 * 48000) < 480, 2000);
	a->set_playing(true);
	send(snurra_midi_event::note_on, 21, 127);
	QVERIFY(a->looping());
	send(snurra_midi_event::note_off, 21, 0);
	QVERIFY(a->looping());
	send(snurra_midi_event::note_on, 21, 127);
	QVERIFY(!a->looping());
	/* A pad of 4 beats: with no beat known, a quarter of the jump's 10 s;
	 * halved; the pad again, back to its size; again, off. */
	send(snurra_midi_event::note_on, 24, 127);
	QVERIFY(a->looping());
	QCOMPARE(a->loop_size(), 2);
	QCOMPARE(a->loop_to() - a->loop_from(), int64_t(120000));
	send(snurra_midi_event::note_on, 26, 127);
	QCOMPARE(a->loop_size(), 1);
	QCOMPARE(a->loop_to() - a->loop_from(), int64_t(60000));
	send(snurra_midi_event::note_on, 24, 127);
	QVERIFY(a->looping());
	QCOMPARE(a->loop_to() - a->loop_from(), int64_t(120000));
	send(snurra_midi_event::note_on, 24, 127);
	QVERIFY(!a->looping());
	/* By hand: in, a moment, out -- from the in to where it was. */
	send(snurra_midi_event::note_on, 27, 127);
	const int64_t in = a->loop_in_frame();
	QVERIFY(in >= 0 && !a->looping());
	QTest::qWait(400);
	send(snurra_midi_event::note_on, 28, 127);
	QVERIFY(a->looping());
	QCOMPARE(a->loop_from(), in);
	QVERIFY2(a->loop_to() - in > 48000 / 4 && a->loop_to() - in < 48000, qPrintable(QString::number(a->loop_to() - in)));
	QCOMPARE(a->loop_in_frame(), int64_t(-1));
	send(snurra_midi_event::note_on, 21, 127);
	QVERIFY(!a->looping());
	/* The jump's size doubled; a jump of one beat back, whatever the
	 * size, once the deck's own reading has found its beat (it does in
	 * this tone, at some 88 BPM: the jump above went before it had). */
	send(snurra_midi_event::note_on, 29, 127);
	QCOMPARE(a->jump_size(), 5);
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid(), 10000);
	const int64_t beat = std::llround(a->beats().period);
	const qint64 back_us = snurra_clock_us();
	const int64_t back_from = a->deck()->position_at(back_us);
	auto back_off = [&] {
		const qint64 now = snurra_clock_us();
		return a->deck()->position_at(now) - (back_from + snurra_us_to_frames(now - back_us, 48000) - beat);
	};
	send(snurra_midi_event::note_on, 30, 127);
	QTest::qWait(600);
	QVERIFY2(std::abs(back_off()) < 480, qPrintable(QStringLiteral("a beat back, %1 frames: %2 off").arg(beat).arg(back_off())));
	/* Its grid's BPM doubled by a mapping's beats_set_double. */
	send(snurra_midi_event::note_on, 32, 127);
	QVERIFY(std::abs(a->beats().period - double(beat) / 2) < 1);
	send(snurra_midi_event::note_on, 31, 127);
	QVERIFY(a->slip());
	send(snurra_midi_event::note_on, 31, 127);
	QVERIFY(!a->slip());
	/* Held for half a second, the deck gains some 20 ms on the clock, and
	 * nothing more once let go. */
	QTest::qWait(300);
	auto ahead = [a](int64_t frame, qint64 us) {
		const qint64 now = snurra_clock_us();
		return double(a->deck()->position_at(now) - frame) / 48 - double(now - us) / 1000;
	};
	int64_t frame = a->deck()->position_at(at = snurra_clock_us());
	qint64 since = at;
	send(snurra_midi_event::note_on, 23, 127);
	QTest::qWait(500);
	send(snurra_midi_event::note_off, 23, 0);
	QTest::qWait(150);
	const double gained = ahead(frame, since);
	QTest::qWait(400);
	const double later = ahead(frame, since);
	qInfo("half a second's bend: %.1f ms ahead, then %.1f", gained, later);
	QVERIFY2(gained > 14 && gained < 30, qPrintable(QString::number(gained)));
	QVERIFY2(std::abs(later - gained) < 2, qPrintable(QString::number(later)));
	QCOMPARE(a->tempo(), 1.0f);
	/* The master's level, moved with its section closed and shown when it
	 * is opened. */
	send(snurra_midi_event::cc, 11, 0);
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"));
	toggle->click();
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
	QTRY_COMPARE_WITH_TIMEOUT(mixer->master().level->value(), 0, 2000);
	send(snurra_midi_event::cc, 11, 127);
	QTRY_COMPARE_WITH_TIMEOUT(mixer->master().level->value(), 100, 2000);

	/* Learned as any other: turned by hand where no mapping says. */
	QDial *gain = mixer->strip_of(0).gain;
	QTest::mousePress(gain, Qt::LeftButton, Qt::AltModifier, gain->rect().center());
	for (int value = 10; value <= 120; value += 10) {
		at = snurra_clock_us() - 2000000;   /* now, as send() counts on */
		send(snurra_midi_event::cc, 33, value);
		QTest::qWait(20);
	}
	QTest::mouseRelease(gain, Qt::LeftButton, Qt::AltModifier, gain->rect().center());
	QTest::qWait(50);
	send(snurra_midi_event::cc, 33, 0);
	QTRY_COMPARE_WITH_TIMEOUT(a->gain_db(), -12.0f, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * dj-box's surface cannot know that snurra started again while its USB
 * stayed up: asked by controller 127 on channel 3 as snurra finds its
 * port, it says every fader and knob again (agreed with dj-box,
 * 2026-12-25). Another controller is not asked.
 */
void embed_test::a_dj_box_surface_is_asked_for_its_positions() {
#ifdef CONFIG_SNURRA_DJ
	auto open = [](const char *name, snd_seq_t **seq, int *port) {
		if (snd_seq_open(seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) return false;
		snd_seq_set_client_name(*seq, name);
		/* Exported, as the board's and the virtual surface's are: snurra
		 * finds it by itself. */
		*port = snd_seq_create_simple_port(*seq, "surface",
		                                   SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ | SND_SEQ_PORT_CAP_WRITE
		                                           | SND_SEQ_PORT_CAP_SUBS_WRITE,
		                                   SND_SEQ_PORT_TYPE_MIDI_GENERIC);
		return *port >= 0;
	};
	snd_seq_t *surface = nullptr, *other = nullptr;
	int surface_port = -1, other_port = -1;
	if (!open("dj-box surface (test)", &surface, &surface_port)) QSKIP("no ALSA sequencer");
	auto close_surface = qScopeGuard([surface] { snd_seq_close(surface); });
	QVERIFY(open("snurra test other controller", &other, &other_port));
	auto close_other = qScopeGuard([other] { snd_seq_close(other); });
	auto asked = [](snd_seq_t *seq) {
		int found = 0;
		snd_seq_event_t *event = nullptr;
		while (snd_seq_event_input(seq, &event) >= 0 && event)
			if (event->type == SND_SEQ_EVENT_CONTROLLER && event->data.control.channel == 2 && event->data.control.param == 127) ++found;
		return found;
	};
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	snurra_dj dj;
	QVERIFY(dj.take_controllers());
	int surface_asked = 0;
	QTRY_VERIFY_WITH_TIMEOUT((surface_asked += asked(surface)) == 1, 3000);
	QTest::qWait(200);
	QCOMPARE(surface_asked + asked(surface), 1);
	QCOMPARE(asked(other), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A mapping's <outputs> (project.md sec 3f): the controller's play light
 * follows deck A -- on when it plays, off when it pauses -- sent back to
 * the controller it came from, once it has been heard from; a light snurra
 * has no state for is skipped, saying so.
 */
void embed_test::a_mappings_lights_show_the_deck_playing() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *controller_seq = nullptr;
	if (snd_seq_open(&controller_seq, "default", SND_SEQ_OPEN_DUPLEX, SND_SEQ_NONBLOCK) < 0) QSKIP("no ALSA sequencer");
	auto close_controller = qScopeGuard([controller_seq] { snd_seq_close(controller_seq); });
	snd_seq_set_client_name(controller_seq, "snurra test lights");
	/* A controller's port: it sends and it takes, as hardware does. Not
	 * exported, so snurra connects to it only as told. */
	const int pad = snd_seq_create_simple_port(controller_seq, "pad",
	                                           SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(pad >= 0);
	const QByteArray mapping = R"(<?xml version="1.0" encoding="utf-8"?>
<MixxxControllerPreset schemaVersion="1" mixxxVersion="2.5.0">
 <controller id="Test">
  <controls>
   <control><group>[Channel1]</group><key>volume</key><status>0xB0</status><midino>0x07</midino></control>
  </controls>
  <outputs>
   <output><group>[Channel1]</group><key>play_indicator</key><status>0x90</status><midino>0x3B</midino><on>0x7F</on><off>0x01</off><minimum>0.5</minimum></output>
   <output><group>[Channel1]</group><key>keylock</key><status>0x90</status><midino>0x3C</midino><off>0xFF</off><minimum>0.5</minimum></output>
   <output><group>[Channel1]</group><key>vu_meter</key><status>0xB0</status><midino>0x20</midino><minimum>0.1</minimum></output>
   <output><group>[Channel1]</group><key>hotcue_3_enabled</key><status>0x90</status><midino>0x3D</midino><on>0x7F</on><off>0x00</off><minimum>0.5</minimum></output>
   <output><group>[Recording]</group><key>status</key><status>0x90</status><midino>0x3E</midino><on>0x7F</on><off>0x00</off><minimum>0.5</minimum></output>
  </outputs>
 </controller>
</MixxxControllerPreset>
)";
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		QStringList skipped;
		QCOMPARE(bindings.import_mixxx(mapping, &skipped), 1);
		QCOMPARE(skipped, QStringList{ QStringLiteral("[Channel1] vu_meter: a light snurra has no state for") });
		QCOMPARE(bindings.lights().size(), 4);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(controller_seq, pad, in->client(), in->port()) >= 0);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	/* The last velocity the pad was sent for note 0x3B, -1 for none; and
	 * for the key lock's 0x3C, whose off sends nothing. */
	int light = -1, lock = -1, hot = -1, recorded = -1;
	auto read_lights = [&] {
		snd_seq_event_t *event = nullptr;
		while (snd_seq_event_input(controller_seq, &event) >= 0 && event)
			if (event->type == SND_SEQ_EVENT_NOTEON && event->data.note.channel == 0) {
				if (event->data.note.note == 0x3b) light = event->data.note.velocity;
				if (event->data.note.note == 0x3c) lock = event->data.note.velocity;
				if (event->data.note.note == 0x3d) hot = event->data.note.velocity;
				if (event->data.note.note == 0x3e) recorded = event->data.note.velocity;
			}
		return light;
	};
	a->request_playing(false);
	QTest::qWait(300);
	QCOMPARE(read_lights(), -1);   /* not heard from yet: nothing sent */
	snd_seq_event_t moved;
	snd_seq_ev_clear(&moved);
	snd_seq_ev_set_source(&moved, pad);
	snd_seq_ev_set_subs(&moved);
	snd_seq_ev_set_direct(&moved);
	snd_seq_ev_set_controller(&moved, 0, 7, 100);
	snd_seq_event_output_direct(controller_seq, &moved);
	QTRY_COMPARE_WITH_TIMEOUT(read_lights(), 1, 2000);   /* heard from: off, as the mapping says off */
	a->request_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(read_lights(), 0x7f, 2000);
	a->request_playing(false);
	QTRY_COMPARE_WITH_TIMEOUT(read_lights(), 1, 2000);
	/* Key lock on by default (2026-11-25): its light shows it from the
	 * start, no press needed. */
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), lock), 0x7f, 2000);
	/* A hot cue's pad: dark while unset, lit once set, dark cleared. */
	a->clear_hot_cue(2);
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), hot), 0, 2000);
	a->hot_cue(2);
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), hot), 0x7f, 2000);
	a->clear_hot_cue(2);
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), hot), 0, 2000);
	/* And the record button's. */
	QTemporaryDir recordings;
	recording_into folder(recordings.path());
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), recorded), 0, 2000);
	dj.findChild<snurra_record_button *>()->click();
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), recorded), 0x7f, 2000);
	dj.findChild<snurra_record_button *>()->click();
	QTRY_COMPARE_WITH_TIMEOUT((read_lights(), recorded), 0, 2000);

	/* Another mapping from the window while it runs: its light, at once;
	 * what is no mapping changes nothing and says so. */
	QTemporaryDir dir;
	for (const auto &[name, bytes] : { std::pair{ "other.midi.xml", QByteArray(mapping).replace("0x3B", "0x44") }, { "page.xml", QByteArray("<html/>") } }) {
		QFile out(dir.filePath(QLatin1String(name)));
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(bytes);
	}
	auto said = [&dj] {
		QMessageBox *box = dj.findChild<QMessageBox *>(QStringLiteral("snurra-mapping-said"));
		const QString text = box ? box->text() : QString();
		delete box;
		return text;
	};
	QCOMPARE(dj.import_mapping(dir.filePath(QStringLiteral("other.midi.xml"))), 1);
	QVERIFY2(said().contains(QLatin1String("1")), "nothing said");
	int other = -1;
	QTRY_VERIFY_WITH_TIMEOUT(
	        [&] {
		        snd_seq_event_t *event = nullptr;
		        while (snd_seq_event_input(controller_seq, &event) >= 0 && event)
			        if (event->type == SND_SEQ_EVENT_NOTEON && event->data.note.note == 0x44) other = event->data.note.velocity;
		        return other >= 0;
	        }(),
	        2000);
	QCOMPARE(dj.import_mapping(dir.filePath(QStringLiteral("page.xml"))), -1);
	QVERIFY(said().contains(QLatin1String("page.xml")));
	snurra_bindings kept;
	kept.load();
	QCOMPARE(kept.lights().size(), 4);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * An emergency player (project.md sec 3f): a window of its own, named
 * "emergency", and the deck view, both taking controllers. A binding
 * naming the player reaches only it -- `emergency:play` plays the window
 * and not deck A, `ch_1_play` deck A and not the window -- and a note
 * learned on the window's play button replaces what played it.
 */
/* A pad of a controller bound to the main sound pad: the siren sounds
 * from its note on to its note off, and its learned name is the pad's. */
void embed_test::a_controllers_pad_plays_a_sound_while_held() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *sender = nullptr;
	if (snd_seq_open(&sender, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) QSKIP("no ALSA sequencer");
	auto close_sender = qScopeGuard([sender] { snd_seq_close(sender); });
	snd_seq_set_client_name(sender, "snurra test sound pads");
	const int out = snd_seq_create_simple_port(sender, "pads", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(out >= 0);
	{
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		settings.remove(QStringLiteral("controllers"));
		settings.remove(QStringLiteral("sounds"));
		settings.setValue(QStringLiteral("controllers/bindings"),
		                  QStringList{ QStringLiteral("snurra test sound pads:pads/ch1/note60 -> sound_pad_1 (button)") });
	}
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.take_controllers());
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(sender, out, in->client(), in->port()) >= 0);
	auto *sounds = dj.findChild<snurra_sound_fx_panel *>();
	QVERIFY(sounds);
	QCOMPARE(sounds->pad_button(0)->property("snurra_control").toString(), QStringLiteral("sound_pad_1"));
	auto send = [sender, out](bool on) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		if (on) snd_seq_ev_set_noteon(&event, 0, 60, 100);
		else snd_seq_ev_set_noteoff(&event, 0, 60, 0);
		snd_seq_event_output_direct(sender, &event);
	};
	send(true);
	QTRY_VERIFY_WITH_TIMEOUT(sounds->maker() && sounds->maker()->sounding(0), 2000);
	QTest::qWait(300);
	QVERIFY(sounds->maker()->sounding(0));   /* held: still */
	send(false);
	QTRY_VERIFY_WITH_TIMEOUT(!sounds->maker()->sounding(0), 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::each_player_takes_the_bindings_named_for_it() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *sender = nullptr;
	if (snd_seq_open(&sender, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) QSKIP("no ALSA sequencer");
	auto close_sender = qScopeGuard([sender] { snd_seq_close(sender); });
	snd_seq_set_client_name(sender, "snurra test buttons");
	const int out = snd_seq_create_simple_port(sender, "pads", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(out >= 0);
	const QString pads = QStringLiteral("snurra test buttons:pads/ch1/");
	{
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		settings.remove(QStringLiteral("controllers"));
		settings.setValue(QStringLiteral("controllers/bindings"),
		                  QStringList{ pads + QStringLiteral("note50 -> emergency:play (button)"),
		                               pads + QStringLiteral("note51 -> ch_1_play (button)") });
	}
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });

	snurra_node emergency;
	snurra_tile_state state;
	state.source = QStringLiteral("tone:330");
	state.duration_us = 60000000;
	state.controls = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *mix = emergency.add_tile(state);
	emergency.show();
	QVERIFY(emergency.take_controllers(QStringLiteral("emergency")));
	/* A second named window with a play of its own: not reached. */
	snurra_node backup;
	snurra_tile *other = backup.add_tile(state);
	backup.show();
	QVERIFY(backup.take_controllers(QStringLiteral("backup")));
	snurra_dj dj;
	dj.show();
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	for (snurra_midi_in *in : { emergency.findChild<snurra_midi_in *>(), backup.findChild<snurra_midi_in *>(), dj.findChild<snurra_midi_in *>() }) {
		QVERIFY(in);
		QVERIFY(snd_seq_connect_to(sender, out, in->client(), in->port()) >= 0);
	}
	auto note = [sender, out](int number) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		snd_seq_ev_set_noteon(&event, 0, number, 100);
		snd_seq_event_output_direct(sender, &event);
		snd_seq_ev_set_noteoff(&event, 0, number, 0);
		snd_seq_event_output_direct(sender, &event);
		QTest::qWait(30);
	};
	note(50);
	QTRY_VERIFY_WITH_TIMEOUT(mix->playing(), 2000);
	QTest::qWait(100);
	QVERIFY(!deck->playing());
	QVERIFY(!other->playing());
	note(51);
	QTRY_VERIFY_WITH_TIMEOUT(deck->playing(), 2000);
	QVERIFY(mix->playing());
	note(50);
	QTRY_VERIFY_WITH_TIMEOUT(!mix->playing(), 2000);
	QVERIFY(deck->playing());

	/* Learned on the window's play button: note 52 plays it now. */
	QWidget *play = mix->play_button();
	QVERIFY(play);
	QCOMPARE(play->property("snurra_control").toString(), QStringLiteral("play"));
	/* Without Alt -- Ctrl+L, as where the window manager takes Alt. */
	QTest::keyClick(&emergency, Qt::Key_L, Qt::ControlModifier);
	QTest::mousePress(play, Qt::LeftButton, Qt::NoModifier, play->rect().center());
	note(52);
	QTest::mouseRelease(play, Qt::LeftButton, Qt::NoModifier, play->rect().center());
	QTest::keyClick(&emergency, Qt::Key_L, Qt::ControlModifier);
	QVERIFY(!mix->playing());
	snurra_bindings kept;
	kept.load();
	QCOMPARE(kept.control_for(pads + QStringLiteral("note52")), QStringLiteral("emergency:play"));
	QVERIFY(kept.control_for(pads + QStringLiteral("note50")).isEmpty());
	QCOMPARE(kept.control_for(pads + QStringLiteral("note51")), QStringLiteral("ch_1_play"));
	QTest::qWait(1100);   /* the window reads the bindings again at most each second */
	note(52);
	QTRY_VERIFY_WITH_TIMEOUT(mix->playing(), 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The crossfader's curve (2026-12-11), a DJM's switch: smooth, equal power
 * and -3 dB a side in the middle, the default and written nowhere;
 * constant, both full in the middle; sharp, a side full until the last
 * tenth. A choice is kept and read again; "default" forgets it.
 */
void embed_test::the_crossfaders_curve_is_chosen_and_kept() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer")); });
	auto mix_of = [](snurra_dj &dj, int deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		return double(place->findChild<snurra_tile *>()->deck()->mix());
	};
	auto near = [](double a, double b) { return std::abs(a - b) < 1e-3; };
	{
		snurra_dj dj;
		for (int deck = 0; deck < 2; ++deck) {
			snurra_media media;
			media.path = QStringLiteral("tone:%1").arg(220 * (deck + 1));
			QVERIFY(dj.load(deck, media));
		}
		QVERIFY(dj.crossfader_curve().isEmpty());
		dj.set_crossfader(0);
		QVERIFY(near(mix_of(dj, 0), std::sqrt(0.5)) && near(mix_of(dj, 1), std::sqrt(0.5)));
		dj.set_crossfader(0.5);
		QVERIFY(near(mix_of(dj, 0), std::cos(0.375 * M_PI)) && near(mix_of(dj, 1), std::cos(0.125 * M_PI)));
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/crossfader_curve")));
		dj.set_crossfader_curve(QStringLiteral("constant"));
		QVERIFY(near(mix_of(dj, 0), 0.5) && near(mix_of(dj, 1), 1));
		dj.set_crossfader(0);
		QVERIFY(near(mix_of(dj, 0), 1) && near(mix_of(dj, 1), 1));
		dj.set_crossfader_curve(QStringLiteral("sharp"));
		dj.set_crossfader(0.5);
		QVERIFY(near(mix_of(dj, 0), 1) && near(mix_of(dj, 1), 1));
		dj.set_crossfader(0.95);
		QVERIFY(near(mix_of(dj, 0), 0.5) && near(mix_of(dj, 1), 1));
		dj.set_crossfader(-1);
		QVERIFY(near(mix_of(dj, 0), 1) && near(mix_of(dj, 1), 0));
	}
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("mixer/crossfader_curve")).toString(), QStringLiteral("sharp"));
	snurra_dj again;
	QCOMPARE(again.crossfader_curve(), QStringLiteral("sharp"));
	again.set_crossfader_curve(QString());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/crossfader_curve")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The tempo's range (2026-12-11), a CDJ's 6, 10, 16 and WIDE: +-16 % by
 * default and written nowhere; chosen, kept and read by a deck made
 * later; chosen on one deck, every deck's at once. A tempo beyond a
 * narrower range stays as it was.
 */
void embed_test::the_tempos_range_is_chosen_and_kept() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks")); });
	auto tile_of = [](snurra_dj &dj, int deck) {
		return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))))->findChild<snurra_tile *>();
	};
	snurra_dj dj;
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = QStringLiteral("tone:%1").arg(220 * (deck + 1));
		QVERIFY(dj.load(deck, media));
	}
	snurra_tile *a = tile_of(dj, 0), *b = tile_of(dj, 1);
	QCOMPARE(a->tempo_range(), 0.16);
	QSlider *slider = a->findChild<QSlider *>(QStringLiteral("snurra-tempo"));
	QCOMPARE(slider->maximum(), 160);
	a->set_tempo(1.1f);
	snurra_tile::choose_tempo_range(60);
	emit a->tempo_range_chosen(60);
	QCOMPARE(a->tempo_range(), 0.06);
	QCOMPARE(b->tempo_range(), 0.06);
	QCOMPARE(slider->maximum(), 60);
	QCOMPARE(slider->value(), 60);
	QCOMPARE(a->tempo(), 1.1f);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/tempo_range")).toInt(), 60);
	{
		snurra_dj again;
		snurra_media media;
		media.path = QStringLiteral("tone:330");
		QVERIFY(again.load(0, media));
		QCOMPARE(tile_of(again, 0)->tempo_range(), 0.06);
	}
	snurra_tile::choose_tempo_range(0);
	emit a->tempo_range_chosen(0);
	QCOMPARE(b->tempo_range(), 0.16);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/tempo_range")));
	/* Not one of the four, kept by hand: the default. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/tempo_range"), 77);
	QCOMPARE(snurra_tile::chosen_tempo_range(), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The channel's knob, a DJM's Sound Color FX (2026-12-11): the filter by
 * default and written nowhere; another chosen on the mixer is every
 * deck's at once, kept, said over the knob, and takes the knob where it
 * stands -- the filter let go -- either way from the middle, nothing at
 * the middle; the default again forgets it and gives the knob back to
 * the filter.
 */
void embed_test::the_channel_knob_plays_the_colour_chosen() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer")); });
	auto tile_of = [](snurra_dj &dj, int deck) {
		return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))))->findChild<snurra_tile *>();
	};
	snurra_dj dj;
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = QStringLiteral("tone:%1").arg(220 * (deck + 1));
		QVERIFY(dj.load(deck, media));
	}
	snurra_tile *a = tile_of(dj, 0), *b = tile_of(dj, 1);
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>();
	QVERIFY(mixer);
	QCOMPARE(a->colour(), int(snurra_tile::colour_filter));
	QCOMPARE(mixer->strip_of(0).filter_name->text(), QStringLiteral("FILTER"));
	a->set_filter(0.5f);
	QCOMPARE(a->deck()->filter(), 0.5f);
	mixer->choose_colour(snurra_tile::colour_space);
	QCOMPARE(a->colour(), int(snurra_tile::colour_space));
	QCOMPARE(b->colour(), int(snurra_tile::colour_space));
	QCOMPARE(mixer->strip_of(1).filter_name->text(), QStringLiteral("SPACE"));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("mixer/color_fx")).toString(), QStringLiteral("space"));
	QCOMPARE(a->deck()->filter(), 0.0f);
	snurra_fx &unit = a->deck()->fx(snurra_deck::COLOUR_UNIT);
	QVERIFY(unit.on());
	QCOMPARE(unit.kind(), snurra_fx::reverb_up);
	QCOMPARE(unit.amount(), 0.5f);
	a->set_filter(-0.25f);
	QCOMPARE(unit.kind(), snurra_fx::reverb_down);
	QCOMPARE(unit.amount(), 0.25f);
	a->set_filter(0.01f);
	QVERIFY(!unit.on());
	mixer->choose_colour(snurra_tile::colour_dub_echo);
	a->set_filter(-1);
	QCOMPARE(unit.kind(), snurra_fx::lpf_echo);
	QVERIFY(unit.on());
	mixer->choose_colour(-1);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/color_fx")));
	QVERIFY(!unit.on());
	QCOMPARE(a->deck()->filter(), -1.0f);
	QCOMPARE(mixer->strip_of(0).filter_name->text(), QStringLiteral("FILTER"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Each deck's side of the crossfader (project.md sec 3f, the layout's):
 * A and C left, B and D right by default, written nowhere. C clicked to
 * thru is out of the crossfader's reach -- full whichever way it goes --
 * and D clicked to left goes with A; both choices are kept and a deck view
 * made again has them; D clicked round to its default again forgets it.
 */
/*
 * A Traktor Kontrol S4 (traktor_s4.h; the holder, 2026-12-22): its input
 * events, as snd-usb-caiaq writes them, through a pipe in the device's
 * place. The crossfader, a channel's volume fader and EQ move the deck
 * view's at once, built in; a jog turns the deck it is beside.
 */
void embed_test::a_traktor_s4s_faders_and_jogs_move_the_decks() {
#if defined(CONFIG_SNURRA_DJ) && defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	/* A file, which a hand on the record turns (a generated tone it does not). */
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("s4.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(12 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = path;
		QVERIFY(dj.load(deck, media));
	}
	int ends[2];
	QVERIFY(::pipe(ends) == 0);
	auto close_writer = qScopeGuard([&ends] { ::close(ends[1]); });
	QVERIFY(dj.take_traktor_s4(ends[0]));
	auto send = [&ends](int type, int code, int value) {
		input_event event{};
		event.type = __u16(type);
		event.code = __u16(code);
		event.value = value;
		input_event sync{};
		sync.type = EV_SYN;
		QVERIFY(::write(ends[1], &event, sizeof event) == ssize_t(sizeof event));
		QVERIFY(::write(ends[1], &sync, sizeof sync) == ssize_t(sizeof sync));
	};
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	/* The crossfader, axis 7: all the way one way, then the other. */
	send(EV_ABS, ABS_HAT0X + 7, 0);
	QTRY_COMPARE_WITH_TIMEOUT(dj.crossfader(), -1.0, 2000);
	send(EV_ABS, ABS_HAT0X + 7, 0xfff);
	QTRY_COMPARE_WITH_TIMEOUT(dj.crossfader(), 1.0, 2000);
	/* Channel A's volume fader, axis 2, half way; its low EQ, axis 25,
	 * all the way down: killed. */
	send(EV_ABS, ABS_HAT0X + 2, 0x7ff);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->level() - 50) <= 1, 2000);
	send(EV_ABS, ABS_HAT0X + 25, 0);
	QTRY_VERIFY_WITH_TIMEOUT(a->state().eq.part_db(0) <= SNURRA_EQ_KILL, 2000);
	/* The left jog, axis 36: where it stands first, then a turn forward
	 * across its 10 bits' end at once moves deck A on, not back. */
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->length() > 0, 5000);
	a->seek_by(5000000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(a->state().position_us - 5000000) < 100000, 2000);
	/* Held by the hand, as a paused deck turned is: its sound's place. */
	auto place = [a] { return a->deck()->position_at(snurra_clock_us()); };
	const int64_t before = place();
	send(EV_ABS, ABS_HAT0X + 36, 1020);
	for (int at = 1030; at < 1024 + 300; at += 10) send(EV_ABS, ABS_HAT0X + 36, at % 1024);
	QTRY_VERIFY2_WITH_TIMEOUT(place() > before, qPrintable(QStringLiteral("%1 from %2").arg(place()).arg(before)), 2000);
#else
	QSKIP("no decks view, or no Linux input events");
#endif
}

void embed_test::each_deck_has_its_side_of_the_crossfader() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks")); });
	auto side_button = [](snurra_dj &dj, int deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		for (QToolButton *button : place->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->findChildren<QToolButton *>())
			if (button->accessibleName() == QLatin1String("Crossfader side")) return button;
		return static_cast<QToolButton *>(nullptr);
	};
	auto mix_of = [](snurra_dj &dj, int deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		return place->findChild<snurra_tile *>()->deck()->mix();
	};
	{
		snurra_dj dj;
		dj.set_deck_count(4);
		for (int deck = 0; deck < 4; ++deck) {
			snurra_media media;
			media.path = QStringLiteral("tone:%1").arg(220 * (deck + 1));
			QVERIFY(dj.load(deck, media));
		}
		QVERIFY(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).childKeys().filter(QStringLiteral("decks")).isEmpty());
		QCOMPARE(side_button(dj, 2)->text(), QStringLiteral("C: left (default)"));
		for (int click = 0; click < 3; ++click) side_button(dj, 2)->click();   /* left, right, thru */
		QCOMPARE(side_button(dj, 2)->text(), QStringLiteral("C: thru"));
		side_button(dj, 3)->click();   /* left */
		dj.set_crossfader(-1);
		QCOMPARE(mix_of(dj, 0), 1.0f);
		QVERIFY(mix_of(dj, 1) < 1e-6f);
		QCOMPARE(mix_of(dj, 2), 1.0f);
		QCOMPARE(mix_of(dj, 3), 1.0f);
		dj.set_crossfader(1);
		QVERIFY(mix_of(dj, 0) < 1e-6f);
		QCOMPARE(mix_of(dj, 2), 1.0f);
		QVERIFY(mix_of(dj, 3) < 1e-6f);
	}
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QCOMPARE(settings.value(QStringLiteral("decks/C/crossfader")).toString(), QStringLiteral("thru"));
	QCOMPARE(settings.value(QStringLiteral("decks/D/crossfader")).toString(), QStringLiteral("left"));
	QVERIFY(!settings.contains(QStringLiteral("decks/A/crossfader")));
	snurra_dj again;
	again.set_deck_count(4);
	QCOMPARE(side_button(again, 2)->text(), QStringLiteral("C: thru"));
	for (int click = 0; click < 3; ++click) side_button(again, 3)->click();   /* right, thru, default */
	QCOMPARE(side_button(again, 3)->text(), QStringLiteral("D: right (default)"));
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/D/crossfader")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The decks arranged as the controller in front of the person (project.md
 * sec 3f): by default A B above C D; arranged "C A B D", one row in that
 * order, kept, and a deck view made again has it; back to the default,
 * nothing is kept.
 */
void embed_test::the_decks_sit_as_the_person_arranged_them() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks")); });
	auto where = [](snurra_dj &dj, int deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		/* The deck grid, wherever it sits in the view's column (the
		 * player's timeline strip came above it, 2026-11-21). */
		QGridLayout *grid = nullptr;
		QLayout *view = place->parentWidget()->layout();
		/* Or the decks' slot's own layout (layout.h, 2026-12-08). */
		grid = qobject_cast<QGridLayout *>(view);
		for (int i = 0; view && i < view->count() && !grid; ++i) grid = qobject_cast<QGridLayout *>(view->itemAt(i)->layout());
		if (!grid) return QPoint(-1, -1);
		int row = -1, column = -1, rows = 0, columns = 0;
		grid->getItemPosition(grid->indexOf(place), &row, &column, &rows, &columns);
		/* Where the person put it: the mixer's column between the decks
		 * (sec 3f step 3) is not one of theirs. */
		if (QWidget *mixer = dj.findChild<QWidget *>(QStringLiteral("snurra-mixer"))) {
			int mixer_row = -1, mixer_column = -1;
			grid->getItemPosition(grid->indexOf(mixer), &mixer_row, &mixer_column, &rows, &columns);
			if (mixer_column >= 0 && column > mixer_column) --column;
		}
		return QPoint(column, row);
	};
	{
		snurra_dj dj;
		dj.set_deck_count(4);
		QCOMPARE(where(dj, 0), QPoint(0, 0));
		QCOMPARE(where(dj, 1), QPoint(1, 0));
		QCOMPARE(where(dj, 2), QPoint(0, 1));
		QCOMPARE(where(dj, 3), QPoint(1, 1));
		dj.arrange(QStringLiteral("C A B D"));
		QCOMPARE(where(dj, 2), QPoint(0, 0));
		QCOMPARE(where(dj, 0), QPoint(1, 0));
		QCOMPARE(where(dj, 1), QPoint(2, 0));
		QCOMPARE(where(dj, 3), QPoint(3, 0));
	}
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/arrangement")).toString(), QStringLiteral("C A B D"));
	snurra_dj again;
	again.set_deck_count(4);
	QCOMPARE(where(again, 2), QPoint(0, 0));
	/* Two decks of a four-deck arrangement: where they are named. */
	again.set_deck_count(2);
	QCOMPARE(where(again, 0), QPoint(0, 0));
	QCOMPARE(where(again, 1), QPoint(1, 0));
	again.arrange(QString());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/arrangement")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * snurra's own controls (controls.h; the holder, 2026-11-25: "Do not use
 * standard knobs, they are broken ... use the ones we fixed before. We
 * also need DJ-faders"). A knob: a press alone moves nothing -- Qt's dial
 * jumped to where it landed -- and held and moved up half its throw (six
 * lines), it turns half its range; a double-click puts it home. A fader:
 * pressed far from its cap it stays, dragged it moves by as much as the
 * hand, never to where the press landed, and a double-click puts it home.
 */
void embed_test::the_knob_and_the_fader_move_by_the_hand_not_the_press() {
	auto mouse = [](QWidget *on, QEvent::Type type, QPoint at, Qt::MouseButtons held) {
		QMouseEvent event(type, QPointF(at), on->mapToGlobal(QPointF(at)), Qt::LeftButton, held, Qt::NoModifier);
		QApplication::sendEvent(on, &event);
	};
	snurra_knob knob;
	knob.setRange(-100, 100);
	knob.set_home(0);
	knob.resize(40, 40);
	knob.show();
	QVERIFY(QTest::qWaitForWindowExposed(&knob));
	const int line = knob.fontMetrics().height();
	mouse(&knob, QEvent::MouseButtonPress, QPoint(2, 38), Qt::LeftButton);
	QCOMPARE(knob.value(), 0);
	mouse(&knob, QEvent::MouseMove, QPoint(2, 38 - 6 * line), Qt::LeftButton);
	mouse(&knob, QEvent::MouseButtonRelease, QPoint(2, 38 - 6 * line), Qt::NoButton);
	QVERIFY2(qAbs(knob.value() - 100) <= 2, qPrintable(QString::number(knob.value())));
	mouse(&knob, QEvent::MouseButtonDblClick, QPoint(20, 20), Qt::LeftButton);
	QCOMPARE(knob.value(), 0);

	snurra_fader fader(Qt::Vertical);
	fader.setRange(0, 100);
	fader.set_home(100);
	fader.setValue(50);
	fader.resize(3 * line, 20 * line);
	fader.show();
	QVERIFY(QTest::qWaitForWindowExposed(&fader));
	mouse(&fader, QEvent::MouseButtonPress, QPoint(line, 2), Qt::LeftButton);   /* at the top, far from the cap */
	QCOMPARE(fader.value(), 50);
	const int quarter = (fader.height() - line) / 4;
	mouse(&fader, QEvent::MouseMove, QPoint(line, 2 + quarter), Qt::LeftButton);   /* down a quarter of its travel */
	mouse(&fader, QEvent::MouseButtonRelease, QPoint(line, 2 + quarter), Qt::NoButton);
	QVERIFY2(qAbs(fader.value() - 25) <= 1, qPrintable(QString::number(fader.value())));
	mouse(&fader, QEvent::MouseButtonDblClick, QPoint(line, 2), Qt::LeftButton);
	QCOMPARE(fader.value(), 100);
}

/*
 * Key lock by default (the holder, 2026-11-25: "when speed is changed we
 * leave the pitch/tone unaltered by default, not needing to press the key
 * button first"): a new tile's state, and its deck, have it on, so a
 * tempo moved leaves the key heard where it was; taken off by hand, the
 * tempo carries the pitch, +20 % three semitones up.
 */
void embed_test::a_tempo_change_keeps_the_pitch_by_default() {
	QVERIFY(snurra_tile_state{}.key_lock);
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	snurra_tile *tile = node.add_tile(state);
	QVERIFY(tile->key_lock());
	QVERIFY(tile->deck()->key_lock());
	snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	grid.key = 0;   /* C major */
	tile->set_beats(grid);
	tile->set_tempo(1.2f);
	QCOMPARE(tile->key_heard(), 0);
	tile->set_key_lock(false);
	QVERIFY(!tile->deck()->key_lock());
	QCOMPARE(tile->key_heard(), snurra_key_shifted(0, 3));
}

/*
 * The deck's tempo (project.md sec 3f, step 2b): a long fader at the
 * deck's edge, as Traktor's and a turntable's, slower at the top. Beside
 * the mixer it shows and the panel's tempo does not; pushed up 8 % the
 * deck slows to 0.92, toward the hand it speeds up; a tempo set on the
 * tile shows on it; at a phone's width it hides and the panel's returns.
 */
void embed_test::a_deck_has_its_tempo_fader_at_its_edge() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QSlider *fader = place->findChild<QSlider *>(QStringLiteral("snurra-deck-tempo"));
	QSlider *panels = tile->findChild<QSlider *>(QStringLiteral("snurra-tempo"));
	QVERIFY(fader && panels);
	QTRY_VERIFY_WITH_TIMEOUT(fader->isEnabled(), 2000);
	QVERIFY(fader->isVisibleTo(&dj));
	QVERIFY(!panels->isVisibleTo(&dj));
	fader->setValue(80);
	QCOMPARE(tile->tempo(), 0.92f);
	fader->setValue(-30);
	QCOMPARE(tile->tempo(), 1.03f);
	tile->set_tempo(1.05f);
	QTRY_COMPARE_WITH_TIMEOUT(fader->value(), -50, 1000);
	dj.resize(412, 915);
	QTRY_VERIFY_WITH_TIMEOUT(!fader->isVisibleTo(&dj), 2000);
	QVERIFY(panels->isVisibleTo(&dj));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * No control twice on the decks (the holder, 2026-11-25: "there are quite
 * a few duplicated controls, and if we want that expanded EQ on each
 * channel we should open it manually using an EQ? button"): beside the
 * mixer a deck's tile shows none of what the head and the strip hold --
 * play, cue, sync, level, the drawn EQ -- and keeps its tempo; the strip's
 * EQ button opens the drawn EQ and closes it again; with no room for the
 * mixer, a phone's width, the tile's own come back.
 */
void embed_test::no_control_shows_twice_on_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(tile);
	auto shown = [&](const QString &name) {
		for (QWidget *one : tile->findChildren<QWidget *>())
			if ((one->accessibleName() == name || one->objectName() == name) && one->isVisibleTo(&dj)) return true;
		return false;
	};
	QTRY_VERIFY_WITH_TIMEOUT(tile->on_mixer(), 2000);
	QVERIFY(!shown(QStringLiteral("Level")));
	QVERIFY(!shown(QStringLiteral("snurra-eq")));
	/* The tempo is the deck's own fader beside the mixer (step 2b). */
	QVERIFY(!shown(QStringLiteral("snurra-tempo")));
	QVERIFY(place->findChild<QWidget *>(QStringLiteral("snurra-deck-tempo"))->isVisibleTo(&dj));
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
#ifdef CONFIG_SNURRA_EQ_LINE
	QToolButton *eq = mixer->strip_of(0).eq;
	QTRY_VERIFY_WITH_TIMEOUT(eq->isEnabled(), 2000);
	QVERIFY(!shown(QStringLiteral("snurra-filter")));
	eq->click();
	QVERIFY(tile->eq_open());
	QVERIFY(shown(QStringLiteral("snurra-eq")));
	QVERIFY(!shown(QStringLiteral("snurra-filter")));   /* the strip's knob is the filter */
	eq->click();
	QVERIFY(!shown(QStringLiteral("snurra-eq")));
#endif
	dj.resize(412, 915);
	QTRY_VERIFY_WITH_TIMEOUT(mixer->isHidden(), 2000);
	QVERIFY(!tile->on_mixer());
	QVERIFY(shown(QStringLiteral("Level")));
	/* Its knobs, a channel's EQ by default (2026-12-18). */
#ifdef CONFIG_SNURRA_EQ_LINE
	QVERIFY(shown(QStringLiteral("EQ low")) && !shown(QStringLiteral("snurra-eq")));
#else
	QVERIFY(shown(QStringLiteral("EQ low")));   /* knobs only */
#endif
	/* No strip: the tile's own filter, both ways. */
	QVERIFY(shown(QStringLiteral("snurra-filter")));
	QDial *filter = tile->findChild<QDial *>(QStringLiteral("snurra-filter"));
	filter->setValue(-40);
	QCOMPARE(tile->deck()->filter(), -0.4f);
	tile->set_filter(0.25f);
	QCOMPARE(filter->value(), 25);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The mixer between the decks (project.md sec 3f, step 3): a strip a
 * deck, in Traktor's order for four -- C A B D, facing their decks. Each
 * control is the deck's tile's own: the low knob at its end kills the low
 * part, the mid at its middle is 0 dB, the high fully up +6 dB, the gain
 * +6 dB doubles the deck's trim, the fader is its level; an EQ moved on
 * the tile shows on the knob; with no headphones the cue cannot be
 * pressed.
 */
void embed_test::the_mixer_strips_are_each_decks_own() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("strip.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	dj.set_deck_count(4);
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
	QVERIFY(mixer && mixer->isVisible());
	QCOMPARE(mixer->deck_count(), 4);
	QCOMPARE(mixer->place_of(2), 0);
	QCOMPARE(mixer->place_of(0), 1);
	QCOMPARE(mixer->place_of(1), 2);
	QCOMPARE(mixer->place_of(3), 3);
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	const snurra_mixer::strip &a = mixer->strip_of(0);
	QTRY_VERIFY_WITH_TIMEOUT(a.low->isEnabled(), 2000);
	QTest::qWait(300);   /* the level match settled */
	a.low->setValue(snurra_mixer::KILL_STEP);
	a.mid->setValue(0);
	a.high->setValue(100);
	QCOMPARE(tile->state().eq.part[0], SNURRA_EQ_KILL);
	QCOMPARE(tile->state().eq.part[1], 0.0f);
	QCOMPARE(tile->state().eq.part[2], 6.0f);
	const float before = tile->deck()->trim();
	a.gain->setValue(6);
	QCOMPARE(tile->gain_db(), 6.0f);
	QVERIFY2(qAbs(tile->deck()->trim() / before - 1.995f) < 0.01f, qPrintable(QString::number(tile->deck()->trim() / before)));
	a.fader->setValue(40);
	QCOMPARE(tile->level(), 40);
	tile->set_eq(-6, 0, 0);
	QTRY_VERIFY_WITH_TIMEOUT(a.low->value() < 0 && a.low->value() > snurra_mixer::KILL_STEP, 1000);
	QCOMPARE(a.high->value(), 0);
	QVERIFY(!a.cue->isEnabled());
	QVERIFY(!mixer->strip_of(3).fader->isEnabled());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A strip's spectrum, behind its EQ (the holder, 2026-12-14: "a spectrum
 * analyzer behind the EQ, it helps when adjusting the EQ"): a tune of two
 * sines, 100 Hz and 6 kHz, on deck A shows both, each near its -12 dBFS,
 * before the fader -- so a fader down leaves them shown -- the low one in
 * LOW's third, under MID's knob, the high one in HI's, over it; deck B,
 * empty, shows nothing; LOW killed takes the 100 Hz down and leaves the 6
 * kHz, HI killed the other way round. Light shows it on the strip's tick,
 * off hides it and the deck keeps nothing, and only a choice is kept.
 * On a phone, with no strips, the same spectrum is behind the tile's own
 * EQ line, on the line's axis.
 */
void embed_test::a_strips_spectrum_behind_its_eq_shows_the_eq_and_can_be_off() {
#ifdef CONFIG_SNURRA_EQ_LINE
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("mixer/spectrum"));
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("two.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(90 * 48000, [](int i) {
			return int(8200 * (std::sin(2 * M_PI * 100 * i / 48000.0) + std::sin(2 * M_PI * 6000 * i / 48000.0)));
		}));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	dj.set_deck_count(2);
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
	QVERIFY(mixer && mixer->isVisible());
	QCOMPARE(mixer->spectrum_shown(), QStringLiteral("full"));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	const snurra_mixer::strip &a = mixer->strip_of(0);
	const snurra_mixer::strip &b = mixer->strip_of(1);
	/* Behind the EQ's knobs (eq_knobs.h), under them, low to high
	 * across them as behind a tile's line. */
	QTRY_VERIFY_WITH_TIMEOUT(a.spectrum->isVisible() && a.spectrum->height() > 0, 2000);
	auto in_strip = [&a](QWidget *one) { return QRect(one->mapTo(a.box, QPoint()), one->size()); };
	QVERIFY(a.spectrum->geometry().contains(in_strip(a.high)));
	QVERIFY(a.spectrum->geometry().contains(in_strip(a.low)));
	QVERIFY(a.spectrum->geometry().contains(in_strip(a.filter)));
	QVERIFY(!a.spectrum->geometry().contains(a.fader->geometry()));
	QVERIFY(a.box->children().indexOf(a.spectrum) < a.box->children().indexOf(static_cast<QObject *>(a.knobs)));   /* under them */
	QCOMPARE(a.spectrum->fraction_of(250), snurra_eq_fraction_of(250));
	a.fader->setValue(0);
	tile->set_playing(true);
	auto said = [&a] {
		return QStringLiteral("100 Hz %1 dB, 1 kHz %2, 6 kHz %3").arg(a.spectrum->level_at(100)).arg(a.spectrum->level_at(1000)).arg(a.spectrum->level_at(6000));
	};
	/* 8200 of 32768: -12 dB each. */
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(100) > -16 && a.spectrum->level_at(6000) > -16, qPrintable(said()), 15000);
	QVERIFY2(a.spectrum->level_at(100) < -8 && a.spectrum->level_at(6000) < -8, qPrintable(said()));
	QVERIFY2(a.spectrum->level_at(1000) < -40, qPrintable(said()));
	QCOMPARE(b.spectrum->level_at(100), snurra_spectrum::FLOOR_DB);
	/* LOW killed: the 100 Hz falls out, smoothly; the 6 kHz stays. */
	tile->set_eq(SNURRA_EQ_KILL, 0, 0);
	/* Both at once: the bars glide, and on a busy machine the one was read
	 * a tick before the other had settled (2026-12-17). */
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(100) < -40 && a.spectrum->level_at(6000) > -16, qPrintable(said()), 10000);
	tile->set_eq(0, 0, SNURRA_EQ_KILL);
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(6000) < -40 && a.spectrum->level_at(100) > -16, qPrintable(said()), 15000);
	tile->set_eq(0, 0, 0);
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(6000) > -16, qPrintable(said()), 15000);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/spectrum")));

	mixer->set_spectrum_mode(QStringLiteral("light"));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("mixer/spectrum")).toString(), QStringLiteral("light"));
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->level_at(100) > -16, qPrintable(said()), 15000);

	mixer->set_spectrum_mode(QStringLiteral("off"));
	QTRY_VERIFY_WITH_TIMEOUT(a.spectrum->isHidden(), 1000);
	std::vector<float> kept(16);
	const uint32_t was = tile->deck()->scope(kept.data(), 16);
	QTest::qWait(300);
	QCOMPARE(tile->deck()->scope(kept.data(), 16), was);

	mixer->set_spectrum_mode(QString());
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("mixer/spectrum")));
	QTRY_VERIFY2_WITH_TIMEOUT(a.spectrum->isVisible() && a.spectrum->level_at(100) > -16, qPrintable(said()), 15000);

	/* A phone: no strips, and the spectrum behind the tile's own knobs,
	 * the channel's EQ by default (2026-12-18), as on a strip; and behind
	 * its EQ line, where the line puts each frequency, where that is
	 * chosen. */
	dj.resize(412, 915);
	QTRY_VERIFY_WITH_TIMEOUT(mixer->isHidden(), 2000);
	snurra_spectrum *behind = static_cast<snurra_spectrum *>(tile->findChild<QWidget *>(QStringLiteral("snurra-spectrum")));
	QWidget *line = tile->findChild<QWidget *>(QStringLiteral("snurra-eq"));
	QWidget *eq_knobs = tile->findChild<snurra_eq_knobs *>();
	QVERIFY(behind && line && eq_knobs);
	QTRY_VERIFY_WITH_TIMEOUT(behind->isVisible() && behind->level_at(100) > -16 && behind->level_at(6000) > -16 && behind->geometry() == eq_knobs->geometry(), 15000);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("eq/shown"), QStringLiteral("line"));
	emit snurra_eq_view::changes().changed();
	auto line_back = qScopeGuard([] {
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("eq/shown"));
		emit snurra_eq_view::changes().changed();
	});
	QTRY_VERIFY_WITH_TIMEOUT(behind->isVisible() && behind->level_at(100) > -16 && behind->level_at(6000) > -16 && behind->geometry() == line->geometry(), 15000);
	QCOMPARE(behind->fraction_of(250), snurra_eq_fraction_of(250));
	QCOMPARE(behind->geometry(), line->geometry());
	QVERIFY(behind->parentWidget() == line->parentWidget());
	QVERIFY(behind->parentWidget()->children().indexOf(behind) < behind->parentWidget()->children().indexOf(line));   /* under it */
	/* The filter turned, drawn into the line (the holder, 2026-12-14:
	 * "show the LP/HP knob on the EQ-line when it is affected"): a low
	 * pass at some 770 Hz bends the highs and leaves the lows; back at
	 * none, the line as it was. */
	mixer->set_spectrum_mode(QStringLiteral("off"));
	QTRY_VERIFY_WITH_TIMEOUT(behind->isHidden(), 1000);
	const QImage flat = line->grab().toImage();
	tile->set_filter(-0.6f);
	const QImage cut = line->grab().toImage();
	auto differ = [](const QImage &a, const QImage &b, int from, int to) {
		int changed = 0;
		for (int y = 0; y < a.height(); ++y)
			for (int x = from; x < to; ++x) changed += a.pixel(x, y) != b.pixel(x, y);
		return changed;
	};
	const int w = flat.width(), lows = differ(flat, cut, 0, w / 6), highs = differ(flat, cut, w * 3 / 4, w);
	/* The lows a pixel's shading at most, the highs bent away. */
	QVERIFY2(highs > 10 * std::max(lows, 4), qPrintable(QStringLiteral("highs %1, lows %2").arg(highs).arg(lows)));
	tile->set_filter(0);
	QCOMPARE(differ(flat, line->grab().toImage(), 0, w), 0);
	mixer->set_spectrum_mode(QString());
	mixer->set_spectrum_mode(QStringLiteral("off"));
	QTRY_VERIFY_WITH_TIMEOUT(behind->isHidden(), 1000);
	mixer->set_spectrum_mode(QString());
	tile->set_playing(false);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without the drawn EQ (CONFIG_SNURRA_EQ_LINE)");
#endif
}

/*
 * A deck's head, as Traktor's (project.md sec 3f, step 2): a 4 s WAV whose
 * kept grid says 120 BPM in A major, on deck A, shows 120.0, its key, and
 * four seconds left; its play button starts and stops the deck, and its
 * tempo moved shows in the BPM; an empty deck's head shows none of it.
 */
void embed_test::a_decks_head_shows_its_tempo_key_and_time_left() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("head.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_beat_grid grid;
	grid.period = 24000;
	grid.first = 0;
	grid.confidence = 10;
	grid.rate = 48000;
	grid.key = 9;
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_deck_head *head = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_deck_head *>();
	snurra_deck_head *empty = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	QVERIFY(head && empty);
	QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("120.0"), 5000);
	QCOMPARE(head->key_text(), snurra_key_name(9));
	QTRY_COMPARE_WITH_TIMEOUT(head->left_text(), QStringLiteral("-0:04"), 5000);
	QVERIFY(empty->bpm_text().isEmpty() && empty->left_text().isEmpty());
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QToolButton *play = nullptr;
	for (QToolButton *button : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Play or pause")) play = button;
	QVERIFY(play && play->isEnabled());
	play->click();
	QVERIFY(tile->playing());
	QTRY_VERIFY_WITH_TIMEOUT(head->left_text() == QStringLiteral("-0:03"), 2500);
	play->click();
	QVERIFY(!tile->playing());
	tile->set_tempo(1.1f);
	QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("132.0"), 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The end coming and the key against the deck heard, as Traktor's,
 * rekordbox's and Serato's heads say them: the time left red in its last
 * 30 seconds while it plays, and a deck being readied its key green where
 * it mixes with the deck heard, red where it clashes.
 */
void embed_test::a_decks_head_warns_of_the_end_and_says_if_its_key_mixes() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	auto made = [&](const QString &name, int seconds, int key) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav_of(seconds * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
		file.close();
		snurra_beat_grid grid;
		grid.period = 24000;
		grid.first = 0;
		grid.confidence = 10;
		grid.rate = 48000;
		grid.key = key;
		snurra_cache_beats(path, -1, grid);
		return path;
	};
	const int key = 9, clash = 3;
	QVERIFY(snurra_keys_mix(key, key) && !snurra_keys_mix(key, clash));
	const QString shortly = made(QStringLiteral("short.wav"), 4, key);
	const QString longer = made(QStringLiteral("long.wav"), 40, key);
	const QString clashing = made(QStringLiteral("clash.wav"), 4, clash);
	QVERIFY(!shortly.isEmpty() && !longer.isEmpty() && !clashing.isEmpty());
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = longer;
	QVERIFY(dj.load(0, media));
	media.path = shortly;
	QVERIFY(dj.load(1, media));
	snurra_deck_head *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_deck_head *>();
	snurra_deck_head *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	snurra_tile *tile_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *tile_b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(a && b && tile_a && tile_b);
	QTRY_COMPARE_WITH_TIMEOUT(a->bpm_text(), QStringLiteral("120.0"), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(b->bpm_text(), QStringLiteral("120.0"), 5000);
	/* Standing still, neither warns, and with nothing heard no key is judged. */
	QVERIFY(!a->ending() && !b->ending());
	QCOMPARE(b->key_match(), -1);
	/* A plays: 40 s left is not its end; B, readied, mixes with it. */
	tile_a->set_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(b->key_match(), 1, 3000);
	QCOMPARE(a->key_match(), -1);   /* the leader is not judged against itself */
	QVERIFY(!a->ending());
	/* B with 4 s, playing: its end is near; paused, it says nothing. */
	tile_b->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(b->ending(), 2000);
	tile_b->set_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(!b->ending(), 2000);
	/* A clashing key readied on B. */
	media.path = clashing;
	QVERIFY(dj.load(1, media));
	b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	QTRY_COMPARE_WITH_TIMEOUT(b->key_match(), 0, 5000);
	tile_a->set_playing(false);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* A track of `seconds` with a grid of `bpm` cached for it, beats from 0. */
static QString made_with_grid(const QTemporaryDir &dir, const QString &name, int seconds, double bpm, int key = -1) {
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

/*
 * The beat counter on a deck's head, as rekordbox's, Traktor's and
 * Engine's: bar.beat in a phrase of eight bars, or four where a click on
 * it chooses so, from the track's grid; and the beats to the next hot
 * cue, or to the loop's end while it loops.
 */
void embed_test::a_decks_head_counts_the_beat_in_its_phrase_and_to_what_comes() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/phrase"));
	auto clean = qScopeGuard([] { snurra_deck_head::choose_phrase_bars(8); });
	snurra_deck_head::choose_phrase_bars(8);
	QTemporaryDir dir;
	const QString path = made_with_grid(dir, QStringLiteral("count.wav"), 40, 120);
	QVERIFY(!path.isEmpty());
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_deck_head *head = place->findChild<snurra_deck_head *>();
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(head && tile);
	QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("120.0"), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("1.1"), 2000);
	QCOMPARE(head->ahead_text(), QString());   /* no cue, no loop: nothing comes */
	/* Half a second a beat: 10.6 s is beat 21 from 0, the sixth bar's
	 * second beat. */
	tile->deck()->seek(int64_t(10.6 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("6.2"), 2000);
	QCOMPARE(head->beat_counted(), int64_t(21));
	/* 17.6 s, beat 35: the ninth bar, the next phrase's first. */
	tile->deck()->seek(int64_t(17.6 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("1.4"), 2000);
	/* A hot cue at 15 s, then back to 10.6: 8.8 beats to it, the 9th. */
	tile->deck()->seek(15 * 48000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile->frame_now() - 15 * 48000) < 480, 2000);
	tile->hot_cue(0);
	QVERIFY(tile->hot_cue_us(0) >= 0);
	tile->deck()->seek(int64_t(10.6 * 48000));
	QTRY_COMPARE_WITH_TIMEOUT(head->ahead_text(), QStringLiteral("cue 9"), 2000);
	QCOMPARE(head->beats_ahead(), 9);
	/* A click on the count: phrases of four bars, every deck's, kept. */
	QLabel *count = place->findChild<QLabel *>(QStringLiteral("snurra-deck-count"));
	QVERIFY(count && count->isVisible());
	QVERIFY2(count->width() >= count->sizeHint().width(), qPrintable(QStringLiteral("%1 of %2").arg(count->width()).arg(count->sizeHint().width())));
	QTest::mouseClick(count, Qt::LeftButton);
	QCOMPARE(snurra_deck_head::phrase_bars(), 4);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/phrase")).toInt(), 4);
	QTRY_COMPARE_WITH_TIMEOUT(head->count_text(), QStringLiteral("2.2"), 2000);
	/* Looping, what comes is the loop's end. */
	tile->set_loop(true);
	QVERIFY(tile->looping());
	QTRY_VERIFY_WITH_TIMEOUT(head->ahead_text().startsWith(QStringLiteral("loop ")), 2000);
	const int to_end = int(std::ceil(double(tile->loop_to() - tile->frame_now()) / 24000 - 1e-6));
	QCOMPARE(head->beats_ahead(), to_end);
	tile->set_loop(false);
	/* And eight again, the default, kept as no key. */
	QTest::mouseClick(count, Qt::LeftButton);
	QCOMPARE(snurra_deck_head::phrase_bars(), 8);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/phrase")));
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/head-count.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The sync's lead, Traktor's and rekordbox's MASTER: the deck heard most,
 * said on every head -- "LEAD" on it, "to A" on the rest -- and locked on
 * a deck by a click on its head, every sync then going there.
 */
void embed_test::every_head_says_which_deck_leads_the_sync_and_it_locks() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString slow = made_with_grid(dir, QStringLiteral("120.wav"), 30, 120);
	const QString middle = made_with_grid(dir, QStringLiteral("125.wav"), 30, 125);
	const QString fast = made_with_grid(dir, QStringLiteral("130.wav"), 30, 130);
	QVERIFY(!slow.isEmpty() && !middle.isEmpty() && !fast.isEmpty());
	const snurra_tile::sync_t was = snurra_tile::chosen_sync();
	auto back = qScopeGuard([was] { snurra_tile::choose_sync(was); });
	snurra_tile::choose_sync(snurra_tile::sync_tempo);
	snurra_dj dj;
	dj.resize(1600, 1000);
	dj.set_deck_count(4);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	const QString paths[3] = { slow, middle, fast };
	for (int i = 0; i < 3; ++i) {
		media.path = paths[i];
		QVERIFY(dj.load(i, media));
	}
	auto head_of = [&dj](int i) { return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))))->findChild<snurra_deck_head *>(); };
	auto tile_of = [&dj](int i) { return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))))->findChild<snurra_tile *>(); };
	for (int i = 0; i < 3; ++i) QTRY_VERIFY_WITH_TIMEOUT(!head_of(i)->bpm_text().isEmpty() && head_of(i)->bpm_text() != QStringLiteral("--"), 5000);
	/* Nothing heard, nothing leads. */
	QCOMPARE(dj.sync_lead(), -1);
	QCOMPARE(head_of(0)->lead_text(), QString());
	/* A and B playing: A heard first leads, every head says so. */
	tile_of(0)->set_playing(true);
	tile_of(1)->set_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(dj.sync_lead(), 0, 3000);
	QVERIFY(!dj.sync_lead_locked());
	QTRY_COMPARE_WITH_TIMEOUT(head_of(0)->lead_text(), QStringLiteral("LEAD"), 2000);
	for (int i = 1; i < 4; ++i) QCOMPARE(head_of(i)->lead_text(), QStringLiteral("to A"));
	QVERIFY(!head_of(0)->lead_framed());
	/* Locked on C, which stands: every head says C, and B's sync goes to
	 * C's tempo, not to A, which is heard. */
	QLabel *lead_c = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-c"))->findChild<QLabel *>(QStringLiteral("snurra-deck-lead"));
	QVERIFY(lead_c && lead_c->isVisible());
	QTest::mouseClick(lead_c, Qt::LeftButton);
	QCOMPARE(dj.sync_lead(), 2);
	QVERIFY(dj.sync_lead_locked());
	QCOMPARE(head_of(2)->lead_text(), QStringLiteral("LEAD"));
	QVERIFY(head_of(2)->lead_framed());
	for (int i : { 0, 1, 3 }) QCOMPARE(head_of(i)->lead_text(), QStringLiteral("to C"));
	QTest::qWait(300);   /* a tick of the matches: the lock holds over the deck heard */
	QCOMPARE(dj.sync_lead(), 2);
	tile_of(1)->request_sync();
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile_of(1)->tempo() - 130.0 / 125) < 0.002, 2000);
	/* Let go by a click on the locked one: the deck heard leads again,
	 * and B's sync goes to A. */
	QTest::mouseClick(lead_c, Qt::LeftButton);
	QVERIFY(!dj.sync_lead_locked());
	QTRY_COMPARE_WITH_TIMEOUT(dj.sync_lead(), 0, 2000);
	QTRY_COMPARE_WITH_TIMEOUT(head_of(2)->lead_text(), QStringLiteral("to A"), 2000);
	tile_of(1)->request_sync();
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile_of(1)->tempo() - 120.0 / 125) < 0.002, 2000);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/head-lead.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	for (int i = 0; i < 2; ++i) tile_of(i)->set_playing(false);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* The tempo fader's reach and key lock on the head, as Traktor's and
 * rekordbox's say them: "+-16%" (the sign the plus-minus) by default,
 * a range chosen in its place; a padlock while key lock holds. */
void embed_test::a_decks_head_shows_its_tempo_range_and_key_lock() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = made_with_grid(dir, QStringLiteral("range.wav"), 10, 120, 9);
	QVERIFY(!path.isEmpty());
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_deck_head *head = place->findChild<snurra_deck_head *>();
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(head && tile);
	const int range_was = snurra_tile::chosen_tempo_range();
	auto back = qScopeGuard([range_was] { snurra_tile::choose_tempo_range(range_was); });
	tile->set_tempo_range(160);
	QTRY_COMPARE_WITH_TIMEOUT(head->range_text(), QStringLiteral("\u00b116%"), 2000);
	tile->set_tempo_range(60);
	QTRY_COMPARE_WITH_TIMEOUT(head->range_text(), QStringLiteral("\u00b16%"), 2000);
	QLabel *range = place->findChild<QLabel *>(QStringLiteral("snurra-deck-range"));
	QVERIFY(range && range->isVisible() && range->width() >= range->sizeHint().width());
	tile->set_key_lock(false);
	QTRY_VERIFY_WITH_TIMEOUT(!head->lock_shown(), 2000);
	tile->set_key_lock(true);
	QTRY_VERIFY_WITH_TIMEOUT(head->lock_shown(), 2000);
	QWidget *lock = place->findChild<QWidget *>(QStringLiteral("snurra-deck-key-lock"));
	QVERIFY(lock && lock->isVisible());
	tile->set_key_lock(false);
	QTRY_VERIFY_WITH_TIMEOUT(!head->lock_shown(), 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The time on a deck's head, played or left, as rekordbox's, Serato's and
 * Traktor's: a click on it switches every deck's, kept as the person's
 * choice, the time left (the default) kept as no key at all.
 */
void embed_test::a_decks_time_shows_played_or_left_as_chosen() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/time"));
	auto clean = qScopeGuard([] { snurra_deck_head::choose_elapsed(false); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("time.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.load(1, media));
	snurra_deck_head *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_deck_head *>();
	snurra_deck_head *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	QVERIFY(a && b);
	QTRY_COMPARE_WITH_TIMEOUT(a->left_text(), QStringLiteral("-0:04"), 5000);
	QLabel *time = nullptr;
	for (QLabel *one : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QLabel *>())
		if (one->accessibleName() == QLatin1String("Time left")) time = one;
	QVERIFY(time && time->isVisible());
	QTest::mouseClick(time, Qt::LeftButton);
	QTRY_COMPARE_WITH_TIMEOUT(a->left_text(), QStringLiteral("0:00"), 2000);
	QTRY_COMPARE_WITH_TIMEOUT(b->left_text(), QStringLiteral("0:00"), 2000);   /* every deck's */
	QCOMPARE(time->accessibleName(), QStringLiteral("Time played"));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/time")).toString(), QStringLiteral("elapsed"));
	QTest::mouseClick(time, Qt::LeftButton);
	QTRY_COMPARE_WITH_TIMEOUT(a->left_text(), QStringLiteral("-0:04"), 2000);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/time")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Each built-in layout's deck shows its tempo, key and time left whole,
 * at a size it is made for: in Traktor's, at 1600 x 900, the BPM and the
 * key were not drawn at all (Xvfb, 2026-12-24), the time and the tempo
 * moved beside them -- the tunes loaded before the window was shown, as
 * main() does, their numbers' parts never laid out again.
 */
void embed_test::every_layouts_deck_shows_its_numbers_whole() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("numbers.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_beat_grid grid;
	grid.period = 24000;
	grid.first = 0;
	grid.confidence = 10;
	grid.rate = 48000;
	grid.key = 9;
	snurra_cache_beats(path, -1, grid);
	/* Each as a view opens with it chosen, and as it is switched to. */
	for (const bool at_start : { true, false })
		for (const QString &builtin : snurra_dj::builtin_layouts()) {
			const QSize size = builtin == QLatin1String("phone") ? QSize(412, 683) : builtin == QLatin1String("phone-wide") ? QSize(860, 364) : QSize(1600, 900);
			if (at_start) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/layout"), builtin);
			else QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
			/* At the start as snurra's main() opens it: the tunes given
			 * loaded before the window is shown, and what the load asks
			 * of the layouts answered while it is not. */
			snurra_dj dj;
			dj.resize(size);
			snurra_media media;
			media.path = path;
			if (at_start) {
				QVERIFY(dj.load(0, media));
				QTest::qWait(300);
			}
			dj.show();
			QVERIFY(QTest::qWaitForWindowExposed(&dj));
			if (!at_start) {
				QVERIFY(dj.load(0, media));
				QString why;
				QVERIFY2(dj.set_layout(builtin, &why), qPrintable(builtin + QStringLiteral(": ") + why));
				dj.resize(size);
			}
			QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
			snurra_deck_head *head = deck->findChild<snurra_deck_head *>();
			QVERIFY(head);
			QTRY_COMPARE_WITH_TIMEOUT(head->bpm_text(), QStringLiteral("120.0"), 5000);
			QTest::qWait(300);
			for (const char *name : { "Tempo, beats a minute", "Key as heard", "Time left", "Tempo moved" }) {
				QLabel *label = nullptr;
				for (QLabel *one : deck->findChildren<QLabel *>())
					if (one->accessibleName() == QLatin1String(name)) label = one;
				QVERIFY2(label, name);
				const int needs = label->fontMetrics().horizontalAdvance(label->text());
				QVERIFY2(label->isVisible() && !label->text().isEmpty() && label->contentsRect().width() >= needs,
				         qPrintable(QStringLiteral("%1 in %2%7: \"%3\" %4 wide of %5, %6").arg(QLatin1String(name), builtin, label->text())
				                            .arg(label->contentsRect().width()).arg(needs).arg(label->isVisible() ? "shown" : "hidden")
				                            .arg(at_start ? " at start" : "")));
			}
		}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A title longer than its deck's room ends in an ellipsis, the whole kept
 * as its text: a plain label cut "An Extremely Long Ti" at the edge of a
 * letter (Xvfb at 1600 x 900, 2026-12-24), saying nothing of the rest.
 */
void embed_test::a_decks_long_title_is_cut_with_an_ellipsis() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("The Very Long Named Orchestra of Unreasonable Length - An Extremely Long Title That Will Not Fit.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(2 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1000, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QWidget *title = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QWidget *>(QStringLiteral("snurra-deck-title"));
	QVERIFY(title);
	QLabel *named = nullptr;
	for (QLabel *one : title->findChildren<QLabel *>())
		if (one->text().contains(QLatin1String("Orchestra"))) named = one;
	QVERIFY(named);
	QTRY_VERIFY_WITH_TIMEOUT(named->isVisible() && named->width() > 20, 3000);
	QVERIFY2(named->fontMetrics().horizontalAdvance(named->text()) > named->contentsRect().width(), "the title is to be wider than its room");
	QImage drawn(named->size(), QImage::Format_ARGB32);
	/* What is drawn is the text cut with an ellipsis: a plain label
	 * given that cut text draws the same, pixel for pixel. */
	const QString cut = named->fontMetrics().elidedText(named->text().simplified(), Qt::ElideRight, named->contentsRect().width());
	QVERIFY(cut.endsWith(QChar(0x2026)));
	QLabel same(cut);
	same.setFont(named->font());
	same.setPalette(named->palette());
	same.setForegroundRole(named->foregroundRole());
	same.setAlignment(named->alignment());
	same.setTextFormat(Qt::PlainText);
	same.resize(named->size());
	QImage expected(named->size(), QImage::Format_ARGB32);
	expected.fill(Qt::transparent);
	same.render(&expected, QPoint(), QRegion(), QWidget::DrawChildren);
	drawn.fill(Qt::transparent);
	named->render(&drawn, QPoint(), QRegion(), QWidget::DrawChildren);
	QVERIFY2(drawn == expected, qPrintable(QStringLiteral("not drawn as \"%1\"").arg(cut)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The player's waveform maximized (the holder, 2026-11-25: "not readable
 * maximized is the waveform not being granular and still having poor
 * performance"): a window's tile, its track read at 4096 columns -- as
 * fine as a 4K screen's pixels, where 1024 were stretched four times --
 * and drawn 1900 wide, a frame timed.
 */
void embed_test::the_players_waveform_is_fine_and_cheap_maximized() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("maximized.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(30 * 48000, [](int i) { return int(12000 * std::sin(i * 0.001) * std::sin(i * 0.05)); }));
	}
	snurra_node node;
	node.set_stays_open(true);
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 30000000;
	snurra_tile *tile = node.add_tile(state);
	QWidget *waveform = nullptr;
	for (QWidget *one : tile->findChildren<QWidget *>())
		if (one->accessibleName() == QLatin1String("Waveform")) waveform = one;
	QVERIFY(waveform);
	const QString kept = qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/peaks/") + snurra_kept_key(path, -1) + QStringLiteral("-4096b");
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(kept), 10000);
	waveform->resize(1900, 200);
	QImage shot(waveform->size(), QImage::Format_RGB32);
	waveform->render(&shot);
	QElapsedTimer took;
	took.start();
	constexpr int FRAMES = 20;
	for (int i = 0; i < FRAMES; ++i) waveform->render(&shot);
	const double each = double(took.nsecsElapsed()) / 1e6 / FRAMES;
	qInfo("the player's waveform at 1900 x 200: %.2f ms a frame", each);
	QVERIFY2(each < 4, qPrintable(QStringLiteral("%1 ms a frame").arg(each)));
}

/*
 * A lane's beats and bars over its track only: before its start and past
 * its end the lane is empty, and a grid drawn there read as beats to come
 * in silence -- half of every lane paused at its start (Xvfb, 2026-12-24).
 */
void embed_test::the_lanes_grid_stands_over_the_track_only() {
	snurra_wave_style::shared().choose_colours(QStringLiteral("deck"));
	auto plain = qScopeGuard([] { snurra_wave_style::shared().choose_colours(QString()); });
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	snurra_peak even;
	even.all = 0.5f;
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(4 * snurra_deck_waves::COLUMNS_A_SECOND), even));
	snurra_deck_waves::deck where;
	where.loaded = true;
	where.seconds = 1;
	where.length = 4;
	where.beat = 0.5;
	where.first = 0;
	waves.fill = [&where](int, snurra_deck_waves::deck &into) { into = where; };
	QImage shot(waves.size(), QImage::Format_RGB32);
	waves.render(&shot);
	/* Eight seconds across 400 pixels, the playhead at 200: the track from
	 * 150 to 350, a bar at 50 (-2 s) and 250 (2 s), a beat at 375 (4.5 s). */
	const QColor ground = waves.palette().color(QPalette::Base);
	auto said = [&shot](int x, int y) { return QStringLiteral("%1 at %2, %3").arg(shot.pixelColor(x, y).name()).arg(x).arg(y).toUtf8(); };
	QVERIFY2(shot.pixelColor(250, 40) != shot.pixelColor(255, 40), said(250, 40).constData());   /* a bar over the track */
	QVERIFY2(shot.pixelColor(50, 40) == ground, said(50, 40).constData());                        /* none before it */
	QVERIFY2(shot.pixelColor(100, 5) == ground, said(100, 5).constData());
	QVERIFY2(shot.pixelColor(375, 5) == ground, said(375, 5).constData());                        /* nor after it */
}

/*
 * The deck view's lanes as Traktor's (the holder, 2026-12-08): what has
 * played drawn as what is to come, the playhead red, and the deck's
 * marks on its lane as on its stripe -- the cue an orange point at the
 * top, a hot cue a blue line, a loop playing a green band -- drawn again
 * when a mark is set while the deck stands still.
 */
void embed_test::the_lanes_mark_cues_and_loops_as_traktors_do() {
	snurra_wave_style::shared().choose_colours(QStringLiteral("deck"));
	auto plain = qScopeGuard([] { snurra_wave_style::shared().choose_colours(QString()); });
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	snurra_peak even;
	even.all = 0.5f;
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(20 * snurra_deck_waves::COLUMNS_A_SECOND), even));
	snurra_deck_waves::deck marks;
	marks.loaded = true;
	marks.seconds = 5;
	waves.fill = [&marks](int, snurra_deck_waves::deck &where) { where = marks; };
	auto shot = [&waves] {
		QImage made(waves.size(), QImage::Format_RGB32);
		waves.render(&made);
		return made;
	};
	/* Eight seconds across 400 pixels: 50 a second, the playhead at 200. */
	QImage bare = shot();
	QCOMPARE(bare.pixelColor(100, 40), bare.pixelColor(300, 40));   /* played as bright as to come */
	QVERIFY2(bare.pixelColor(200, 40).red() > 200 && bare.pixelColor(200, 40).green() < 80, qPrintable(bare.pixelColor(200, 40).name()));
	marks.cue = 6;
	marks.hot[0] = 4;
	marks.loop_from = 2.5;
	marks.loop_to = 3.5;   /* pixels 75 to 125 */
	const QImage marked = shot();
	const QColor cue = marked.pixelColor(250, 1), hot = marked.pixelColor(150, 40), loop = marked.pixelColor(110, 40);
	QVERIFY2(cue.red() > 200 && cue.green() > 120 && cue.blue() < 100, qPrintable(cue.name()));
	QVERIFY2(hot.blue() > 200 && hot.red() < 100, qPrintable(hot.name()));
	QVERIFY2(loop.green() > bare.pixelColor(110, 40).green() && loop.blue() < bare.pixelColor(110, 40).blue(), qPrintable(loop.name() + QLatin1Char(' ') + bare.pixelColor(110, 40).name()));
	QCOMPARE(marked.pixelColor(320, 40), bare.pixelColor(320, 40));   /* and nothing elsewhere */

	/* Shown, a mark set while the deck stands still is drawn at the next
	 * frame. */
	marks = snurra_deck_waves::deck();
	marks.loaded = true;
	marks.seconds = 5;
	waves.show();
	QVERIFY(QTest::qWaitForWindowExposed(&waves));
	QTest::qWait(100);
	int painted = 0;
	struct counter : QObject {
		int *count;
		bool eventFilter(QObject *, QEvent *event) override {
			if (event->type() == QEvent::Paint) ++*count;
			return false;
		}
	} counting;
	counting.count = &painted;
	waves.installEventFilter(&counting);
	QTest::qWait(150);
	QCOMPARE(painted, 0);   /* still: nothing drawn */
	marks.hot[2] = 7;
	QTRY_VERIFY_WITH_TIMEOUT(painted > 0, 1000);
	waves.removeEventFilter(&counting);
}

/*
 * The panel's drums and its parts of the sound (2026-12-10): the effects
 * in groups, whose words cannot be chosen; a part turned off is off the
 * chosen effect and the pads both; a drum pad struck into the loop stays
 * there as the deck takes another track, muted by its pad while "mute" is
 * on and gone with the loop; and a controller reaches them, the pitch
 * over its own range.
 */
void embed_test::a_decks_drums_and_parts_are_on_its_panel() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media[2];
	for (int i = 0; i < 2; ++i) {
		media[i].path = dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(media[i].path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 20));
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc30"), QStringLiteral("ch_1_drum_pitch"), snurra_control_kind::absolute);
		bindings.bind(QStringLiteral("pads/ch1/note60"), QStringLiteral("ch_1_fx_low"), snurra_control_kind::button);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.load(0, media[0]));
	QVERIFY(dj.take_controllers());
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_fx_panel *panel = place->findChild<snurra_fx_panel *>();
	QVERIFY(panel);
	auto named = [panel](const QString &said) -> QToolButton * {
		for (QToolButton *one : panel->findChildren<QToolButton *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	QComboBox *kind = nullptr;
	for (QComboBox *one : panel->findChildren<QComboBox *>())
		if (one->accessibleName() == QLatin1String("Effect")) kind = one;
	QVERIFY(kind);
	/* Each effect there once, but for the pads'; the groups' words not for
	 * choosing. */
	int effects = 0;
	for (int i = 0; i < kind->count(); ++i) {
		const bool chosen = kind->model()->flags(kind->model()->index(i, 0)) & Qt::ItemIsSelectable;
		QCOMPARE(chosen, kind->itemData(i).isValid());
		effects += chosen;
	}
	QCOMPARE(effects, snurra_fx::KINDS - 1 - 4);
	for (int k = 1; k < snurra_fx::KINDS; ++k)
		QVERIFY2((kind->findData(k) >= 0) != snurra_fx::replaces(snurra_fx::kind_t(k)), snurra_fx::word(snurra_fx::kind_t(k)));

	auto deck = [place] { return place->findChild<snurra_tile *>()->deck(); };
	/* Under a finger the list is menus, the groups and then one's own. */
	panel->set_touch(true);
	auto menu = []() -> QMenu * { return qobject_cast<QMenu *>(QApplication::activePopupWidget()); };
	auto pick = [](QMenu *from, const QString &said) {
		for (QAction *one : from->actions())
			if (one->text() == said) {
				one->trigger();
				from->close();
				return;
			}
		QFAIL(qPrintable(QStringLiteral("no %1").arg(said)));
	};
	kind->showPopup();
	QTRY_VERIFY(menu());
	QCOMPARE(menu()->actions().size(), 9);
	QVERIFY(menu()->actionGeometry(menu()->actions().first()).height() >= 32);
	pick(menu(), QStringLiteral("scenes, down"));
	QTRY_VERIFY(menu() && menu()->actions().size() == 5);
	pick(menu(), QStringLiteral("LPF echo"));
	QTRY_COMPARE(kind->currentData().toInt(), int(snurra_fx::lpf_echo));
	QTRY_VERIFY(!menu());
	panel->set_touch(false);
	named(QStringLiteral("Effect on"))->click();
	QCOMPARE(deck()->fx(0).bands(), unsigned(snurra_fx::ALL));
	auto knob = [panel](const QString &said) -> QDial * {
		for (QDial *one : panel->findChildren<QDial *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	knob(QStringLiteral("Effects on the highs"))->setValue(40);
	QCOMPARE(deck()->fx(0).share(2), 0.4f);
	knob(QStringLiteral("Effects on the highs"))->setValue(100);
	knob(QStringLiteral("Effects on the lows"))->setValue(0);
	/* A scene's last knob, there for those that have one. */
	QVERIFY(knob(QStringLiteral("Effect last knob"))->isHidden());
	kind->setCurrentIndex(kind->findData(int(snurra_fx::noise_up)));
	QVERIFY(!knob(QStringLiteral("Effect last knob"))->isHidden());
	knob(QStringLiteral("Effect last knob"))->setValue(90);
	QCOMPARE(deck()->fx(0).extra(), 0.9f);
	QCOMPARE(deck()->fx(0).bands(), unsigned(snurra_fx::MID | snurra_fx::HIGH));
	QToolButton *roll = named(QStringLiteral("Roll 1/4"));
	emit roll->pressed();
	QCOMPARE(deck()->fx(1).bands(), unsigned(snurra_fx::MID | snurra_fx::HIGH));
	emit roll->released();
	/* Slid along the pads while held: the length under the finger, the
	 * hold its own until it is let go. */
	panel->show_pads(true);
	QTest::qWait(50);
	QToolButton *shorter = named(QStringLiteral("Roll 1/16"));
	const QPoint middle = roll->rect().center();
	QTest::mousePress(roll, Qt::LeftButton, Qt::NoModifier, middle);
	QVERIFY(deck()->fx(1).on());
	QCOMPARE(deck()->fx(1).beats(), 0.25f);
	QTest::mouseMove(roll, roll->mapFrom(panel, shorter->mapTo(panel, shorter->rect().center())));
	QCOMPARE(deck()->fx(1).beats(), 0.0625f);
	QVERIFY(deck()->fx(1).on() && shorter->isDown() && !roll->isDown());
	QTest::mouseRelease(roll, Qt::LeftButton, Qt::NoModifier, QPoint(-200, 5));
	QVERIFY(!deck()->fx(1).on() && !shorter->isDown() && !roll->isDown());
	/* A drum pad struck once, then slid: again and again, the shorter
	 * the further right, and let go. */
	QToolButton *hat = named(QStringLiteral("Hat"));
	QTest::mousePress(hat, Qt::LeftButton, Qt::NoModifier, QPoint(4, 8));
	QVERIFY(!deck()->fx(1).held(snurra_fx::hat));
	const int step = int(std::ceil(std::max(16.0, hat->width() * 0.6)));
	QTest::mouseMove(hat, QPoint(4 + 2 * step, 8));
	QVERIFY(deck()->fx(1).held(snurra_fx::hat));
	QCOMPARE(deck()->fx(1).hold_beats(), 0.5f);
	QTest::mouseMove(hat, QPoint(4 + 9 * step, 8));
	QCOMPARE(deck()->fx(1).hold_beats(), 0.0625f);
	QTest::mouseRelease(hat, Qt::LeftButton, Qt::NoModifier, QPoint(4 + 9 * step, 8));
	QVERIFY(!deck()->fx(1).held(snurra_fx::hat) && !hat->isDown());
	panel->show_pads(false);

	named(QStringLiteral("Drum loop"))->click();
	QVERIFY(deck()->fx(1).loop());
	QToolButton *kick = named(QStringLiteral("Kick"));
	emit kick->pressed();
	emit kick->released();
	QTRY_VERIFY_WITH_TIMEOUT(deck()->fx(1).steps(snurra_fx::kick) != 0, 2000);
	const uint32_t steps = deck()->fx(1).steps(snurra_fx::kick);
	named(QStringLiteral("Drum mute"))->click();
	emit kick->pressed();
	emit kick->released();
	QVERIFY(deck()->fx(1).muted(snurra_fx::kick) && kick->font().strikeOut());
	QCOMPARE(deck()->fx(1).steps(snurra_fx::kick), steps);
	/* Another track: the loop as it was. */
	snurra_deck *before = deck();
	QVERIFY(dj.load(0, media[1]));
	QTest::qWait(50);
	QVERIFY(deck() != before);
	QVERIFY(deck()->fx(1).loop() && deck()->fx(1).muted(snurra_fx::kick));
	QCOMPARE(deck()->fx(1).steps(snurra_fx::kick), steps);
	QCOMPARE(deck()->fx(0).bands(), unsigned(snurra_fx::MID | snurra_fx::HIGH));
	named(QStringLiteral("Drum loop"))->click();
	QVERIFY(!deck()->fx(1).loop() && !kick->font().strikeOut());
	QCOMPARE(deck()->fx(1).steps(snurra_fx::kick), 0u);

	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_midi_event event;
	event.port = QStringLiteral("pads");
	event.number = 30;
	event.at_us = snurra_clock_us() + 2000000;
	for (const auto &[value, pitch] : { std::pair{ 127, 12 }, { 0, -12 } }) {
		event.value = value;
		controller->take(event);
		for (QDial *knob : panel->findChildren<QDial *>())
			if (knob->accessibleName() == QLatin1String("Drum pitch")) QCOMPARE(knob->value(), pitch);
	}
	event.kind = snurra_midi_event::note_on;
	event.number = 60;
	event.value = 127;
	controller->take(event);
	QCOMPARE(deck()->fx(0).bands(), unsigned(snurra_fx::ALL));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A deck's effects on screen (fx_panel.h): nothing made for a deck
 * never touched; the effect chosen and turned on is its first unit, the
 * knobs its amount; a roll pad held is its second unit, let go off; a
 * brake ends with the deck stopped; each learnable on a controller by its
 * name; and the panel a part of the layout, compact's leaving it out.
 */
void embed_test::a_decks_effects_are_on_its_panel() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QWidget *panel = place->findChild<QWidget *>(QStringLiteral("snurra-fx"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(panel && tile);
	QTRY_VERIFY(panel->isVisible());
	snurra_deck *deck = tile->deck();
	QVERIFY(!deck->has_fx());
	auto named = [panel](const QString &said) -> QWidget * {
		for (QWidget *one : panel->findChildren<QWidget *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	auto *kind = qobject_cast<QComboBox *>(named(QStringLiteral("Effect")));
	auto *on = qobject_cast<QToolButton *>(named(QStringLiteral("Effect on")));
	auto *amount = qobject_cast<QDial *>(named(QStringLiteral("Effect amount")));
	auto *roll = qobject_cast<QToolButton *>(named(QStringLiteral("Roll 1/4")));
	auto *brake = qobject_cast<QToolButton *>(named(QStringLiteral("Brake")));
	QVERIFY(kind && on && amount && roll && brake);
	kind->setCurrentIndex(kind->findData(int(snurra_fx::reverb)));
	QVERIFY(!deck->has_fx());   /* chosen, not yet on: still nothing */
	QTest::mouseClick(on, Qt::LeftButton);
	QVERIFY(deck->has_fx());
	QCOMPARE(deck->fx(0).kind(), snurra_fx::reverb);
	QVERIFY(deck->fx(0).on());
	amount->setValue(80);
	QCOMPARE(deck->fx(0).amount(), 0.8f);
	QTest::mouseClick(on, Qt::LeftButton);
	QVERIFY(!deck->fx(0).on());

	/* The pads folded away until opened, which every panel follows and
	 * the settings keep; closed again, the default, nothing kept. */
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	auto *pads = qobject_cast<QToolButton *>(named(QStringLiteral("Effect pads")));
	QVERIFY(pads && !roll->isVisible());
	QVERIFY(!kept.contains(QStringLiteral("decks/effect_pads")));
	const int folded = panel->height();
	QTest::mouseClick(pads, Qt::LeftButton);
	QTRY_VERIFY(roll->isVisible() && panel->height() > folded);
	kept.sync();
	QCOMPARE(kept.value(QStringLiteral("decks/effect_pads")).toBool(), true);
	auto *other = dynamic_cast<snurra_fx_panel *>(
	        dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<QWidget *>(QStringLiteral("snurra-fx")));
	QVERIFY(other && other->pads_shown());

	/* The master's, with the MASTER section; none in a layout with no
	 * place for them. */
	QWidget *over_all = dj.findChild<QWidget *>(QStringLiteral("snurra-master-fx"));
	QToolButton *master = dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"));
	QVERIFY(over_all && master && !over_all->isVisible());
	master->click();
	QTRY_VERIFY(over_all->isVisible());
	dj.choose_layout(QStringLiteral("compact"));
	QVERIFY(over_all->isHidden());
	dj.choose_layout(QString());
	QTRY_VERIFY(over_all->isVisible());
	master->click();
	QVERIFY(over_all->isHidden());

	QTest::mousePress(roll, Qt::LeftButton);
	QCOMPARE(deck->fx(1).kind(), snurra_fx::roll);
	QCOMPARE(deck->fx(1).beats(), 0.25f);
	QVERIFY(deck->fx(1).on());
	QTest::mouseRelease(roll, Qt::LeftButton);
	QVERIFY(!deck->fx(1).on());

	/* A brake: two beats -- a second, with no grid -- and stopped. */
	tile->set_playing(true);
	QVERIFY(tile->playing());
	QTest::mouseClick(brake, Qt::LeftButton);
	QCOMPARE(deck->fx(1).kind(), snurra_fx::brake);
	QVERIFY(deck->fx(1).on());
	QTest::qWait(500);
	QVERIFY(tile->playing());
	QTRY_VERIFY_WITH_TIMEOUT(!tile->playing(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(!deck->fx(1).on(), 1000);

	/* A drum pad: a kick, sounding through the deck's pads' unit. */
	auto *kick = qobject_cast<QToolButton *>(named(QStringLiteral("Kick")));
	QVERIFY(kick);
	QTest::mouseClick(kick, Qt::LeftButton);
	QTRY_VERIFY_WITH_TIMEOUT(deck->fx(1).active(), 1000);
	QTRY_VERIFY_WITH_TIMEOUT(!deck->fx(1).active(), 2000);

	/* Learnable, by name. */
	if (dj.take_controllers()) {
		QCOMPARE(kick->property("snurra_control").toString(), QStringLiteral("ch_1_fx_kick"));
		QCOMPARE(on->property("snurra_control").toString(), QStringLiteral("ch_1_fx_on"));
		QCOMPARE(roll->property("snurra_control").toString(), QStringLiteral("ch_1_roll_1_4"));
		QCOMPARE(brake->property("snurra_control").toString(), QStringLiteral("ch_1_fx_brake"));
		QWidget *all_on = nullptr;
		for (QWidget *one : over_all->findChildren<QWidget *>())
			if (one->accessibleName() == QLatin1String("Effect on")) all_on = one;
		QVERIFY(all_on);
		QCOMPARE(all_on->property("snurra_control").toString(), QStringLiteral("master_fx_on"));
	}
	QTest::mouseClick(pads, Qt::LeftButton);
	QTRY_VERIFY(!roll->isVisible());
	kept.sync();
	QVERIFY(!kept.contains(QStringLiteral("decks/effect_pads")));

	dj.choose_layout(QStringLiteral("compact"));
	QTRY_VERIFY(!panel->isVisible());
	dj.choose_layout(QString());
	QTRY_VERIFY(panel->isVisible());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A tile dropped from its window goes at the event loop's next turn, and
 * its deck, retired at once, must not go before it: its tick reads the
 * deck ten times a second. The deck retired, half a second on the engine
 * still has it while the tile is there, and lets go of it after.
 */
void embed_test::a_deck_outlives_the_tile_that_reads_it() {
	snurra_engine engine(QStringLiteral("null"), nullptr);
	snurra_tile_state state = placed(QStringLiteral("tone:220"), 0, 0);
	snurra_deck *deck = engine.add(snurra_tile::start_for(state, engine.rate()));
	QVERIFY(deck);
	snurra_tile *tile = new snurra_tile(state, deck);
	engine.retire(deck);
	QTest::qWait(500);
	QVERIFY2(engine.busy(), "the deck was deleted under its tile");
	delete tile;
	QTRY_VERIFY_WITH_TIMEOUT(!engine.busy(), 2000);
}

/*
 * How every waveform looks (wave_style.h): nothing kept until chosen;
 * coloured by where its sound sits, a low column red and a high one blue
 * in the spectrum, a column's own colour in the plain look; and chosen,
 * kept and every waveform drawn again in it -- the deck view's lanes
 * and a tile's.
 */
/*
 * Peaks are drawn into a lane's image at most four times a second. Those
 * that came within the quarter second of the last drawing were left out,
 * and a deck standing still -- loaded, not played -- asked for no frame
 * after, so its scrolling waveform stayed empty until it played (seen in
 * Xvfb, 2026-12-13). The view asks again until they are drawn.
 */
void embed_test::a_deck_standing_still_shows_the_peaks_that_come() {
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	waves.fill = [](int, snurra_deck_waves::deck &where) {
		where.loaded = true;
		where.seconds = 5;
	};
	struct paints : QObject {
		QElapsedTimer since;
		int late = 0;
		bool eventFilter(QObject *, QEvent *event) override {
			if (event->type() == QEvent::Paint && since.isValid() && since.elapsed() > 100) ++late;
			return false;
		}
	} counted;
	waves.installEventFilter(&counted);
	waves.show();
	QVERIFY(QTest::qWaitForWindowExposed(&waves));
	QTest::qWait(60);   /* drawn once, with nothing */
	snurra_peak loud;
	loud.all = 0.9f;
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(20 * snurra_deck_waves::COLUMNS_A_SECOND), loud));
	counted.since.start();
	QTest::qWait(800);
	QVERIFY2(counted.late > 0, "no frame drawn once the quarter second was up: the peaks never shown");
	/* And then it is still again: no frame asked for ever after. */
	const int then = counted.late;
	QTest::qWait(300);
	QVERIFY2(counted.late - then <= 1, qPrintable(QString::number(counted.late - then)));
}

void embed_test::a_waveforms_look_is_chosen_and_kept() {
	snurra_wave_style &style = snurra_wave_style::shared();
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QVERIFY(!kept.contains(QStringLiteral("waveform/colours")) && !kept.contains(QStringLiteral("waveform/shape")));
	QCOMPARE(style.colours(), snurra_wave_style::spectrum);
	QCOMPARE(style.shape(), snurra_wave_style::filled);
	snurra_peak low, high;
	low.all = high.all = 0.5f;
	low.low = 200;
	high.high = 200;
	const QColor base(0x80, 0x80, 0x80), ground(Qt::black);
	auto said = [](const QColor &c) { return qPrintable(c.name()); };
	QVERIFY2(style.colour_of(low, base, ground).red() > 2 * style.colour_of(low, base, ground).blue(), said(style.colour_of(low, base, ground)));
	QVERIFY2(style.colour_of(high, base, ground).blue() > 2 * style.colour_of(high, base, ground).red(), said(style.colour_of(high, base, ground)));
	/* Played, dimmed toward the ground. */
	QVERIFY(style.colour_of(low, base, ground, 0.4).red() < style.colour_of(low, base, ground).red());

	/* A lane of low columns, then the look chosen: drawn again. */
	snurra_deck_waves waves;
	waves.set_deck_count(1);
	waves.resize(400, 80);
	waves.set_peaks(0, 0, std::vector<snurra_peak>(size_t(20 * snurra_deck_waves::COLUMNS_A_SECOND), low));
	waves.fill = [](int, snurra_deck_waves::deck &where) {
		where.loaded = true;
		where.seconds = 5;
	};
	auto lane_pixel = [&waves] {
		QImage shot(waves.size(), QImage::Format_RGB32);
		waves.render(&shot);
		return shot.pixelColor(300, 40);   /* to come, on the middle line */
	};
	const QColor spectrum = lane_pixel();
	QVERIFY2(spectrum.red() > 2 * spectrum.blue(), said(spectrum));
	style.choose_colours(QStringLiteral("deck"));
	QCOMPARE(kept.value(QStringLiteral("waveform/colours")).toString(), QStringLiteral("deck"));
	const QColor plain = lane_pixel();
	QVERIFY2(plain == snurra_deck_waves::colour_of(0), said(plain));
	style.choose_shape(QStringLiteral("half"));
	QCOMPARE(kept.value(QStringLiteral("waveform/shape")).toString(), QStringLiteral("half"));
	/* Half: nothing above the middle of the lane, colour at its foot. */
	{
		QImage shot(waves.size(), QImage::Format_RGB32);
		waves.render(&shot);
		QVERIFY2(shot.pixelColor(300, 8) != snurra_deck_waves::colour_of(0), said(shot.pixelColor(300, 8)));
		QVERIFY2(shot.pixelColor(300, 74) == snurra_deck_waves::colour_of(0), said(shot.pixelColor(300, 74)));
	}

	/* A tile's waveform, a low tone's, follows the look too. */
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("low.wav"));
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 2, [](int i) { return int(12000 * std::sin(2 * M_PI * 80.0 * i / 48000)); }));
	file.close();
	style.choose_shape(QString());
	style.choose_colours(QString());
	QVERIFY(!kept.contains(QStringLiteral("waveform/colours")) && !kept.contains(QStringLiteral("waveform/shape")));
	snurra_node node;
	snurra_tile *tile = node.add_tile(placed(path, 0, 0));
	QWidget *wave = waveform_of(tile);
	QVERIFY(wave);
	const QString kept_peaks = qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/peaks/") + snurra_kept_key(path, -1) + QStringLiteral("-4096b");
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(kept_peaks), 10000);
	/* Its own width, as its tile lays it out: three quarters along. */
	auto tile_pixel = [wave] {
		QImage shot(wave->size(), QImage::Format_ARGB32);
		shot.fill(Qt::black);
		wave->render(&shot);
		return shot.pixelColor(wave->width() * 3 / 4, wave->height() / 2);
	};
	QTRY_VERIFY_WITH_TIMEOUT(tile_pixel().red() > 2 * tile_pixel().blue(), 3000);
	style.choose_colours(QStringLiteral("ultraviolet"));
	const QColor violet = tile_pixel();
	QVERIFY2(violet.blue() > violet.green() && violet.red() > violet.green(), said(violet));
	style.choose_colours(QString());
	QVERIFY(!kept.contains(QStringLiteral("waveform/colours")));
}

/*
 * The waveforms' cost and reach (the holder, 2026-11-25: "they still have
 * bad performance, can't zoom out enough (we have following tracks)"):
 * four decks of a three hour set's peaks, a hundred columns a second,
 * drawn a maximized window wide, zoomed in to 8 s and out to 600 s --
 * ten minutes, the tracks that follow in view. Each frame is timed.
 */
void embed_test::the_waveforms_draw_cheaply_and_zoom_out_to_the_set() {
	snurra_deck_waves waves;
	waves.set_deck_count(4);
	const int columns = 3 * 3600 * snurra_deck_waves::COLUMNS_A_SECOND;
	std::vector<snurra_peak> peaks(static_cast<size_t>(columns));
	for (int i = 0; i < columns; ++i) {
		peaks[size_t(i)].all = float(0.5 + 0.5 * std::sin(i * 0.37));
		peaks[size_t(i)].low = snurra_peak::band(peaks[size_t(i)].all);
		peaks[size_t(i)].mid = uint8_t(i % 200);
		peaks[size_t(i)].high = uint8_t(i * 7 % 256);
	}
	for (int deck = 0; deck < 4; ++deck) waves.set_peaks(deck, 0, peaks);
	/* Playing: each frame drawn a sixtieth of a second later, as a
	 * screen at 60 Hz shows it. */
	int frame = 0;
	waves.fill = [&frame](int deck, snurra_deck_waves::deck &where) {
		where.loaded = true;
		where.seconds = 3600 + deck * 7 + frame / 60.0;
		where.beat = 0.5;
		where.playing = true;
	};
	waves.resize(1900, 400);
	QImage shot(waves.size(), QImage::Format_RGB32);
	for (double span : { 8.0, 600.0 }) {
		waves.set_span(span);
		QCOMPARE(waves.span(), span);
		waves.render(&shot);   /* the first, which may build what the rest reuse */
		QElapsedTimer took;
		took.start();
		constexpr int FRAMES = 20;
		for (int i = 0; i < FRAMES; ++i) {
			++frame;
			waves.render(&shot);
		}
		const double each = double(took.nsecsElapsed()) / 1e6 / FRAMES;
		qInfo("waveforms, 4 decks at 1900 x 400, %g s across: %.2f ms a frame", span, each);
		QVERIFY2(each < 16, qPrintable(QStringLiteral("%1 ms a frame at %2 s").arg(each).arg(span)));
	}
	/* What was kept and shifted frame by frame is what a fresh drawing at
	 * the same place shows: the same at all but a few pixels' edges. */
	waves.set_span(8);
	for (int i = 0; i < 90; ++i) {
		++frame;
		waves.render(&shot);
	}
	snurra_deck_waves fresh;
	fresh.set_deck_count(4);
	for (int deck = 0; deck < 4; ++deck) fresh.set_peaks(deck, 0, peaks);
	fresh.fill = waves.fill;
	fresh.resize(waves.size());
	fresh.set_span(8);
	QImage drawn(fresh.size(), QImage::Format_RGB32);
	fresh.render(&drawn);
	qint64 differ = 0;
	for (int y = 0; y < shot.height(); ++y)
		for (int x = 0; x < shot.width(); ++x)
			if (shot.pixel(x, y) != drawn.pixel(x, y)) ++differ;
	qInfo("kept against fresh: %lld pixels of %lld differ", differ, qint64(shot.width()) * shot.height());
	QVERIFY2(differ < qint64(shot.width()) * shot.height() / 100, qPrintable(QStringLiteral("%1 pixels differ").arg(differ)));
}

/*
 * The master in the player (the holder, 2026-11-25: "the player should
 * extend its tiles with different stuff downwards. And/or have them
 * separate into windows"): the window's bar has "master", which opens a
 * drawer under the panel, and closes it; its own button puts it in a
 * window of its own, which closed brings it back; a level turned there
 * reaches the engine, read back when it opens again; and effects over
 * all the player plays, a release effect stopping it.
 */
/*
 * The holder, 2026-12-12: "the player title is covered by buttons so it is
 * hard to figure out where to move a window around". Narrow, the bar keeps
 * its title's first sixteen characters or so and folds "decks", "master"
 * and "record" into "more", whose menu does what they did; wide, all are
 * on the bar and "more" is gone.
 */
/*
 * Android's fonts are sized in pixels, their point size -1: a word made
 * smaller as pointSizeF() * 0.8 was refused and never changed (the
 * Fold3's log, 2026-12-13). Scaled by pixels there, by points here.
 */
void embed_test::a_font_sized_in_pixels_is_scaled_too() {
	QFont pixels;
	pixels.setPixelSize(20);
	snurra_scale_font(pixels, 0.8);
	QCOMPARE(pixels.pixelSize(), 16);
	snurra_scale_font(pixels, 1.6);
	QCOMPARE(pixels.pixelSize(), 26);
	QFont points;
	points.setPointSizeF(10);
	snurra_scale_font(points, 0.8);
	QCOMPARE(points.pointSizeF(), 8.0);
}

void embed_test::a_narrow_players_bar_keeps_its_title_readable() {
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	for (const char *tone : { "tone:440", "tone:220" }) {
		snurra_tile_state state;
		state.source = QLatin1String(tone);
		state.duration_us = 4000000;
		node.add_tile(state);
	}
	QLabel *title = node.findChild<QLabel *>(QStringLiteral("snurra-bar-title"));
	QToolButton *more = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-more"));
	QToolButton *decks = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-decks"));
	QToolButton *master = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-master"));
	QVERIFY(title && more && decks && master);
	const int readable = std::min(title->fontMetrics().horizontalAdvance(title->text()),
	                              title->fontMetrics().averageCharWidth() * 16);
	node.resize(280, node.height());
	QTRY_VERIFY_WITH_TIMEOUT(node.width() <= 300, 2000);
	QTRY_VERIFY_WITH_TIMEOUT(title->width() >= readable, 2000);
	QVERIFY(more->isVisible());
	QVERIFY(!decks->isVisible());
	/* The menu has what was folded, and master there opens the master. */
	QAction *chosen = nullptr;   /* gone with the menu: only whether there was one */
	QString chosen_text;
	QStringList offered;
	QTimer::singleShot(200, [&] {
		if (QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
			for (QAction *action : menu->actions()) {
				offered << action->objectName();
				if (action->objectName() == QLatin1String("snurra-bar-master")) {
					chosen = action;
					chosen_text = action->text();
				}
			}
			if (chosen) chosen->trigger();
			menu->close();
		}
	});
	more->click();
	QVERIFY(offered.contains(QStringLiteral("snurra-bar-decks")));
	QVERIFY(chosen);
	/* By its name: its tip, a sentence, made the menu as wide as the screen. */
	QCOMPARE(chosen_text, master->accessibleName());
	QVERIFY(master->isChecked());
	master->setChecked(false);
	/* Wide, nothing folded. */
	node.resize(900, node.height());
	QTRY_VERIFY_WITH_TIMEOUT(decks->isVisible() && master->isVisible(), 2000);
	QVERIFY(!more->isVisible());
}

void embed_test::the_players_master_opens_from_its_bar() {
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	node.add_tile(state);
	QToolButton *toggle = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-master"));
	QVERIFY(toggle);
	toggle->click();
	/* A drawer, downward from the panel, inside the window. */
	QWidget *drawer = node.findChild<QWidget *>(QStringLiteral("snurra-master-drawer"));
	QVERIFY(drawer && drawer->isVisible());
	QCOMPARE(drawer->window(), static_cast<QWidget *>(&node));
	QDial *level = nullptr;
	for (QDial *one : drawer->findChildren<QDial *>())
		if (one->accessibleName() == QLatin1String("Master level")) level = one;
	QVERIFY(level);
	level->setValue(50);
	/* A knob clicked keeps no keys: the arrows still go to the window,
	 * to seek, not to turn the master. */
	for (QWidget *one : drawer->findChildren<QWidget *>())
		QVERIFY2(one->focusPolicy() == Qt::NoFocus, qPrintable(one->metaObject()->className() + QStringLiteral(" ") + one->accessibleName()));
	/* Apart: a window of its own; closed, back as the drawer. */
	QToolButton *apart = drawer->findChild<QToolButton *>(QStringLiteral("snurra-master-apart"));
	QVERIFY(apart);
	apart->click();
	QWidget *window = node.findChild<QWidget *>(QStringLiteral("snurra-master-window"));
	QVERIFY(window && window->isVisible());
	QCOMPARE(drawer->window(), window);
	window->close();
	QTRY_COMPARE_WITH_TIMEOUT(drawer->window(), static_cast<QWidget *>(&node), 1000);
	QVERIFY(drawer->isVisible());
	toggle->click();
	QVERIFY(!drawer->isVisible());
	level->blockSignals(true);
	level->setValue(100);
	level->blockSignals(false);
	toggle->click();
	QCOMPARE(level->value(), 50);   /* read back from the engine */
	level->setValue(100);

#ifdef CONFIG_SNURRA_FX
	/* Effects over all it plays: none made until one is turned on, then
	 * its engine's own; a brake ends with the player stopped. */
	snurra_engine *engine = node.findChild<snurra_engine *>();
	snurra_tile *tile = node.findChild<snurra_tile *>();
	QWidget *effects = drawer->findChild<QWidget *>(QStringLiteral("snurra-master-fx"));
	QVERIFY(engine && tile && effects && effects->isVisible());
	auto pad = [effects](const QString &said) -> QToolButton * {
		for (QToolButton *one : effects->findChildren<QToolButton *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	QVERIFY(!engine->has_master_fx());
	QVERIFY(pad(QStringLiteral("Effect on")) && pad(QStringLiteral("Brake")));
	pad(QStringLiteral("Effect on"))->click();
	QVERIFY(engine->has_master_fx() && engine->master_fx(0).on());
	pad(QStringLiteral("Effect on"))->click();
	QVERIFY(!engine->master_fx(0).on());
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->playing(), 2000);
	pad(QStringLiteral("Brake"))->click();
	QVERIFY(engine->master_fx(1).on());
	QTRY_VERIFY_WITH_TIMEOUT(!tile->playing(), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(!engine->master_fx(1).on(), 1000);
#endif
}

/*
 * The pads opened in a player's master drawer and closed again (the
 * holder, 2026-12-14: "Opening pads in player then closing it breaks the
 * layout"): the window as it was, its shape around what it shows.
 */
void embed_test::a_players_pads_opened_and_closed_leave_it_as_it_was() {
#ifdef CONFIG_SNURRA_FX
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	node.add_tile(state);
	QToolButton *toggle = node.findChild<QToolButton *>(QStringLiteral("snurra-bar-master"));
	QVERIFY(toggle);
	toggle->click();
	QWidget *drawer = node.findChild<QWidget *>(QStringLiteral("snurra-master-drawer"));
	QVERIFY(drawer && drawer->isVisible());
	QToolButton *pads = nullptr;
	for (QToolButton *one : drawer->findChildren<QToolButton *>())
		if (one->accessibleName() == QLatin1String("Effect pads")) pads = one;
	QVERIFY(pads);
	if (pads->isChecked()) pads->click();
	QTest::qWait(300);
	const QSize size = node.size();
	const QRect place = drawer->geometry();
	const QRect shape = node.mask().boundingRect();
	pads->click();
	QTRY_VERIFY_WITH_TIMEOUT(node.height() > size.height(), 1000);
	QVERIFY(drawer->geometry().bottom() < node.height());
	pads->click();
	QTRY_COMPARE_WITH_TIMEOUT(node.size(), size, 1000);
	QCOMPARE(drawer->geometry(), place);
	QCOMPARE(node.mask().boundingRect(), shape);
	/* The drawer itself closed: the window as before it was opened. */
	toggle->click();
	QTRY_VERIFY_WITH_TIMEOUT(node.height() < size.height() - place.height() + 4, 1000);
#else
	QSKIP("built without effects (CONFIG_SNURRA_FX)");
#endif
}

/*
 * Names shown (names.h; the holder, 2026-12-14: "strip the download
 * stamp from displayed names as a default on option, everything about
 * displayed name should be configurable"): the holder's own kind of name
 * through each choice, and a choice made reaching a player's bar and
 * title, its tile and the library at once; the defaults followed again
 * keep nothing.
 */
void embed_test::names_are_shown_as_chosen_everywhere_at_once() {
	const QString theirs = QStringLiteral("20261002T140010Z_Groovix_-_CLASSIC_DISCO_FUNK_[ftQQAvj74KI].webm");
	snurra_name_rules rules;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	QCOMPARE(snurra_shown_name(QStringLiteral("/music/a/") + theirs, rules), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	rules.id = false;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("Groovix - CLASSIC DISCO FUNK"));
	QCOMPARE(snurra_shown_name(QStringLiteral("Song_Name-ftQQAvj74KI.opus"), rules), QStringLiteral("Song Name"));
	rules.ending = true;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("Groovix - CLASSIC DISCO FUNK.webm"));
	rules = snurra_name_rules();
	rules.stamp = false;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("20261002T140010Z Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	rules.spaces = false;
	QCOMPARE(snurra_shown_name(theirs, rules), QStringLiteral("20261002T140010Z_Groovix_-_CLASSIC_DISCO_FUNK_[ftQQAvj74KI]"));
	rules = snurra_name_rules();
	QCOMPARE(snurra_shown_name(QStringLiteral("2026-10-02 Live set.flac"), rules), QStringLiteral("Live set"));
	QCOMPARE(snurra_shown_name(QStringLiteral("song.wav"), rules), QStringLiteral("song"));
	QCOMPARE(snurra_shown_name(QStringLiteral("song.stem.mka"), rules), QStringLiteral("song"));
	QCOMPARE(snurra_shown_name(QStringLiteral("1999 - remaster.mp3"), rules), QStringLiteral("1999 - remaster"));
	/* Nothing left but the stamp: shown whole. */
	QCOMPARE(snurra_shown_name(QStringLiteral("20261002T140010Z.webm"), rules), QStringLiteral("20261002T140010Z"));

	QTemporaryDir dir;
	const QString path = dir.filePath(theirs);
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	snurra_library library(dir.path());
	library.resize(400, 300);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	QVERIFY(view);
	auto listed = [view] {
		for (int row = 0; row < view->model()->rowCount(); ++row) {
			const QString one = view->model()->index(row, 0).data().toString();
			if (one.contains(QLatin1String("Groovix"))) return one;
		}
		return QString();
	};
	QTRY_COMPARE_WITH_TIMEOUT(listed(), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"), 2000);

	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = path;
	state.controls = true;
	node.add_tile(state);
	snurra_tile *tile = node.findChild<snurra_tile *>();
	QVERIFY(tile);
	QCOMPARE(tile->title(), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	QTRY_COMPARE_WITH_TIMEOUT(node.windowTitle(), tile->title(), 1000);

	QMenu menu;
	snurra_add_names_menu(&menu);
	QAction *stamp = menu.findChild<QAction *>(QStringLiteral("snurra-names-stamp"));
	QAction *defaults = menu.findChild<QAction *>(QStringLiteral("snurra-names-default"));
	QVERIFY(stamp && defaults && stamp->isChecked() && defaults->isChecked());
	stamp->trigger();
	const QString stamped = QStringLiteral("20261002T140010Z Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]");
	QCOMPARE(tile->title(), stamped);
	QTRY_COMPARE_WITH_TIMEOUT(node.windowTitle(), stamped, 1000);
	QCOMPARE(listed(), stamped);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("names/stamp")).toBool(), false);
	/* The defaults followed again: nothing kept, and shown as at first. */
	defaults->trigger();
	QCOMPARE(tile->title(), QStringLiteral("Groovix - CLASSIC DISCO FUNK [ftQQAvj74KI]"));
	QTRY_COMPARE_WITH_TIMEOUT(node.windowTitle(), tile->title(), 1000);
	QCOMPARE(listed(), tile->title());
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.beginGroup(QStringLiteral("names"));
	QVERIFY(kept.allKeys().isEmpty());
}

/*
 * A tile's EQ as chosen (eq_knobs.h; the holder, 2026-12-14: "The eq
 * should be fully configurable to plain knobs or less features on the
 * line"): by default the knobs since 2026-12-18 (the holder: "as most
 * control boards only have 3 knobs per channel we default to that"), with
 * their kill switches; "the line", with the filter's knob beside it; "Knobs
 * only", the knobs and no line, a knob turned reaching the deck and the
 * EQ set elsewhere moving the knobs; both; "the filter drawn on the line"
 * off, the line flat however the filter is turned; the defaults followed
 * again keep nothing.
 */
void embed_test::a_tiles_eq_is_shown_as_chosen() {
#ifdef CONFIG_SNURRA_EQ_LINE
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	node.add_tile(state);
	snurra_tile *tile = node.findChild<snurra_tile *>();
	QVERIFY(tile);
	/* In a window the controls are its drawer's. */
	QWidget *line = node.findChild<QWidget *>(QStringLiteral("snurra-eq"));
	auto *knobs = node.findChild<snurra_eq_knobs *>();
	QVERIFY(line);
	QVERIFY(knobs);
	QTRY_VERIFY_WITH_TIMEOUT(knobs->high->isVisible() && knobs->low->isVisible() && knobs->filter->isVisible(), 2000);
	QVERIFY(!line->isVisible());
	/* A kill switch: the lows gone, the knob kept, and back. */
	QVERIFY(knobs->kill[0]->isVisible());
	tile->set_eq(-3, 0, 0);
	knobs->kill[0]->click();
	QVERIFY(tile->state().eq.killed(0) && tile->state().eq.level(0) <= SNURRA_EQ_KILL && tile->state().eq.part_db(0) == -3.0f);
	knobs->kill[0]->click();
	QVERIFY(!tile->state().eq.killed(0) && tile->state().eq.level(0) == -3.0f);
	tile->set_kill(2, true);
	QVERIFY(knobs->kill[2]->isChecked());
	tile->set_eq(snurra_eq());
	QVERIFY(!knobs->kill[2]->isChecked());

	QMenu menu;
	snurra_add_eq_menu(&menu);
	auto pick = [&menu](const char *name) {
		QAction *one = menu.findChild<QAction *>(QLatin1String(name));
		QVERIFY2(one, name);
		one->trigger();
	};
	pick("snurra-eq-shown-line");
	QTRY_VERIFY_WITH_TIMEOUT(line->isVisible() && knobs->filter->isVisible() && !knobs->high->isVisible() && !knobs->low->isVisible(), 1000);
	pick("snurra-eq-shown-knobs");
	QTRY_VERIFY_WITH_TIMEOUT(!line->isVisible() && knobs->high->isVisible() && knobs->mid->isVisible() && knobs->low->isVisible(), 1000);
	QVERIFY(knobs->filter->isVisible());
	knobs->low->setValue(snurra_mixer::KILL_STEP);
	QVERIFY(tile->state().eq.part_db(0) <= SNURRA_EQ_KILL);
	tile->set_eq(0, -12, 3);
	QCOMPARE(knobs->low->value(), snurra_eq_knobs::step_of(0));
	QCOMPARE(knobs->mid->value(), snurra_eq_knobs::step_of(-12));
	QCOMPARE(knobs->high->value(), snurra_eq_knobs::step_of(3));
	pick("snurra-eq-shown-both");
	QTRY_VERIFY_WITH_TIMEOUT(line->isVisible() && knobs->high->isVisible(), 1000);

	/* The filter off the line: turned, the line drawn as it was. */
	pick("snurra-eq-shown-line");
	QTRY_VERIFY_WITH_TIMEOUT(line->isVisible() && !knobs->high->isVisible(), 1000);
	tile->set_eq(0, 0, 0);
	const QImage flat = line->grab().toImage();
	pick("snurra-eq-line-filter");
	QVERIFY(!snurra_eq_line_filter());
	tile->set_filter(-0.6f);
	QCOMPARE(line->grab().toImage(), flat);
	tile->set_filter(0);

	pick("snurra-eq-line-default");
	pick("snurra-eq-shown-default");
	QVERIFY(snurra_eq_line_filter() && snurra_eq_line_bands());
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	kept.beginGroup(QStringLiteral("eq"));
	QVERIFY2(kept.allKeys().isEmpty(), qPrintable(kept.allKeys().join(QLatin1Char(' '))));
#else
	/* Built without the line: the knobs, and no line to choose. */
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 4000000;
	state.controls = true;
	node.add_tile(state);
	auto *knobs = node.findChild<snurra_eq_knobs *>();
	QVERIFY(knobs && !node.findChild<QWidget *>(QStringLiteral("snurra-eq")));
	QTRY_VERIFY_WITH_TIMEOUT(knobs->high->isVisible() && knobs->low->isVisible() && knobs->filter->isVisible(), 2000);
	QMenu menu;
	snurra_add_eq_menu(&menu);
	QVERIFY(menu.isEmpty());
#endif
}

/*
 * The master section on the decks (2026-11-25: "make it open/close"):
 * closed at first, opened by MASTER at the right of the strips, closed
 * again; a level turned on it reaches the engine, read back when the
 * section is opened again.
 */
void embed_test::the_master_section_opens_and_closes() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_mixer *mixer = dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"));
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"));
	QVERIFY(mixer && toggle && toggle->isVisible());
	QVERIFY(!mixer->master_open());
	toggle->click();
	QVERIFY(mixer->master_open());
	QVERIFY(mixer->master().box->isVisible());
	mixer->master().level->setValue(50);
	toggle->click();
	QVERIFY(!mixer->master_open());
	mixer->master().level->blockSignals(true);
	mixer->master().level->setValue(100);   /* as if shown stale: what is read back is the engine's */
	mixer->master().level->blockSignals(false);
	toggle->click();
	QTRY_COMPARE_WITH_TIMEOUT(mixer->master().level->value(), 50, 1000);
	mixer->master().level->setValue(100);
	toggle->click();
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The master section (project.md sec 3f, e; the holder, 2026-11-25: "make
 * it contain the controls we need"): what every deck's sum goes through.
 * A 440 Hz tone, captured: untouched, flat and at full with the limiter
 * on, it goes out as it is; at half the master level, half; a deck pushed
 * eight times over full scale is held at full by the limiter, and is not
 * without it; the mid part killed, the tone is gone, and so with its band
 * drawn down; the meter says its peak.
 */
void embed_test::the_master_shapes_all_that_goes_out() {
	QTemporaryDir captures;
	snurra_engine engine(QStringLiteral("capture:") + captures.path(), nullptr);
	snurra_deck::start_t start;
	start.source = QStringLiteral("tone:440");
	start.rate = engine.rate();
	start.fallback_length = int64_t(engine.rate()) * 60;
	start.playing = true;
	snurra_deck *deck = engine.add(start);
	QVERIFY(deck);
	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	auto heard = [&capture](double &rms, double &peak) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 12000;
		if (left.size() < span) return false;
		double sum = 0;
		peak = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			peak = std::max(peak, std::abs(double(left[i])));
		}
		rms = std::sqrt(sum / double(span));
		return true;
	};
	double rms = 0, peak = 0;
	QTest::qWait(600);
	QVERIFY(heard(rms, peak));
	const double plain = rms;
	QVERIFY2(qAbs(plain - 0.1414) < 0.01, qPrintable(QString::number(plain)));
	/* Measured as it went: the master's and the deck's own, the deck
	 * alone, both its RMS (0.1414, -17.0 dBFS) and a loudness. */
	for (const snurra_loudness &now : { engine.master_loudness(), deck->loudness() }) {
		qInfo("RMS %.2f dBFS, momentary %.2f LUFS", double(now.rms_db), double(now.momentary));
		QVERIFY2(qAbs(now.rms_db + 17.0) < 0.5, qPrintable(QString::number(double(now.rms_db))));
		QVERIFY(now.momentary > -30 && now.momentary < -10);
	}
	engine.set_master_level(0.5f);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(qAbs(rms - plain / 2) < 0.01, qPrintable(QStringLiteral("at half: %1 of %2").arg(rms).arg(plain)));
	engine.set_master_level(1.0f);
	deck->set_level(8.0f);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(peak <= 1.0001, qPrintable(QStringLiteral("limited, a peak of %1").arg(peak)));
	QVERIFY(engine.take_master_reduction() < 0.7f);
	engine.set_limiter(false);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(peak > 1.4, qPrintable(QStringLiteral("unlimited, a peak of %1").arg(peak)));
	engine.set_limiter(true);
	deck->set_level(1.0f);
	engine.set_master_eq(1, SNURRA_EQ_KILL);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(rms < 0.01, qPrintable(QStringLiteral("the mid killed, still %1").arg(rms)));
	engine.set_master_eq(1, 0);
	/* Drawn (the holder, 2026-12-18: "the main EQ is always a drawn
	 * EQ"): the band from 250 Hz to 1 kHz drawn down takes the tone; the
	 * one above it, nothing of it. And a kill switch, the knob kept. */
	snurra_eq drawn;
	drawn.split(5, true);
	const int tone_band = drawn.band_of(snurra_eq::fine_at(440));
	drawn.set_band_level(tone_band, SNURRA_EQ_KILL);
	engine.set_master_eq(drawn);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(rms < 0.01, qPrintable(QStringLiteral("its band drawn down, still %1").arg(rms)));
	drawn = snurra_eq();
	drawn.split(5, true);
	drawn.set_band_level(tone_band + 1, SNURRA_EQ_KILL);
	engine.set_master_eq(drawn);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(qAbs(rms - plain) < 0.02, qPrintable(QStringLiteral("the band above drawn down: %1 of %2").arg(rms).arg(plain)));
	QCOMPARE(engine.master_shape().splits, drawn.splits);
	engine.set_master_eq(snurra_eq());
	engine.set_master_eq(1, -6);
	snurra_eq killed = engine.master_shape();
	killed.set_kill(0, true);
	engine.set_master_eq(killed);
	QVERIFY(engine.master_shape().killed(0) && engine.master_eq(1) == -6.0f);
	engine.set_master_eq(snurra_eq());
	engine.take_master_peak();
	QTest::qWait(300);
	const float said = engine.take_master_peak();
	QVERIFY2(qAbs(said - 0.2f) < 0.02f, qPrintable(QString::number(said)));
#ifdef CONFIG_SNURRA_FX
	/* Its effects (fx.h), over the whole mix as an RMX-1000's: none made
	 * until asked; a gate open half of each step takes the level to a
	 * half's power, 1/sqrt(2) of it; off again, the tone as it was. */
	QVERIFY(!engine.has_master_fx());
	engine.set_master_beat(snurra_clock_us(), 0.5);
	snurra_fx &gate = engine.master_fx(0);
	QVERIFY(engine.has_master_fx());
	gate.set_kind(snurra_fx::gate);
	gate.set_beats(0.25f);
	gate.set_param(0.5f);
	gate.set_amount(1);
	gate.set_on(true);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(qAbs(rms - plain / std::sqrt(2.0)) < 0.015, qPrintable(QStringLiteral("gated: %1 of %2").arg(rms).arg(plain)));
	gate.set_on(false);
	QTest::qWait(500);
	QVERIFY(heard(rms, peak));
	QVERIFY2(qAbs(rms - plain) < 0.01, qPrintable(QStringLiteral("let go: %1 of %2").arg(rms).arg(plain)));
#endif
	engine.retire(deck);
}

/*
 * A scratch by hand (project.md sec 3f, c3 step 3; the holder, 2026-11-25:
 * "couldn't figure out how to do scratching at all"): a 4 s WAV on deck A,
 * playing, some two seconds in. Pressed on its lane in the waveforms, the
 * deck is held; dragged right a quarter of the lane -- two seconds at
 * eight across -- the record goes back with the hand; let go, it plays on
 * from there. The decks keep a history to scratch through.
 */
void embed_test::a_deck_is_scratched_on_its_waveform() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("scratch.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	tile->set_playing(true);
	QTest::qWait(2000);
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves"));
	QVERIFY(waves);
	const int rate = tile->deck()->rate();
	const double before = double(tile->deck()->position_at(snurra_clock_us())) / rate;
	QVERIFY2(before > 1.5, qPrintable(QString::number(before)));
	auto mouse = [waves](QEvent::Type type, QPoint at, Qt::MouseButtons held) {
		QMouseEvent event(type, QPointF(at), waves->mapToGlobal(QPointF(at)), Qt::LeftButton, held, Qt::NoModifier);
		QApplication::sendEvent(waves, &event);
	};
	const int y = waves->height() / 4;   /* deck A's row of two */
	const int x = waves->width() / 2;
	mouse(QEvent::MouseButtonPress, QPoint(x, y), Qt::LeftButton);
	QVERIFY(tile->deck()->held_by_hand());
	for (int step = 1; step <= 10; ++step) {
		mouse(QEvent::MouseMove, QPoint(x + waves->width() / 4 * step / 10, y), Qt::LeftButton);
		QTest::qWait(30);
	}
	QTest::qWait(400);
	const double back = double(tile->deck()->position_at(snurra_clock_us())) / rate;
	QVERIFY2(back < before - 1.5, qPrintable(QStringLiteral("held at %1, from %2").arg(back).arg(before)));
	mouse(QEvent::MouseButtonRelease, QPoint(x + waves->width() / 4, y), Qt::NoButton);
	QVERIFY(!tile->deck()->held_by_hand());
	QTest::qWait(500);
	const double on = double(tile->deck()->position_at(snurra_clock_us())) / rate;
	QVERIFY2(on > back + 0.3, qPrintable(QStringLiteral("let go at %1, then %2").arg(back).arg(on)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A controller's jog wheel (project.md sec 3f, c3 step 4), learned on deck
 * A's waveform over a real ALSA port: its touch, a note, binds beside its
 * turn, an encoder about 64, rather than in its place. A 4 s WAV playing
 * some two seconds in: touched, the deck is held, and a turn back of 128
 * ticks -- a whole turn, 1.8 s of the record -- takes it back; let go, it
 * plays on. Untouched, a turn forward of 64 ticks nudges it 0.09 s ahead
 * of where its clock would have it, played out over the next moments
 * rather than jumped.
 */
void embed_test::a_jog_wheel_scratches_and_nudges() {
#ifdef CONFIG_SNURRA_DJ
	snd_seq_t *sender = nullptr;
	if (snd_seq_open(&sender, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) QSKIP("no ALSA sequencer");
	auto close_sender = qScopeGuard([sender] { snd_seq_close(sender); });
	snd_seq_set_client_name(sender, "snurra test jog");
	const int out = snd_seq_create_simple_port(sender, "jog", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_NO_EXPORT,
	                                           SND_SEQ_PORT_TYPE_MIDI_GENERIC);
	QVERIFY(out >= 0);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	auto send = [sender, out](snd_seq_event_type_t type, int number, int value) {
		snd_seq_event_t event;
		snd_seq_ev_clear(&event);
		snd_seq_ev_set_source(&event, out);
		snd_seq_ev_set_subs(&event);
		snd_seq_ev_set_direct(&event);
		if (type == SND_SEQ_EVENT_CONTROLLER) snd_seq_ev_set_controller(&event, 0, number, value);
		else if (type == SND_SEQ_EVENT_NOTEON) snd_seq_ev_set_noteon(&event, 0, number, value);
		else snd_seq_ev_set_noteoff(&event, 0, number, 0);
		snd_seq_event_output_direct(sender, &event);
	};

	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("jog.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_midi_in *in = dj.findChild<snurra_midi_in *>();
	QVERIFY(in);
	QVERIFY(snd_seq_connect_to(sender, out, in->client(), in->port()) >= 0);
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(tile);
	QWidget *record = nullptr;
	for (QWidget *widget : tile->findChildren<QWidget *>())
		if (widget->accessibleName() == QLatin1String("Waveform")) record = widget;
	QVERIFY(record && record->isVisible());
	QCOMPARE(record->property("snurra_control").toString(), QStringLiteral("ch_1_jog"));

	/* Learned: the touch, then the turn. */
	const QString port = QStringLiteral("snurra test jog:jog/ch1/");
	QTest::mousePress(record, Qt::LeftButton, Qt::AltModifier, record->rect().center());
	send(SND_SEQ_EVENT_NOTEON, 54, 127);
	send(SND_SEQ_EVENT_NOTEOFF, 54, 0);
	QTest::qWait(50);
	QTest::mouseRelease(record, Qt::LeftButton, Qt::AltModifier, record->rect().center());
	QTest::mousePress(record, Qt::LeftButton, Qt::AltModifier, record->rect().center());
	for (int i = 0; i < 12; ++i) {
		send(SND_SEQ_EVENT_CONTROLLER, 16, i % 2 ? 65 : 66);
		QTest::qWait(10);
	}
	QTest::mouseRelease(record, Qt::LeftButton, Qt::AltModifier, record->rect().center());
	snurra_bindings kept;
	kept.load();
	QVERIFY2(kept.control_for(port + QStringLiteral("note54")) == QLatin1String("ch_1_jog_touch"),
	         qPrintable(kept.lines().join(QLatin1Char('|'))));
	snurra_control_kind kind = snurra_control_kind::absolute;
	QVERIFY2(kept.control_for(port + QStringLiteral("cc16"), &kind) == QLatin1String("ch_1_jog"),
	         qPrintable(kept.lines().join(QLatin1Char('|'))));
	QCOMPARE(kind, snurra_control_kind::relative);

	/* Learning turned the record a little; from where it is now. */
	tile->set_playing(true);
	QTest::qWait(2000);
	snurra_deck *sound = tile->deck();
	const int rate = sound->rate();
	auto at = [sound, rate] { return double(sound->position_at(snurra_clock_us())) / rate; };
	const double before = at();
	QVERIFY2(before > 1.5, qPrintable(QString::number(before)));
	send(SND_SEQ_EVENT_NOTEON, 54, 127);
	QTRY_VERIFY_WITH_TIMEOUT(sound->held_by_hand(), 2000);
	for (int i = 0; i < 128; ++i) send(SND_SEQ_EVENT_CONTROLLER, 16, 63);   /* one back, each */
	QTest::qWait(400);
	const double back = at();
	QVERIFY2(std::abs(back - (before - 1.8)) < 0.15, qPrintable(QStringLiteral("held at %1, from %2").arg(back).arg(before)));
	send(SND_SEQ_EVENT_NOTEOFF, 54, 0);
	QTRY_VERIFY_WITH_TIMEOUT(!sound->held_by_hand(), 2000);
	QTest::qWait(300);
	QVERIFY2(at() > back + 0.15, qPrintable(QStringLiteral("let go at %1, then %2").arg(back).arg(at())));

	/* Untouched and playing: a nudge, the hand never on it. */
	const qint64 from_us = snurra_clock_us();
	const double from = double(sound->position_at(from_us)) / rate;
	for (int i = 0; i < 64; ++i) send(SND_SEQ_EVENT_CONTROLLER, 16, 65);
	QTest::qWait(1500);
	const qint64 to_us = snurra_clock_us();
	const double ahead = double(sound->position_at(to_us)) / rate - from - double(to_us - from_us) / 1e6;
	QVERIFY(!sound->held_by_hand());
	QVERIFY2(std::abs(ahead - 0.09) < 0.02, qPrintable(QString::number(ahead)));

	/* A wheel of 256 ticks: counted over a turn of it, the deck left
	 * where it is; kept; and a turn is a record's turn again. */
	tile->set_playing(false);
	QTest::qWait(200);
	auto open_dialog = [&dj]() -> QDialog * {
		for (QToolButton *one : dj.findChildren<QToolButton *>())
			if (one->accessibleName() == QLatin1String("Learn controller bindings")) one->actions().first()->trigger();
		return dj.findChild<QDialog *>(QStringLiteral("snurra-jog-dialog"));
	};
	QDialog *dialog = open_dialog();
	QVERIFY(dialog);
	const double stood = at();
	for (int i = 0; i < 256; ++i) send(SND_SEQ_EVENT_CONTROLLER, 16, 65);
	QTRY_COMPARE_WITH_TIMEOUT(dialog->findChild<QSpinBox *>()->value(), 256, 2000);
	QVERIFY2(std::abs(at() - stood) < 0.01, qPrintable(QStringLiteral("%1 %2").arg(stood).arg(at())));
	dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
	QSettings jogs(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QCOMPARE(jogs.value(QStringLiteral("controllers/jog_ticks")).toInt(), 256);
	send(SND_SEQ_EVENT_NOTEON, 54, 127);
	QTRY_VERIFY_WITH_TIMEOUT(sound->held_by_hand(), 2000);
	const double held_at = at();
	const int way = held_at > 2 ? 63 : 65;
	for (int i = 0; i < 256; ++i) send(SND_SEQ_EVENT_CONTROLLER, 16, way);
	QTest::qWait(500);
	QVERIFY2(std::abs(std::abs(at() - held_at) - 1.8) < 0.15, qPrintable(QStringLiteral("from %1 to %2").arg(held_at).arg(at())));
	send(SND_SEQ_EVENT_NOTEOFF, 54, 0);
	/* The default is no choice: nothing kept. */
	QTRY_VERIFY_WITH_TIMEOUT(!dj.findChild<QDialog *>(QStringLiteral("snurra-jog-dialog")), 2000);
	dialog = open_dialog();
	QVERIFY(dialog);
	dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("controllers/jog_ticks")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A DJ mixer's filter on the decks (snurra_deck::set_filter): the strip's
 * FILTER knob, learned there as ch_1_filter, turns deck A's; a controller's
 * knob bound to it does the same, its middle step caught as none.
 */
void embed_test::a_filter_is_turned_on_the_strip_or_a_controller() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc30"), QStringLiteral("ch_1_filter"), snurra_control_kind::absolute);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QWidget *strip = dj.findChild<QWidget *>(QStringLiteral("snurra-strip-a"));
	QVERIFY(strip);
	QDial *knob = nullptr;
	for (QDial *dial : strip->findChildren<QDial *>())
		if (dial->accessibleName() == QLatin1String("Deck A filter")) knob = dial;
	QVERIFY(knob && knob->isVisible());
	QCOMPARE(knob->property("snurra_control").toString(), QStringLiteral("ch_1_filter"));
	knob->setValue(-50);
	QCOMPARE(tile->filter(), -0.5f);
	QCOMPARE(tile->deck()->filter(), -0.5f);

	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	qint64 at = snurra_clock_us();
	auto turn = [&](int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = snurra_midi_event::cc;
		made.number = 30;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	};
	turn(127);
	QCOMPARE(tile->filter(), 1.0f);
	turn(0);
	QCOMPARE(tile->filter(), -1.0f);
	turn(64);
	QCOMPARE(tile->filter(), 0.0f);
	/* And the strip shows what the controller did. */
	turn(127);
	QTRY_COMPARE_WITH_TIMEOUT(knob->value(), 100, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A controller's bytes as Android hands them on (snurra_midi_bytes): cut
 * anywhere, a status left out while it repeats, a clock's byte between
 * two of a message, another's system message in the middle.
 */
void embed_test::a_ports_bytes_are_read_as_messages() {
	const QByteArray bytes = QByteArray::fromHex("93367f"          /* channel 4, note 54 on */
	                                             "3600"            /* running: off, by its velocity */
	                                             "b010f841"        /* a controller, a clock in it */
	                                             "103f"            /* running again */
	                                             "f07e00f7"        /* a system message: nothing, and ends it */
	                                             "1041"            /* so this is no one's */
	                                             "c005" "d040"     /* a program, a pressure: no control */
	                                             "e10040" "833640" /* a bend, its middle; a note off */);
	snurra_midi_bytes port;
	QStringList read;
	for (const char byte : bytes) {
		snurra_midi_event event;
		if (port.next(uint8_t(byte), &event)) read << QStringLiteral("%1=%2 %3").arg(event.control()).arg(event.value).arg(int(event.kind));
	}
	QCOMPARE(read, (QStringList{ QStringLiteral("/ch4/note54=127 0"), QStringLiteral("/ch4/note54=0 1"), QStringLiteral("/ch1/cc16=65 2"),
	                             QStringLiteral("/ch1/cc16=63 2"), QStringLiteral("/ch2/bend=8192 3"), QStringLiteral("/ch4/note54=0 1") }));
}

/*
 * Everything on a phone's deck that a controller could move has a name to
 * be learned by: each section's buttons, faders and knobs, but for those
 * that set a deck up, and the key's two.
 */
void embed_test::what_a_phones_deck_shows_can_be_learned() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	if (!dj.take_controllers()) QSKIP("no MIDI here");
	/* And room for the narrowest phones sold, 360 wide. */
	QTest::qWait(100);
	QVERIFY2(dj.minimumSizeHint().width() <= 350, qPrintable(QString::number(dj.minimumSizeHint().width())));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	for (QToolButton *one : place->findChildren<QToolButton *>())
		if (one->accessibleName() == QLatin1String("Load on deck A")) QCOMPARE(one->property("snurra_control").toString(), QStringLiteral("ch_1_load"));
	QVERIFY(dj.load(0, media));
	QStringList unnamed;
	int seen = 0;
	for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>()) {
		section->click();
		QTest::qWait(60);
		for (QWidget *one : place->findChildren<QWidget *>()) {
			if (!one->isVisible() || !(qobject_cast<QToolButton *>(one) || qobject_cast<QAbstractSlider *>(one))) continue;
			++seen;
			if (one->property("snurra_control").toString().isEmpty()) unnamed << one->accessibleName();
		}
	}
	unnamed.removeDuplicates();
	qInfo("%d seen, unnamed: %s", seen, qPrintable(unnamed.join(QStringLiteral(" | "))));
	QCOMPARE(unnamed, (QStringList{ QStringLiteral("Position"), QStringLiteral("Edit the envelope"), QStringLiteral("Key shift"), QStringLiteral("Key sync"),
	                                QStringLiteral("Crossfader side"), QStringLiteral("Drum sounds") }));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A file another program hands over (snurra_dj::open): played where
 * nothing plays, put on the free deck and left standing beside one that
 * does, and never in place of one playing.
 */
void embed_test::a_file_opened_from_elsewhere_waits_beside_one_playing() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	auto tile = [&dj](const char *deck) { return dj.findChild<QWidget *>(QLatin1String(deck))->findChild<snurra_tile *>(); };
	QCOMPARE(dj.open(media), 0);
	QVERIFY(tile("snurra-deck-a")->playing());
	media.path = QStringLiteral("tone:660");
	QCOMPARE(dj.open(media), 1);
	QVERIFY(!tile("snurra-deck-b")->playing());
	tile("snurra-deck-b")->set_playing(true);
	QCOMPARE(dj.open(media), -1);
	QVERIFY(tile("snurra-deck-a")->playing() && tile("snurra-deck-b")->playing());
	tile("snurra-deck-a")->set_playing(false);
	QCOMPARE(dj.open(media), 0);
	QTest::qWait(50);   /* the tile it replaced gone */
	QCOMPARE(tile("snurra-deck-a")->state().source, QStringLiteral("tone:660"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The decks closed while a deck's waveform is still being read: the
 * reader stopped before the lanes it hands its pieces to are gone. Under
 * ASan it crashed within these rounds before that (2026-12-11).
 */
void embed_test::decks_closed_while_a_waveform_is_read() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("long.wav"));   /* ten minutes: never read whole here, so never kept */
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 600));
	}
	for (int i = 0; i < 15; ++i) {
		auto dj = std::make_unique<snurra_dj>();
		dj->resize(900, 700);
		dj->show();
		QVERIFY(dj->load(0, media));
		QTest::qWait(80 + i * 7);
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* Tunes of 12 s for a list, each with its beats kept at `bpm`. */
static QStringList tunes_for_a_list(const QTemporaryDir &dir, const QList<double> &bpm) {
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

/*
 * "Auto DJ" (snurra_dj::mix_list): the browser's list from the chosen row
 * down, what is no tune passed over; the first plays, the next is cued at
 * the first's tempo, and so is the third, however far off it is; stepped on, the next comes in over the one that goes, which is cut
 * there, and the third is cued after it; stepped back near a beginning,
 * the one before, whole again. Stopped, what plays plays on.
 */
void embed_test::a_list_plays_and_mixes_itself() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 124, 90 });
	{
		QFile broken(dir.filePath(QStringLiteral("0 broken.wav")));
		QVERIFY(broken.open(QIODevice::WriteOnly));
		broken.write("no tune");
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 4, 5000);
	QPushButton *button = browser->findChild<QPushButton *>(QStringLiteral("snurra-auto-dj"));
	QVERIFY(button);
	browser->choose_row(0);
	button->click();
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixing(), 5000);
	QVERIFY(button->isChecked());
	auto on = [&dj](const char *deck) -> snurra_tile * {
		for (snurra_tile *one : dj.findChild<QWidget *>(QLatin1String(deck))->findChildren<snurra_tile *>())
			if (one->isVisible()) return one;
		return nullptr;
	};
	const char *A = "snurra-deck-a", *B = "snurra-deck-b";
	QTRY_VERIFY_WITH_TIMEOUT(on(A) && on(B) && on(A)->playing(), 2000);
	QCOMPARE(on(A)->state().source, paths[0]);
	QCOMPARE(on(B)->state().source, paths[1]);
	QVERIFY(!on(B)->playing());
	QCOMPARE(on(A)->tempo(), 1.0f);
	QVERIFY2(std::abs(on(B)->tempo() - 120.0f / 124) < 1e-3f, qPrintable(QString::number(double(on(B)->tempo()))));

	QTest::qWait(1800);
	dj.step(1);
	QElapsedTimer asked;
	asked.start();
	QTRY_VERIFY_WITH_TIMEOUT(on(B) && on(B)->playing() && on(B)->frame_now() > 0, 2500);
	QVERIFY2(asked.elapsed() < 900, qPrintable(QString::number(asked.elapsed())));   /* now, not once it is convenient */
	QVERIFY(on(A)->playing());   /* crossing */
	QVERIFY2(on(A)->state().end_us > 0 && on(A)->state().end_us < 7000000, qPrintable(QString::number(on(A)->state().end_us)));
	QTRY_VERIFY_WITH_TIMEOUT(on(A) && on(A)->state().source == paths[2], 7000);
	QVERIFY2(std::abs(on(A)->tempo() - 120.0f / 90) < 1e-3f, qPrintable(QString::number(double(on(A)->tempo()))));   /* however far */
	QVERIFY(on(B)->playing() && !on(A)->playing());
	/* Back from well into it: to its own beginning; then, near that, to
	 * the first, which its own length is again. */
	QTRY_VERIFY_WITH_TIMEOUT(on(B)->frame_now() > 48000 * 9 / 2, 6000);
	dj.step(-1);
	QTRY_VERIFY_WITH_TIMEOUT(on(B)->playing() && on(B)->frame_now() < 48000, 2000);
	dj.step(-1);
	QTRY_VERIFY_WITH_TIMEOUT(on(A) && on(A)->state().source == paths[0] && on(A)->playing(), 2000);
	QCOMPARE(on(A)->state().end_us, -1);

	button->click();
	QVERIFY(!dj.mixing() && !button->isChecked());
	QVERIFY(on(A)->playing());
	QTest::qWait(400);
	const int64_t stood = on(A)->frame_now();
	QTRY_VERIFY_WITH_TIMEOUT(on(A)->frame_now() > stood + 4800, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Auto DJ's two choices, on its button's menu and kept only when chosen:
 * round again, the first tune is cued on the other deck while the last
 * one plays, and comes in over it; shuffled, the chosen one first and
 * every other once.
 */
void embed_test::a_list_goes_round_again_and_is_shuffled_if_asked() {
#ifdef CONFIG_SNURRA_DJ
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	auto clean = qScopeGuard([&kept] {
		kept.remove(QStringLiteral("decks/auto_repeated"));
		kept.remove(QStringLiteral("decks/auto_shuffled"));
	});
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120 });
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 2, 5000);
	QPushButton *button = browser->findChild<QPushButton *>(QStringLiteral("snurra-auto-dj"));
	QCOMPARE(button->actions().size(), 2);
	button->actions().at(1)->setChecked(true);
	kept.sync();
	QVERIFY(kept.value(QStringLiteral("decks/auto_repeated")).toBool() && !kept.contains(QStringLiteral("decks/auto_shuffled")));
	browser->choose_row(0);
	button->click();
	auto on = [&dj](const char *deck) -> snurra_tile * {
		for (snurra_tile *one : dj.findChild<QWidget *>(QLatin1String(deck))->findChildren<snurra_tile *>())
			if (one->isVisible()) return one;
		return nullptr;
	};
	const char *A = "snurra-deck-a", *B = "snurra-deck-b";
	QTRY_VERIFY_WITH_TIMEOUT(on(A) && on(A)->playing(), 5000);
	/* Two rounds and into the third, stepping on. */
	for (int i = 1; i <= 4; ++i) {
		const char *to = i % 2 ? B : A;
		QTRY_VERIFY2_WITH_TIMEOUT(on(to) && !on(to)->playing() && on(to)->state().source == paths[i % 2], qPrintable(QString::number(i)), 12000);
		QTest::qWait(700);
		dj.step(1);
		QTRY_VERIFY2_WITH_TIMEOUT(on(to)->playing(), qPrintable(QString::number(i)), 3000);
	}
	QVERIFY2(dj.mixed().size() >= 6 && dj.mixed().mid(0, 4) == paths + paths, qPrintable(dj.mixed().join(QLatin1Char(' '))));
	/* Not asked any more, it ends. */
	button->actions().at(1)->setChecked(false);
	kept.sync();
	QVERIFY(!kept.contains(QStringLiteral("decks/auto_repeated")));
	button->click();

	/* Twelve, shuffled: the third chosen is first, each is there once, and
	 * -- but for one time in some forty million -- not as listed. */
	QTemporaryDir many;
	const QStringList twelve = tunes_for_a_list(many, QList<double>(12, 120));
	dj.set_browser_folder(many.path());
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 12, 5000);
	button->actions().at(0)->setChecked(true);
	browser->choose_row(2);
	const QString chosen = browser->current();
	button->click();
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixed().size() >= 12 && dj.mixed().contains(chosen) && dj.mixed().last().startsWith(many.path()), 8000);
	/* The tune still playing from before is its first. */
	QStringList order = dj.mixed().mid(dj.mixed().size() - 12);
	QCOMPARE(order.first(), chosen);
	QStringList rest = browser->shown();
	rest.removeAll(chosen);
	QVERIFY(order.mid(1) != rest);
	order.sort();
	QStringList all = twelve;
	all.sort();
	QCOMPARE(order, all);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Asked with a tune playing on deck B, moved on and with its gain up: it
 * goes on there from where it is, and the list, which begins with it,
 * goes on from it on the other deck.
 */
void embed_test::a_tune_playing_is_the_first_of_the_list() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120 });
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	snurra_media media;
	media.path = paths[0];
	QVERIFY(dj.load(1, media));
	auto on = [&dj](const char *deck) -> snurra_tile * {
		for (snurra_tile *one : dj.findChild<QWidget *>(QLatin1String(deck))->findChildren<snurra_tile *>())
			if (one->isVisible()) return one;
		return nullptr;
	};
	snurra_tile *was = on("snurra-deck-b");
	was->set_gain_db(3);
	was->set_tempo(1.05f);
	was->set_playing(true);
	QTest::qWait(1500);
	dj.mix_list(paths);
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixing(), 5000);
	QTest::qWait(400);
	snurra_tile *now = on("snurra-deck-b");
	QVERIFY(now && now->playing());
	QCOMPARE(now->state().source, paths[0]);
	QCOMPARE(now->gain_db(), 3.0f);
	QCOMPARE(now->tempo(), 1.05f);
	const double at = double(now->frame_now()) / now->deck()->rate();
	QVERIFY2(at > 1.8 && at < 5, qPrintable(QString::number(at)));
	QVERIFY(on("snurra-deck-a") && on("snurra-deck-a")->state().source == paths[1]);
	QVERIFY2(std::abs(on("snurra-deck-a")->tempo() - 1.05f) < 1e-3f, qPrintable(QString::number(double(on("snurra-deck-a")->tempo()))));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Added as it plays (2026-12-11): after the list's last, in the order the
 * decks would play them (mixed()), and into the list it goes round with;
 * with no Auto DJ playing, Auto DJ of them. The browser's right-click on
 * the chosen tunes offers it.
 */
void embed_test::tunes_are_added_to_auto_djs_list_as_it_plays() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120, 120 });
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	dj.add_to_mix({ paths[0], paths[1] });
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixing(), 5000);
	QVERIFY(dj.findChild<QPushButton *>(QStringLiteral("snurra-auto-dj"))->isChecked());
	QTRY_COMPARE_WITH_TIMEOUT(dj.mixed().size(), qsizetype(2), 3000);
	dj.add_to_mix({ paths[2], dir.filePath(QStringLiteral("not-there.wav")) });
	QTRY_COMPARE_WITH_TIMEOUT(dj.mixed().size(), qsizetype(3), 5000);
	QCOMPARE(dj.mixed().last(), paths[2]);
	QVERIFY(dj.mixing());
	/* The menu's entry, as a right-click on the list offers it. */
	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser && browser->on_menu);
	QMenu menu;
	browser->on_menu(menu, { paths[0] });
	QAction *add = menu.findChild<QAction *>(QStringLiteral("snurra-add-to-auto-dj"));
	QVERIFY(add);
	QCOMPARE(add->text(), QStringLiteral("Add to Auto DJ"));
	add->trigger();
	QTRY_COMPARE_WITH_TIMEOUT(dj.mixed().size(), qsizetype(4), 5000);
	QCOMPARE(dj.mixed().last(), paths[0]);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The browser's right-click names each deck to load the tune on: a double
 * click took the free one, and otherwise only a drag chose (2026-12-13).
 * Not over a deck playing.
 */
void embed_test::a_tune_is_loaded_on_the_deck_its_menu_names() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120 });
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	auto on = [&dj](const char *deck) -> snurra_tile * {
		for (snurra_tile *one : dj.findChild<QWidget *>(QLatin1String(deck))->findChildren<snurra_tile *>())
			if (one->isVisible()) return one;
		return nullptr;
	};
	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser && browser->on_menu);
	{
		QMenu menu;
		browser->on_menu(menu, { paths[0] });
		QAction *onto = menu.findChild<QAction *>(QStringLiteral("snurra-load-on-B"));
		QVERIFY(onto && onto->isEnabled());
		QVERIFY(menu.findChild<QAction *>(QStringLiteral("snurra-load-on-A")));
		onto->trigger();
	}
	QTRY_VERIFY_WITH_TIMEOUT(on("snurra-deck-b") && on("snurra-deck-b")->state().source == paths[0], 5000);
	QVERIFY(!on("snurra-deck-a"));
	on("snurra-deck-b")->set_playing(true);
	QMenu menu;
	browser->on_menu(menu, { paths[1] });
	QAction *over = menu.findChild<QAction *>(QStringLiteral("snurra-load-on-B"));
	QVERIFY(over);
	QVERIFY2(!over->isEnabled(), "a playing deck was offered to load over");
	QVERIFY(menu.findChild<QAction *>(QStringLiteral("snurra-load-on-A"))->isEnabled());
	/* Several chosen: no one deck to put them on. */
	QMenu several;
	browser->on_menu(several, paths);
	QVERIFY(!several.findChild<QAction *>(QStringLiteral("snurra-load-on-A")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A deck view's height is shared by stretch, the whole of it, not what is
 * over: at 1 to the list's 3 the decks' share was under their least
 * height at any size a screen has, so with two tracks loaded at 1440 x
 * 900 the channel faders were some 45 px and the list 200 (seen in Xvfb,
 * 2026-12-13). At 6 a laptop's deck view is as before -- the list keeps
 * its rows, the faders their least -- and a taller one gives the faders
 * their throw.
 */
void embed_test::the_faders_have_their_throw_before_the_list_grows() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 120, 120 });
	snurra_dj dj;
	dj.resize(1280, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	for (int i = 0; i < 2; ++i) {
		snurra_media media;
		media.path = paths[i];
		QVERIFY(dj.load(i, media));
	}
	QTest::qWait(500);
	/* A laptop's, under its panel: what each part has. */
	dj.resize(1366, 700);
	QTest::qWait(300);
	QSlider *laptop = nullptr;
	for (QSlider *one : dj.findChildren<QSlider *>())
		if (one->accessibleName() == QLatin1String("Deck A fader")) laptop = one;
	QAbstractItemView *list = dj.findChild<snurra_library *>()->findChild<QAbstractItemView *>();
	qInfo("at 1366 x 700: fader %d of %d, list %d, waves %d", laptop->height(), laptop->sizeHint().height(), list->height(),
	      dj.findChild<QWidget *>(QStringLiteral("snurra-deck-waves"))->height());
	QVERIFY2(list->height() >= list->fontMetrics().height() * 4, qPrintable(QString::number(list->height())));
	dj.resize(1280, 900);
	QTest::qWait(300);
	qInfo("at 1280 x 900: fader %d of %d, list %d, waves %d", laptop->height(), laptop->sizeHint().height(), list->height(),
	      dj.findChild<QWidget *>(QStringLiteral("snurra-deck-waves"))->height());
	for (const QString &name : { QStringLiteral("Deck A fader"), QStringLiteral("Deck B fader") }) {
		QSlider *fader = nullptr;
		for (QSlider *one : dj.findChildren<QSlider *>())
			if (one->accessibleName() == name) fader = one;
		QVERIFY2(fader, qPrintable(name));
		QTRY_VERIFY2_WITH_TIMEOUT(fader->height() >= fader->sizeHint().height(),
		                          qPrintable(QStringLiteral("%1 %2 high of %3").arg(name).arg(fader->height()).arg(fader->sizeHint().height())), 3000);
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A toggle's on in the highlight colour (snurra_show_on): Fusion's checked
 * button is a shade darker than its unchecked one, so a running Auto DJ
 * looked the same as one stopped (2026-12-13). The size stays.
 */
void embed_test::a_toggle_on_is_drawn_so() {
	for (bool tool : { false, true }) {
		QAbstractButton *button = tool ? static_cast<QAbstractButton *>(new QToolButton) : new QPushButton;
		std::unique_ptr<QAbstractButton> owned(button);
		button->setText(QStringLiteral("Auto DJ"));
		button->setCheckable(true);
		snurra_show_on(button);
		button->resize(button->sizeHint());
		button->show();
		QVERIFY(QTest::qWaitForWindowExposed(button));
		const QSize off_size = button->sizeHint();
		const QColor highlight = button->palette().color(QPalette::Highlight);
		auto middle = [button] {
			QImage shot(button->size(), QImage::Format_RGB32);
			button->render(&shot);
			return shot.pixelColor(4, button->height() / 2);
		};
		auto near = [](const QColor &a, const QColor &b) {
			return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()) < 30;
		};
		QVERIFY2(!near(middle(), highlight), qPrintable(middle().name()));
		button->setChecked(true);
		QVERIFY2(near(middle(), highlight), qPrintable(middle().name() + QLatin1Char(' ') + highlight.name()));
		QCOMPARE(button->sizeHint(), off_size);
	}
}

/*
 * A finger held still on a label asks for its menu as a right-click does
 * (snurra_menu_on_hold), where it was pressed; a tap, or a finger that
 * moves, does not. A phone has no right button.
 */
void embed_test::a_finger_held_on_a_label_asks_for_its_menu() {
	QLabel label(QStringLiteral("120.0 BPM"));
	label.resize(200, 40);
	label.show();
	QVERIFY(QTest::qWaitForWindowExposed(&label));
	label.setContextMenuPolicy(Qt::CustomContextMenu);
	QList<QPoint> asked;
	connect(&label, &QWidget::customContextMenuRequested, &label, [&asked](const QPoint &at) { asked << at; });
	snurra_menu_on_hold(&label);
	snurra_menu_on_hold(&label);   /* once is enough: not twice the asking */
	QTest::mousePress(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QTest::qWait(800);
	QTest::mouseRelease(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QCOMPARE(asked, QList<QPoint>{ QPoint(30, 20) });
	QTest::mousePress(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QTest::qWait(200);
	QTest::mouseRelease(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QTest::qWait(700);
	QCOMPARE(asked.size(), 1);
	QTest::mousePress(&label, Qt::LeftButton, Qt::NoModifier, QPoint(30, 20));
	QTest::mouseMove(&label, QPoint(90, 20));
	QTest::qWait(800);
	QTest::mouseRelease(&label, Qt::LeftButton, Qt::NoModifier, QPoint(90, 20));
	QCOMPARE(asked.size(), 1);
}

/*
 * Tunes never analysed, as most are on a phone: the second's beats are
 * found while it waits, and it is put in the first's tempo then.
 */
void embed_test::a_tune_cued_is_put_in_tempo_once_its_beats_are_found() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QStringList paths;
	for (const int period : { 24000, 23400 }) {   /* 120 BPM, and 123 */
		paths << dir.filePath(QStringLiteral("%1.wav").arg(period));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [period](int i) {
			const double t = (i % period) / 48000.0;
			return int(20000 * std::sin(2 * M_PI * 55 * t) * std::exp(-t / 0.09));
		}));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	dj.mix_list(paths);
	QTRY_VERIFY_WITH_TIMEOUT(dj.mixing(), 5000);
	QWidget *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
	QTRY_VERIFY_WITH_TIMEOUT(b->findChild<snurra_tile *>(), 2000);
	snurra_tile *second = b->findChild<snurra_tile *>();
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(second->tempo() - 23400.0f / 24000) < 2e-3f, qPrintable(QString::number(double(second->tempo()))), 25000);
	QVERIFY(!second->playing());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The touch pad (touch_pad.h), after a Kaoss pad: on while a finger is on
 * it, across and up its program's two knobs; held, it stays; looped, what
 * was drawn goes round again in whole beats; on the deck chosen, over to
 * its next tune, or on all; in a window of its own on a desk, a section
 * of a phone's.
 */
void embed_test::a_touch_pad_plays_its_effect_where_it_is_touched() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	auto deck = [&dj] {
		snurra_tile *tile = nullptr;
		for (snurra_tile *one : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<snurra_tile *>())
			if (one->isVisible()) tile = one;
		return tile->deck();
	};
	snurra_touch_pad *pad = dj.findChild<snurra_touch_pad *>();
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-pad-toggle"));
	QVERIFY(pad && button && button->isVisible() && !pad->isVisible());
	button->click();
	QVERIFY(pad->isVisible());
	QTest::qWait(50);
	QWidget *surface = nullptr;
	for (QWidget *one : pad->findChildren<QWidget *>())
		if (one->accessibleName() == QLatin1String("X-Y effects")) surface = one;
	auto named = [pad](const char *said) -> QToolButton * {
		for (QToolButton *one : pad->findChildren<QToolButton *>())
			if (one->accessibleName() == QLatin1String(said)) return one;
		return nullptr;
	};
	QVERIFY(surface && named("X-Y hold") && named("X-Y loop") && named("X-Y on A") && named("X-Y on all"));
	auto at = [surface](double x, double y) { return QPoint(int(x * surface->width()), int((1 - y) * surface->height())); };
	/* A low pass: cutoff across, peak up. */
	QTest::mousePress(surface, Qt::LeftButton, Qt::NoModifier, at(0.25, 0.75));
	snurra_fx &fx = deck()->fx(2);
	QVERIFY(fx.on());
	QCOMPARE(fx.kind(), snurra_fx::low_pass);
	QVERIFY(std::abs(fx.param() - 0.25f) < 0.02f && std::abs(fx.extra() - 0.75f) < 0.02f);
	QTest::mouseMove(surface, at(0.5, 0.1));
	QVERIFY(std::abs(fx.param() - 0.5f) < 0.02f && std::abs(fx.extra() - 0.1f) < 0.02f);
	QTest::mouseRelease(surface, Qt::LeftButton, Qt::NoModifier, at(0.5, 0.1));
	QVERIFY(!fx.on());
	/* Held, and over to the next tune. */
	named("X-Y hold")->click();
	pad->touch(QPointF(0.4, 0.5));
	pad->lift();
	QVERIFY(fx.on());
	QVERIFY(dj.load(0, media));
	QTest::qWait(50);
	QVERIFY(deck()->fx(2).on());
	/* All that goes out instead; the deck let go. */
	named("X-Y on all")->click();
	QVERIFY(!deck()->fx(2).on());
	named("X-Y on A")->click();
	QVERIFY(deck()->fx(2).on());
	named("X-Y hold")->click();
	QVERIFY(!deck()->fx(2).on());
	/* A delay's time runs in steps of the beat. */
	for (int i = 0; i < snurra_touch_pad::programs(); ++i)
		if (snurra_touch_pad::program_name(i) == QLatin1String("Delay")) pad->set_program(i);
	pad->touch(QPointF(0, 0.5));
	QCOMPARE(deck()->fx(2).beats(), 2.0f);
	pad->touch(QPointF(1, 0.5));
	QCOMPARE(deck()->fx(2).beats(), 0.0625f);
	pad->lift();
	/* Looped: left for a quarter second, right for another, in a round of
	 * a beat -- no tune's known, so half a second. */
	pad->set_program(0);
	named("X-Y loop")->click();
	pad->touch(QPointF(0.1, 0.5));
	QTest::qWait(250);
	pad->touch(QPointF(0.9, 0.5));
	QTest::qWait(200);
	pad->lift();
	int left = 0, right = 0;
	for (int i = 0; i < 80; ++i) {
		QTest::qWait(20);
		(deck()->fx(2).param() < 0.5f ? left : right) += 1;
		QVERIFY(deck()->fx(2).on());
	}
	QVERIFY2(left > 15 && right > 15, qPrintable(QStringLiteral("%1 %2").arg(left).arg(right)));
	named("X-Y loop")->click();
	QVERIFY(!deck()->fx(2).on());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Android's Back (qtkit_back_key.h), sent as it comes there, twice over: a
 * menu closed by one and the dialog under it left for the next; with
 * nothing open it is not taken, so Qt puts the player behind.
 */
void embed_test::back_closes_what_is_open_and_then_is_not_taken() {
	QWidget player;
	player.resize(400, 600);
	player.show();
	qtkit_back_key back(*qApp, [&player] { return snurra_step_back(&player); });
	auto press = [&player] {
		bool taken = false;
		for (const QEvent::Type type : { QEvent::KeyPress, QEvent::KeyPress, QEvent::KeyRelease, QEvent::KeyRelease }) {
			QKeyEvent key(type, Qt::Key_Back, Qt::NoModifier);
			QCoreApplication::sendEvent(player.windowHandle(), &key);
			taken = taken || key.isAccepted();
		}
		return taken;
	};
	QDialog dialog(&player);
	dialog.open();
	QMenu menu(&dialog);
	menu.addAction(QStringLiteral("one"));
	menu.popup(QPoint(10, 10));
	QVERIFY(menu.isVisible() && dialog.isVisible());
	QVERIFY(press());
	QVERIFY(!menu.isVisible() && dialog.isVisible());
	QVERIFY(press());
	QVERIFY(!dialog.isVisible());
	QVERIFY(!press());
	QVERIFY(player.isVisible());
}

/*
 * A hold opens a place's menu (controls.h), and a tap whose release comes
 * late, as everything does while the phone is busy, does not: there a tap
 * was taken for a hold (qtkit, 2026-12-17).
 */
void embed_test::a_tap_heard_late_is_no_hold() {
	QLabel place(QStringLiteral("held"));
	place.resize(200, 60);
	snurra_menu_on_hold(&place);
	place.show();
	QSignalSpy asked(&place, &QWidget::customContextMenuRequested);
	const QPoint at(20, 20);
	auto event = [&](QEvent::Type type) {
		return new QMouseEvent(type, QPointF(at), QPointF(place.mapToGlobal(at)), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
	};
	/* Nothing is heard for 0.8 s, and the release a tenth after that. */
	QCoreApplication::postEvent(&place, event(QEvent::MouseButtonPress));
	QTimer::singleShot(100, &place, [&] {
		QThread::msleep(800);
		QTimer::singleShot(100, &place, [&] { QCoreApplication::postEvent(&place, event(QEvent::MouseButtonRelease)); });
	});
	QTest::qWait(1600);
	QCOMPARE(asked.size(), 0);
	QCoreApplication::postEvent(&place, event(QEvent::MouseButtonPress));
	QTRY_COMPARE_WITH_TIMEOUT(asked.size(), 1, 3000);
	QCoreApplication::postEvent(&place, event(QEvent::MouseButtonRelease));
	QTest::qWait(800);
	QCOMPARE(asked.size(), 1);
}

/*
 * A saved loop (rekordbox's memory loop, Serato's saved loop): a hot cue
 * set while a 2-beat loop plays keeps it -- at the loop's start, a second
 * long on a 120 BPM grid. Played on elsewhere, the cue goes into it
 * looping; kept with the track, a new deck view's cue does the same; a
 * cue set with no loop is plain, and a file kept before loops reads as
 * one.
 */
void embed_test::a_hot_cue_set_in_a_loop_saves_the_loop() {
#ifdef CONFIG_SNURRA_DJ
	snurra_tile::set_finds_hot_cues(false);   /* the pads empty, for the hand */
	auto finds = qScopeGuard([] { snurra_tile::set_finds_hot_cues(true); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("loops.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(20 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	snurra_cache_beats(path, -1, grid);
	snurra_media media;
	media.path = path;
	qint64 saved = -1;
	for (int round = 0; round < 2; ++round) {
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QVERIFY(dj.load(0, media));
		snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
		QVERIFY(tile);
		QTRY_VERIFY_WITH_TIMEOUT(tile->state().duration_us > 0 && tile->beats().valid(), 3000);
		const int rate = tile->deck()->rate();
		auto at = [tile, rate] { return double(tile->deck()->position_at(snurra_clock_us())) / rate; };
		tile->set_playing(true);
		if (round == 0) {
			QTest::qWait(1300);
			tile->set_loop_size(1);   /* two beats */
			tile->set_loop(true);
			QVERIFY(tile->looping());
			const int64_t from = tile->loop_from();
			tile->hot_cue(0);
			QCOMPARE(tile->hot_cue_us(0), qint64(from) * 1000000 / rate);
			QCOMPARE(tile->hot_loop_us(0), qint64(1000000));
			tile->set_loop(false);
			/* A cue with no loop playing is a plain one. */
			tile->hot_cue(1);
			QCOMPARE(tile->hot_loop_us(1), qint64(0));
			QTest::qWait(1500);
			QVERIFY(at() > tile->hot_cue_us(0) / 1e6 + 1.5);
			saved = tile->hot_cue_us(0);
		} else {
			QCOMPARE(tile->hot_cue_us(0), saved);   /* kept with the track */
			QCOMPARE(tile->hot_loop_us(0), qint64(1000000));
			QCOMPARE(tile->hot_loop_us(1), qint64(0));
		}
		QVERIFY(!tile->looping());
		tile->hot_cue(0);
		QVERIFY(tile->looping());
		QCOMPARE(tile->loop_from(), int64_t(saved * rate / 1000000));
		QCOMPARE(tile->loop_to() - tile->loop_from(), int64_t(rate));
		/* Two seconds on, still inside it. */
		QTest::qWait(300);
		for (int look = 0; look < 20; ++look) {
			const double now = at();
			QVERIFY2(now >= saved / 1e6 - 0.06 && now < saved / 1e6 + 1.06, qPrintable(QString::number(now)));
			/* Turned by the deck from the first pass, not caught by the
			 * tile a tick past its end. */
			QVERIFY2(!tile->deck()->loop_missed(), qPrintable(QStringLiteral("the deck missed the turn, round %1").arg(round)));
			QTest::qWait(100);
		}
		tile->set_playing(false);
		if (round == 1) {
			tile->clear_hot_cue(0);
			tile->clear_hot_cue(1);
		}
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Hot cues on a deck (snurra_tile::hot_cue): an 8 s WAV with a kept grid
 * at 120 BPM, playing; its first pad pressed sets a cue on the nearest
 * beat; played on, the controller's pad bound to it takes the track back
 * there, playing on; another clears it. A second pad set is kept: a deck
 * view opened afresh on the same file has it.
 */
void embed_test::hot_cues_are_set_gone_to_and_kept() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/note60"), QStringLiteral("ch_1_hotcue_1"), snurra_control_kind::button);
		bindings.bind(QStringLiteral("pads/ch1/note61"), QStringLiteral("ch_1_hotcue_1_clear"), snurra_control_kind::button);
		bindings.save();
	}
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("cues.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(8 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	snurra_cache_beats(path, -1, grid);
	snurra_media media;
	media.path = path;
	qint64 kept_second = -1;
	{
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QVERIFY(dj.load(0, media));
		QVERIFY(dj.take_controllers());
		snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
		QVERIFY(tile);
		QToolButton *first = nullptr, *second = nullptr;
		for (QToolButton *pad : tile->findChildren<QToolButton *>()) {
			if (pad->accessibleName() == QLatin1String("Hot cue 1")) first = pad;
			if (pad->accessibleName() == QLatin1String("Hot cue 2")) second = pad;
		}
		QVERIFY(first && second && first->isVisible());
		QCOMPARE(first->property("snurra_control").toString(), QStringLiteral("ch_1_hotcue_1"));
		QTRY_VERIFY_WITH_TIMEOUT(tile->state().duration_us > 0, 3000);
		tile->set_playing(true);
		QTest::qWait(1300);
		const int rate = tile->deck()->rate();
		auto at = [tile, rate] { return double(tile->deck()->position_at(snurra_clock_us())) / rate; };
		const double pressed = at();
		first->click();
		const qint64 set = tile->hot_cue_us(0);
		qInfo("pressed at %.3f s, set at %.3f s", pressed, set / 1e6);
		QVERIFY(set >= 0);
		QCOMPARE(set % 500000, 0);   /* on a beat */
		QVERIFY(std::abs(set / 1e6 - pressed) <= 0.26);
		QTest::qWait(1500);
		QVERIFY(at() > set / 1e6 + 1);

		snurra_controller *controller = dj.findChild<snurra_controller *>();
		QVERIFY(controller);
		qint64 when = snurra_clock_us();
		auto pad = [&](int number) {
			snurra_midi_event made;
			made.port = QStringLiteral("pads");
			made.kind = snurra_midi_event::note_on;
			made.number = number;
			made.value = 100;
			made.at_us = (when += 2000000);
			controller->take(made);
		};
		pad(60);
		QTRY_VERIFY_WITH_TIMEOUT(std::abs(at() - set / 1e6) < 0.3, 2000);
		QVERIFY(tile->playing());
		pad(61);
		QCOMPARE(tile->hot_cue_us(0), -1);
		second->click();
		kept_second = tile->hot_cue_us(1);
		QVERIFY(kept_second >= 0);
		/* Its menu: named, coloured, moved with both kept; one cleared
		 * takes its own along. */
		emit second->customContextMenuRequested(QPoint(2, 2));
		QMenu *menu = tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu"));
		QVERIFY(menu);
		for (QAction *one : menu->actions())
			if (one->text() == QLatin1String("Green")) one->trigger();
		menu->close();
		QCOMPARE(QColor::fromRgb(tile->hot_cue_colour(1)), QColor(0x2e, 0xa8, 0x4a));
		tile->set_hot_cue_name(1, QStringLiteral("the drop, again"));
		QVERIFY2(second->toolTip().contains(QLatin1String("the drop, again")), qPrintable(second->toolTip()));
		QVERIFY(tile->playing());
		QTest::qWait(800);
		tile->move_hot_cue(1);
		QVERIFY(tile->hot_cue_us(1) > kept_second);
		kept_second = tile->hot_cue_us(1);
		first->click();
		tile->set_hot_cue_name(0, QStringLiteral("gone"));
		tile->clear_hot_cue(0);
		QVERIFY(tile->hot_cue_name(0).isEmpty());
		/* Held by a finger: the menu, and not gone to. */
		dj.set_layout(QStringLiteral("phone"));
		tile->set_playing(false);
		QTest::qWait(100);
		const double stood = at();
		QTest::mousePress(second, Qt::LeftButton);
		QTRY_VERIFY_WITH_TIMEOUT(tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu")), 2000);
		tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu"))->close();
		QTest::mouseRelease(second, Qt::LeftButton);
		QTest::qWait(100);
		QVERIFY2(std::abs(at() - stood) < 0.01, qPrintable(QStringLiteral("%1 %2").arg(stood).arg(at())));
	}
	snurra_dj again;
	again.show();
	QVERIFY(QTest::qWaitForWindowExposed(&again));
	QVERIFY(again.load(0, media));
	snurra_tile *tile = again.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QCOMPARE(tile->hot_cue_us(1), kept_second);
	QCOMPARE(tile->hot_cue_us(0), -1);
	QCOMPARE(tile->hot_cue_name(1), QStringLiteral("the drop, again"));
	QCOMPARE(QColor::fromRgb(tile->hot_cue_colour(1)), QColor(0x2e, 0xa8, 0x4a));
	QCOMPARE(tile->hot_cue_colour(2), snurra_tile::HOT_CUE_COLOUR);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The set rendered from the decks (render.h; one set, two views): with
 * nothing unfolded there is nothing to render; a player of two tones
 * handed over and unfolded, the decks' render makes a file as long as
 * that player's own timeline.
 */
void embed_test::the_decks_render_the_player_unfolded_on_them() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.listen());
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("decks.flac"));
	QVERIFY(!dj.render_set(path));
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("by hand");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	std::vector<snurra_tile_state> player;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 3000000;
		tone.column = i;
		tone.overlap_us = i == 1 ? 1000000 : -1;
		tone.sampled_at_us = now;
		offer.states << tone;
		player.push_back(tone);
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	QVERIFY(dj.render_set(path));
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path) && !dj.findChild<QProgressDialog *>(), 20000);
	std::unique_ptr<snurra_source> made = snurra_open_source(path, 48000, 0);
	QVERIFY(made);
	QCOMPARE(made->length(), snurra_open_timeline(player, 48000)->length());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The deck view on a phone (the holder, 2026-12-10: "build the phone's
 * deck view as you guessed"): the default by the screen's size. Upright,
 * 412 x 683 as an app has of a common phone, and on its side, both decks
 * loaded, every section fits; what is played with is there in each, high
 * enough for a finger; and of the rest one section at a time. The tune
 * chosen goes on the deck whose "load" is pressed. Turned, the section
 * stays; on a larger screen it is snurra's own view with nothing missing;
 * and a layout chosen is kept whatever the size.
 */
/*
 * On a fold's cover screen, 317 wide, a deck's head showed ").0%" for its
 * tempo moved, cut between the BPM and the time (the emulator,
 * 2026-12-13); a BPM cut so would read 24.0 for 124.0. Each number is
 * drawn whole or not at all.
 */
void embed_test::a_decks_numbers_are_shown_whole_or_not_at_all() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	const QStringList paths = tunes_for_a_list(dir, { 124, 124 });
	snurra_dj dj;
	/* Letters as large as a phone's, for its few pixels across. */
	QFont large = dj.font();
	large.setPointSizeF(large.pointSizeF() * 1.8);
	dj.setFont(large);
	dj.set_layout_by_screen(true);
	dj.resize(317, 892);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	for (int i = 0; i < 2; ++i) {
		snurra_media media;
		media.path = paths[i];
		QVERIFY(dj.load(i, media));
	}
	QTest::qWait(500);
	int cut = 0;
	for (QLabel *label : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChildren<QLabel *>()) {
		const QString name = label->accessibleName();
		if (name != QLatin1String("Tempo, beats a minute") && name != QLatin1String("Key as heard") && name != QLatin1String("Tempo moved")
		    && name != QLatin1String("Time left"))
			continue;
		if (!label->isVisible() || label->text().isEmpty()) continue;
		if (label->fontMetrics().horizontalAdvance(label->text()) <= label->contentsRect().width()) continue;
		++cut;
		/* Too narrow for it: nothing of it drawn, the ground plain. */
		QImage shot(label->size(), QImage::Format_RGB32);
		shot.fill(Qt::magenta);
		label->render(&shot, QPoint(), QRegion(), QWidget::DrawChildren);
		QSet<QRgb> colours;
		for (int y = 0; y < shot.height(); ++y)
			for (int x = 0; x < shot.width(); ++x) colours.insert(shot.pixel(x, y));
		QVERIFY2(colours.size() == 1, qPrintable(QStringLiteral("%1 \"%2\" drawn in part, %3 wide").arg(name, label->text()).arg(label->width())));
	}
	QVERIFY2(cut > 0, "no number too narrow for its text: the test saw nothing");
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

#ifdef CONFIG_SNURRA_DJ
/* A finger's tap at `at` of `on`, as the screen sends it: a touch to the
 * window, the mouse Qt makes of it, double where the last was near. */
static void tap(QWidget *on, const QPoint &at, int held_ms = 30) {
	static QPointingDevice *finger = QTest::createTouchDevice();
	QWindow *window = on->window()->windowHandle();
	const QPoint there = on->mapTo(on->window(), at);
	QTest::touchEvent(window, finger).press(0, there);
	QTest::qWait(held_ms);
	QTest::touchEvent(window, finger).release(0, there);
	QCoreApplication::processEvents();
}

/* The phone's deck view with its browser shown, reading `folder`. */
static snurra_library *phone_browser(snurra_dj &dj, const QString &folder, const QSize &size) {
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

/*
 * Every folder opens under a finger (the holder, 2026-12-17: "it is not
 * possible to select or open some dirs in the browser"): names of every
 * sort, far down the list, entered in the folder view and opened in the
 * tree, by touches -- and while the tunes are still being read, when the
 * list is remade under the finger.
 */
void embed_test::a_phones_browser_opens_every_folder_by_a_finger_data() {
	QTest::addColumn<int>("view");
	QTest::addColumn<bool>("busy");
	QTest::addColumn<QSize>("size");
	for (const QSize &size : { QSize(412, 683), QSize(317, 790), QSize(860, 364) }) {
		for (int view : { int(snurra_library::folder_view), int(snurra_library::tree_view) }) {
			for (bool busy : { false, true }) {
				QTest::newRow(qPrintable(QStringLiteral("%1 %2%3").arg(size.width()).arg(view == snurra_library::folder_view ? "folders" : "tree", busy ? ", still reading" : "")))
				        << view << busy << size;
			}
		}
	}
}

void embed_test::a_phones_browser_opens_every_folder_by_a_finger() {
#ifdef CONFIG_SNURRA_DJ
	QFETCH(int, view);
	QFETCH(bool, busy);
	QFETCH(QSize, size);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	QTemporaryDir dir;
	QStringList names{ "Abba", "abba", "Abba Gold", "2 Unlimited", "10cc", "#1 hits", "100% Dance", "[2004] Album", "a.b", "Sigur R\u00f3s", "\u00c4nglar",
		           "\u041a\u0438\u043d\u043e", " led by a space", "ends in a space ", "it's", "back\\slash", "Music", "~home", "deep", "one tune in each of many words so long that no phone is wide enough for it" };
	for (int i = 0; i < 25; ++i) names << QStringLiteral("filler %1").arg(i);
	const QByteArray wav = make_wav(4800);
	for (const QString &name : std::as_const(names)) {
		const QString inside = name == QLatin1String("deep") ? name + QStringLiteral("/er/still") : name;
		QVERIFY2(QDir(dir.path()).mkpath(inside), qPrintable(name));
		for (int i = 0; i < 3; ++i) {
			QFile file(dir.filePath(inside + QStringLiteral("/tune %1.wav").arg(i)));
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(wav);
		}
	}
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), size);
	QVERIFY(browser);
	browser->set_view(snurra_library::view_t(view));
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	QAbstractItemModel *rows = list->model();
	QTRY_COMPARE_WITH_TIMEOUT(rows->rowCount(list->rootIndex()), int(names.size()), 10000);
	/* Tunes arriving the while, as on a phone's first minutes. */
	std::vector<snurra_library_entry> more;
	QTimer arriving;
	connect(&arriving, &QTimer::timeout, this, [&] {
		snurra_library_entry one;
		one.name = QStringLiteral("snurra-test:%1").arg(more.size());
		one.title = QStringLiteral("arrived %1").arg(more.size());
		more.push_back(one);
		browser->set_entries(QStringLiteral("test"), more);
	});
	if (busy) arriving.start(120);
	QStringList failed;
	int tapped = 0;
	/* All the names once; elsewhere a few, the far end of the list too. */
	const bool all = size.width() == 412 && view == snurra_library::folder_view;
	const QStringList tried = all ? names.mid(0, 22) << names.last() : QStringList{ "abba", "back\\slash", "deep", "filler 2", names.last() };
	for (const QString &name : tried) {
		auto row = [&]() -> QModelIndex {
			for (int i = 0; i < rows->rowCount(); ++i)
				if (rows->index(i, 0).data().toString() == name) return rows->index(i, 0);
			return {};
		};
		if (!row().isValid()) {
			failed << name + QStringLiteral(" (not listed)");
			continue;
		}
		list->scrollTo(row(), QAbstractItemView::PositionAtCenter);
		QTest::qWait(QApplication::doubleClickInterval() + 50);   /* apart from the tap before */
		const QRect at = list->visualRect(row());
		const QPoint on(std::min(at.left() + 60, list->viewport()->width() - 4), at.center().y());
		/* One tap opens it; who taps twice gets the same, not the folder
		 * or tune that came under the finger. */
		tap(list->viewport(), on);
		if (++tapped % 2) {
			QTest::qWait(90);
			tap(list->viewport(), on);
		}
		const auto here = [&] { return list->rootIndex().data().toString(); };
		const auto opened = [&] { return view == snurra_library::folder_view ? list->rootIndex().isValid() && here() == name : list->isExpanded(row()); };
		if (!QTest::qWaitFor(opened, 500)) failed << name + QStringLiteral(" (not opened, at \"%1\")").arg(here());
		if (view == snurra_library::folder_view) {
			/* Out again by its button, a finger's too. */
			QTest::qWait(QApplication::doubleClickInterval() + 50);
			QToolButton *up = browser->findChild<QToolButton *>(QStringLiteral("snurra-folder-up"));
			tap(up, up->rect().center());
			if (!QTest::qWaitFor([&] { return !list->rootIndex().isValid(); }, 500)) failed << name + QStringLiteral(" (not left)");
			while (list->rootIndex().isValid() && browser->go_back()) {}
		} else {
			list->collapse(row());
		}
	}
	/* And a tune in one, by its two taps, onto a deck. */
	{
		browser->set_view(snurra_library::list_view);
		QPersistentModelIndex tune;   /* the same one, whatever arrives above it */
		QVERIFY(QTest::qWaitFor([&] {
			tune = QPersistentModelIndex();
			for (int i = 0; i < rows->rowCount() && !tune.isValid(); ++i)
				if (rows->index(i, 0).data().toString().startsWith("tune")) tune = QPersistentModelIndex(rows->index(i, 0));
			return tune.isValid();
		}, 2000));
		list->scrollTo(tune, QAbstractItemView::PositionAtCenter);
		QTest::qWait(QApplication::doubleClickInterval() + 50);
		/* Two taps a machine held up came 394 ms apart where 100 were asked
		 * for, and were two taps and no double one: again, then. */
		QElapsedTimer apart;
		do {
			QTest::qWait(QApplication::doubleClickInterval() + 50);
			const QPoint on(60, list->visualRect(QModelIndex(tune)).center().y());
			tap(list->viewport(), on);
			apart.start();
			QTest::qWait(60);
			tap(list->viewport(), on);
		} while (apart.elapsed() > QApplication::doubleClickInterval() / 2 && dj.loaded(0).isEmpty() && dj.loaded(1).isEmpty());
		QTRY_VERIFY_WITH_TIMEOUT(dj.loaded(0).startsWith("tune") || dj.loaded(1).startsWith("tune"), 2000);
	}
	QVERIFY2(failed.isEmpty(), qPrintable(failed.join(QStringLiteral("; "))));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The phone's view looked over as a person with a finger finds it (the
 * holder, 2026-12-17: "on mobile there are a lot of UI bugs, make more
 * tests"): in each section, two tunes on the decks, every control that is
 * shown is inside the screen, or scrolled to; not under another; some 7 mm
 * across the way a finger finds it; and its words whole. One list of all
 * that is wrong, rather than the first.
 */
/*
 * A second window ends the program on Android while a screen reader runs
 * (project.md #in-window). So every button of a phone's view is pressed,
 * every menu asked for and every "?" answered, and no window but the
 * player's is shown.
 */
void embed_test::nothing_on_a_phone_opens_a_window_of_its_own() {
#ifdef CONFIG_SNURRA_DJ
	class window_watch : public QObject {
	public:
		QWidget *player = nullptr;
		QString by;
		QStringList opened;
		int closed = 0;
		bool eventFilter(QObject *object, QEvent *event) override {
			QWidget *widget = qobject_cast<QWidget *>(object);
			if (event->type() == QEvent::Show && widget && widget->isWindow() && widget != player) {
				opened << QStringLiteral("%1 by %2").arg(widget->objectName().isEmpty() ? QString::fromLatin1(widget->metaObject()->className()) : widget->objectName(), by);
				/* Not left up: an exec() would wait in here for good. */
				QMetaObject::invokeMethod(widget, &QWidget::close, Qt::QueuedConnection);
			}
			return false;
		}
	} watch;
	QTemporaryDir dir;
	for (const char *name : { "a", "b" }) {
		QFile file(dir.filePath(QLatin1String(name) + ".wav"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 12));
		file.close();
		snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	}
	snurra_set_in_window(true);   /* before anything is made, as on Android */
	snurra_keep_in_window(*qApp);
	/* What is pressed is kept, followers taken out among it: put back as
	 * it was, or the tests after this one find it so. */
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QHash<QString, QVariant> kept;
	for (const QString &key : settings.allKeys()) kept.insert(key, settings.value(key));
	auto after = qScopeGuard([&] {
		snurra_set_in_window(false);
		settings.sync();
		for (const QString &key : settings.allKeys())
			if (!kept.contains(key)) settings.remove(key);
		for (auto one = kept.cbegin(); one != kept.cend(); ++one) settings.setValue(one.key(), one.value());
		settings.sync();
	});
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	QTRY_VERIFY(!browser->scanning() && browser->shown().size() == 2);
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = browser->shown().at(deck);
		QVERIFY(dj.load(deck, media));
	}
	QTest::qWait(600);
	watch.player = &dj;
	qApp->installEventFilter(&watch);
	/* What opens is closed as Back would, from inside an exec() too. */
	int sheets = 0;
	QTimer shut;
	shut.setInterval(20);
	connect(&shut, &QTimer::timeout, &dj, [&sheets] {
		if (QWidget *over = snurra_open_over()) {
			++sheets;
			over->close();
		}
	});
	shut.start();
	int pressed = 0, asked = 0;
	QSet<QWidget *> done;
	for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>()) {
		section->click();
		QTest::qWait(60);
		QList<QPointer<QWidget>> all;
		for (QWidget *one : dj.findChildren<QWidget *>()) all << one;
		for (const QPointer<QWidget> &one : all) {
			if (!one || !one->isVisible() || one->window() != &dj || done.contains(one)) continue;
			done << one;
			watch.by = QStringLiteral("%1 %2").arg(QString::fromLatin1(one->metaObject()->className()), one->accessibleName().isEmpty() ? one->objectName() : one->accessibleName());
			const QPoint middle = one->rect().center();
			QContextMenuEvent menu(QContextMenuEvent::Mouse, middle, one->mapToGlobal(middle));
			QCoreApplication::sendEvent(one, &menu);
			++asked;
			if (!one) continue;
			QHelpEvent what(QEvent::WhatsThis, middle, one->mapToGlobal(middle));
			QCoreApplication::sendEvent(one, &what);
			if (QComboBox *list = qobject_cast<QComboBox *>(one)) list->showPopup();
			QAbstractButton *button = qobject_cast<QAbstractButton *>(one);
			/* Not "record", which writes into the person's own music. */
			if (button && button->isEnabled() && !section->parentWidget()->isAncestorOf(button) && button != dj.findChild<QWidget *>(QStringLiteral("snurra-record"))) {
				button->click();
				++pressed;
				QTest::qWait(30);
				if (one && button->isCheckable() && button->isChecked() && button->isEnabled()) button->click();
			}
			QCoreApplication::processEvents();
		}
	}
	/* And those folded away behind "...", which have windows of their own. */
	for (const char *name : { "snurra-rating-toggle", "snurra-screen-toggle", "snurra-pad-toggle", "snurra-followers-toggle", "snurra-layout" }) {
		QToolButton *button = dj.findChild<QToolButton *>(QLatin1String(name));
		if (!button) continue;
		watch.by = QLatin1String(name);
		button->click();
		QTest::qWait(80);
		if (button->isChecked()) button->click();
		QTest::qWait(40);
	}
	qInfo("%d pressed, %d menus asked for, %d opened over the player", pressed, asked, sheets);
	qApp->removeEventFilter(&watch);
	QVERIFY2(watch.opened.isEmpty(), qPrintable(watch.opened.join(QStringLiteral("; "))));
	QVERIFY(pressed > 40 && sheets > 10);
#endif
}

/* The X-Y surface's window, inside a phone's: titled, closed by its own button
 * and by Back, its button on the row off with it, and shown again. */
void embed_test::a_dialog_over_a_phones_view_is_closed_by_its_button_and_by_back() {
#ifdef CONFIG_SNURRA_DJ
	snurra_set_in_window(true);
	auto after = qScopeGuard([] { snurra_set_in_window(false); });
	snurra_dj dj;
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-pad-toggle"));
	QDialog *pad = dj.findChild<QDialog *>(QStringLiteral("snurra-pad-window"));
	QVERIFY(toggle && pad);
	qtkit_back_key back(*qApp, [&dj] { return snurra_step_back(&dj); });
	for (int round = 0; round < 3; ++round) {
		toggle->setChecked(true);
		QVERIFY(pad->isVisible() && !pad->isWindow() && pad->window() == &dj);
		QCOMPARE(snurra_open_over()->objectName(), QStringLiteral("snurra-cover"));
		QCOMPARE(snurra_open_over()->geometry(), dj.rect());
		QVERIFY(dj.rect().contains(QRect(pad->mapTo(&dj, QPoint()), pad->size())));
		if (round == 1) {
			QKeyEvent key(QEvent::KeyPress, Qt::Key_Back, Qt::NoModifier);
			QVERIFY(QCoreApplication::sendEvent(dj.windowHandle(), &key) && key.isAccepted());
			QKeyEvent up(QEvent::KeyRelease, Qt::Key_Back, Qt::NoModifier);
			QCoreApplication::sendEvent(dj.windowHandle(), &up);
		} else {
			QToolButton *shut = snurra_open_over()->findChild<QToolButton *>(QStringLiteral("snurra-cover-close"));
			QVERIFY(shut && shut->accessibleName().contains(pad->windowTitle()));
			QTest::mouseClick(shut, Qt::LeftButton);
		}
		QTRY_VERIFY(!pad->isVisible());
		QVERIFY(!toggle->isChecked() && !snurra_open_over());
		/* At once the second time: the last one's not cleared away yet. */
		if (round == 0) QTest::qWait(50);
	}
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	QVERIFY(dj.findChildren<QWidget *>(QStringLiteral("snurra-cover")).size() <= 1);
	/* A screen reader's finger on a menu's row finds the row, and none of
	 * what is behind; with the menu gone, what was behind. */
	{
		snurra_keep_in_window(*qApp);
		snurra_dj read;
		read.resize(412, 683);
		read.show();
		QVERIFY(QTest::qWaitForWindowExposed(&read));
		QAccessibleInterface *window = QAccessible::queryAccessibleInterface(&read);
		QVERIFY(window && window->childCount() > 3);
		auto at = [window](const QPoint &place) {
			QAccessibleInterface *one = window;
			while (QAccessibleInterface *in = one->childAt(place.x(), place.y())) one = in;
			return one->text(QAccessible::Name);
		};
		QMenu menu;
		for (const char *row : { "first", "second" }) menu.addAction(QLatin1String(row));
		snurra_popup_menu(&menu, &read, QPoint());
		QListWidget *rows = snurra_open_over()->findChild<QListWidget *>();
		QVERIFY(rows && rows->count() == 2);
		const QPoint second = rows->viewport()->mapToGlobal(rows->visualItemRect(rows->item(1)).center());
		QCOMPARE(window->childCount(), 1);
		QCOMPARE(at(second), QStringLiteral("second"));
		snurra_open_over()->close();
		QVERIFY(window->childCount() > 3);
		QVERIFY(at(second) != QLatin1String("second"));
	}
	/* A message and a line asked for, the same. */
	QPointer<QMessageBox> said = snurra_say(&dj, QMessageBox::Information, QStringLiteral("Title"), QStringLiteral("Something said"));
	QVERIFY(said->isVisible() && !said->isWindow());
	QTest::mouseClick(said->button(QMessageBox::Ok), Qt::LeftButton);
	QTRY_VERIFY(!said);
	QString given;
	snurra_ask_line(&dj, QStringLiteral("Name"), QStringLiteral("Its name:"), QStringLiteral("old"), [&given](const QString &line) { given = line; });
	QInputDialog *line = dj.findChild<QInputDialog *>();
	QVERIFY(line && line->isVisible() && !line->isWindow());
	line->setTextValue(QStringLiteral("new"));
	line->accept();
	QTRY_COMPARE(given, QStringLiteral("new"));
	QTRY_VERIFY(!snurra_open_over());
#endif
}

/* As TalkBack's double tap: the row's cell toggled, which only selects. A
 * folder is entered by it, and a tune chosen and not more. */
void embed_test::a_screen_reader_opens_a_folder_on_a_phone() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("folder")));
	for (const char *name : { "folder/inside", "outside" }) {
		QFile file(dir.filePath(QLatin1String(name) + ".wav"));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	qApp->setProperty("snurra_read_aloud", true);
	auto after = qScopeGuard([] { qApp->setProperty("snurra_read_aloud", QVariant()); });
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	browser->set_view(snurra_library::folder_view);
	QTreeView *list = browser->findChild<QTreeView *>();
	auto names = [list] {
		QStringList all;
		for (int row = 0; row < list->model()->rowCount(list->rootIndex()); ++row) all << list->model()->index(row, 0, list->rootIndex()).data().toString();
		return all;
	};
	QTRY_COMPARE(names(), (QStringList{ QStringLiteral("folder"), QStringLiteral("outside") }));
	QTest::qWait(300);
	auto reader_taps = [list](int row) {
		QAccessibleInterface *table = QAccessible::queryAccessibleInterface(list);
		QAccessibleInterface *cell = table && table->tableInterface() ? table->tableInterface()->cellAt(row, 0) : nullptr;
		if (!cell || !cell->actionInterface()) return false;
		cell->actionInterface()->doAction(QAccessibleActionInterface::toggleAction());
		return true;
	};
	QVERIFY(reader_taps(1));
	QTRY_COMPARE(browser->chosen().size(), 1);
	QCOMPARE(browser->current(), dir.filePath(QStringLiteral("outside.wav")));
	QTest::qWait(QApplication::doubleClickInterval());
	QCOMPARE(names().size(), 2);
	QVERIFY(reader_taps(0));
	QTRY_COMPARE(names(), QStringList{ QStringLiteral("inside") });
	/* Back, and in once more. */
	QVERIFY(browser->go_back());
	QTRY_COMPARE(names().size(), 2);
	QTest::qWait(QApplication::doubleClickInterval() + 50);
	QVERIFY(reader_taps(0));
	QTRY_COMPARE(names(), QStringList{ QStringLiteral("inside") });
	/* And in the tree: opened, and closed again. */
	QVERIFY(browser->go_back());
	browser->set_view(snurra_library::tree_view);
	const QPersistentModelIndex folder = list->model()->index(0, 0);
	QTRY_COMPARE(folder.data().toString(), QStringLiteral("folder"));
	list->collapse(folder);
	QTest::qWait(QApplication::doubleClickInterval());
	QVERIFY(reader_taps(0));
	QTRY_VERIFY(list->isExpanded(folder));
	QTest::qWait(QApplication::doubleClickInterval() + 50);
	QVERIFY(reader_taps(0));
	QTRY_VERIFY(!list->isExpanded(folder));
#endif
}

void embed_test::every_control_on_a_phone_is_whole_and_within_reach_data() {
	QTest::addColumn<QSize>("size");
	for (const QSize &size : { QSize(412, 683), QSize(360, 640), QSize(317, 790), QSize(860, 364), QSize(780, 360) })
		QTest::newRow(qPrintable(QStringLiteral("%1 x %2").arg(size.width()).arg(size.height()))) << size;
}

/* The folders' column hidden, their order looked like none; and a playlist
 * is no tune, which Android's Qt takes it for. */
void embed_test::a_phones_list_goes_by_name_and_has_no_playlists() {
	QTemporaryDir dir;
	for (const char *name : { "a/zebra.wav", "b/ant.wav", "c/moth.wav", "b/empty.m3u", "b/mix.M3U8", "b/radio.pls" }) {
		const QString path = dir.filePath(QLatin1String(name));
		QVERIFY(QDir().mkpath(QFileInfo(path).path()));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		if (path.endsWith(QLatin1String(".wav"))) file.write(make_wav(48000));
		else QVERIFY(!snurra_playable_by_name(path));
	}
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	browser->set_view(snurra_library::list_view);
	QTRY_VERIFY(!browser->scanning() && browser->shown().size() == 3);
	QStringList names;
	for (const QString &path : browser->shown()) names << QFileInfo(path).completeBaseName();
	QCOMPARE(names, QStringList({ "ant", "moth", "zebra" }));
}

/* It waits for its reader as it closes, so the reader has to stop within a
 * folder and not only between them. Where the disk is fast it stops anyway:
 * SNURRA_PHOTOS=20000 with strace's -e inject=access:delay_enter=1000 is a
 * phone's. */
void embed_test::a_browser_closes_while_a_folder_of_photos_is_read() {
	QTemporaryDir dir;
	const int photos = qEnvironmentVariableIsSet("SNURRA_PHOTOS") ? qEnvironmentVariableIntValue("SNURRA_PHOTOS") : 2000;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("camera")));
	auto photo = [&](int n) {
		QFile file(dir.filePath(QStringLiteral("camera/%1.jpg").arg(n)));
		return file.open(QIODevice::WriteOnly);
	};
	QFile tune(dir.filePath(QStringLiteral("tune.wav")));
	QVERIFY(tune.open(QIODevice::WriteOnly));
	tune.write(make_wav(48000));
	tune.close();
	{
		snurra_library first;
		first.set_folder(dir.path());
		QTRY_VERIFY(!first.scanning() && first.shown().size() == 1);
	}
	for (int n = 0; n < photos; ++n) QVERIFY(photo(n));
	auto again = std::make_unique<snurra_library>();
	again->set_folder(dir.path());
	QTRY_VERIFY(!again->scanning() && again->shown().size() == 1);
	QTest::qWait(200);   /* its reader in the photos */
	QElapsedTimer took;
	took.start();
	again.reset();
	QVERIFY2(took.elapsed() < 1500, qPrintable(QStringLiteral("%1 ms to close").arg(took.elapsed())));
}

/* A list still being read looks like one with no music (the holder,
 * 2026-12-20): its bar is there from the first moment, says how far where
 * that is known, only goes on, and is away once all is read, given up or
 * found to be nothing. */
void embed_test::the_list_says_how_far_it_is_read() {
	QTemporaryDir dir, empty;
	for (int n = 0; n < 300; ++n) {
		QFile tune(dir.filePath(QStringLiteral("%1.wav").arg(n)));
		QVERIFY(tune.open(QIODevice::WriteOnly));
		tune.write(make_wav(480));
	}
	for (const bool kept : { false, true }) {
		snurra_library browser;
		browser.resize(600, 400);
		browser.show();
		QProgressBar *bar = browser.findChild<QProgressBar *>(QStringLiteral("snurra-library-loading"));
		QVERIFY(bar && QTest::qWaitForWindowExposed(&browser));
		QTRY_VERIFY(bar->isHidden());
		std::vector<int> seen;
		connect(bar, &QProgressBar::valueChanged, bar, [&] { if (bar->maximum() > 0) seen.push_back(bar->value() * 100 / bar->maximum()); });
		browser.set_folder(dir.path());
		QVERIFY(!bar->isHidden());
		QTRY_VERIFY2(bar->isHidden(), kept ? "kept" : "new");
		QCOMPARE(browser.shown().size(), 300);
		/* Kept, all of it is there at once, and nothing to count. */
		QVERIFY((kept || seen.size() > 1) && std::is_sorted(seen.begin(), seen.end()));
		browser.set_folder(dir.path());
		browser.set_folder(empty.path());
		QVERIFY(!bar->isHidden());
		QTRY_VERIFY(bar->isHidden());
		QCOMPARE(browser.shown().size(), 0);
	}
}

/* The holder, 2026-12-20: "browser keeps losing its position after loading
 * something, this happens very often." What follows a load -- the tune
 * scanned, its finds written beside it, marked as played, what mixes with it
 * tinted, the decks' parts coming and going -- leaves the same tune at the
 * same height, the same one chosen and the same folder open. */
void embed_test::the_list_stays_where_it_is_as_a_tune_is_loaded_data() {
	QTest::addColumn<int>("view");
	QTest::addColumn<QString>("search");
	QTest::addColumn<QSize>("size");
	QTest::addColumn<int>("column");
	for (const QSize size : { QSize(1400, 900), QSize(412, 683) }) {
		for (const int view : { snurra_library::list_view, snurra_library::folder_view, snurra_library::tree_view }) {
			for (const char *search : { "", "tune" }) {
				for (const int column : { 0, 2 })
					QTest::addRow("%d view %d '%s' by %d", size.width(), view, search, column) << view << QString::fromLatin1(search) << size << column;
			}
		}
	}
}

void embed_test::the_list_stays_where_it_is_as_a_tune_is_loaded() {
	QFETCH(int, view);
	QFETCH(QString, search);
	QFETCH(QSize, size);
	QFETCH(int, column);
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.setValue(QStringLiteral("scan/quick"), true);
	const auto back = qScopeGuard([&] { settings.setValue(QStringLiteral("scan/quick"), false); });
	QTemporaryDir dir;
	const QByteArray sound = make_wav(48000 * 4);
	for (int n = 0; n < 120; ++n) {
		const QString path = dir.filePath(QStringLiteral("%1/inside/tune %2.wav").arg(n < 60 ? QStringLiteral("one") : QStringLiteral("two")).arg(n));
		QVERIFY(QDir().mkpath(QFileInfo(path).path()));
		QFile tune(path);
		QVERIFY(tune.open(QIODevice::WriteOnly) && tune.write(sound) > 0);
	}
	snurra_dj dj;
	snurra_library *browser = nullptr;
	if (size.width() < 600) browser = phone_browser(dj, dir.path(), size);
	else {
		browser = dj.findChild<snurra_library *>();
		dj.resize(size);
		dj.show();
		QVERIFY(browser && QTest::qWaitForWindowExposed(&dj));
		browser->set_folder(dir.path());
	}
	QVERIFY(browser);
	QTRY_VERIFY(!browser->scanning() && browser->shown().size() == 120);
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	list->sortByColumn(column, Qt::AscendingOrder);
	browser->set_view(snurra_library::view_t(view));
	if (!search.isEmpty()) browser->set_search(search);
	/* Down to the tunes, under folders. */
	if (view == snurra_library::tree_view) {
		list->expandAll();
	} else if (view == snurra_library::folder_view) {
		for (int deep = 0; deep < 2; ++deep) {
			const QModelIndex folder = list->model()->index(0, 0, list->rootIndex());
			if (size.width() < 600) QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualRect(folder).center());
			else emit list->doubleClicked(folder);
			QTest::qWait(QApplication::doubleClickInterval() + 50);   /* apart from the tap after */
		}
		QVERIFY(list->rootIndex().isValid());
	}
	QTest::qWait(300);
	QScrollBar *bar = list->verticalScrollBar();
	QVERIFY(bar->maximum() > 4);
	bar->setValue(bar->maximum() / 2);
	QTest::qWait(1200);   /* what is in sight glanced at */
	const auto seen = [&] {
		const QModelIndex row = list->indexAt(QPoint(4, 1));
		return QStringLiteral("%1 at %2 in %3").arg(row.data().toString()).arg(list->visualRect(row).top()).arg(list->rootIndex().data().toString());
	};
	const QModelIndex wanted = list->indexBelow(list->indexBelow(list->indexAt(QPoint(4, 1))));
	const QPoint at = list->visualRect(wanted).center();
	const QString tune = wanted.data().toString();
	const QString before = seen();
	QStringList moved;
	const auto watch = [&](int ms, const char *when) {
		for (QElapsedTimer took = [] { QElapsedTimer t; t.start(); return t; }(); took.elapsed() < ms;) {
			QTest::qWait(20);
			const QString now = seen(), chosen = list->currentIndex().siblingAtColumn(0).data().toString();
			if (now == before && chosen == tune) continue;
			moved << QStringLiteral("%1 +%2 ms: %3, chosen %4; was %5, %6").arg(QLatin1String(when)).arg(took.elapsed()).arg(now, chosen, before, tune);
			return;
		}
	};
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, at);
	QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, at);
	QTRY_VERIFY(!dj.loaded(0).isEmpty());
	watch(2500, "loaded");
	if (moved.isEmpty()) {
		const QList<snurra_tile *> tiles = dj.findChildren<snurra_tile *>();
		for (snurra_tile *one : tiles) one->set_playing(true);
		watch(1500, "playing");
		QApplication::sendEvent(browser->window(), new QEvent(QEvent::WindowActivate));
		watch(1500, "come back to");
	}
	QVERIFY2(moved.isEmpty(), qPrintable(moved.join(QLatin1Char('\n'))));
}

/* And the same as what is in the background comes in: the list's own tunes
 * and their names while it fills, and new ones in their folders after. */
void embed_test::the_list_stays_where_it_is_as_it_is_filled_data() {
	QTest::addColumn<int>("view");
	QTest::addColumn<bool>("kept");
	for (const int view : { snurra_library::list_view, snurra_library::folder_view, snurra_library::tree_view })
		for (const bool kept : { false, true }) QTest::addRow("view %d %s", view, kept ? "kept" : "new") << view << kept;
}

void embed_test::the_list_stays_where_it_is_as_it_is_filled() {
	QFETCH(int, view);
	QFETCH(bool, kept);
	QTemporaryDir dir;
	const QByteArray sound = make_wav(480);
	const auto make = [&](const QString &name) {
		const QString path = dir.filePath(name);
		QFile tune(path);
		return QDir().mkpath(QFileInfo(path).path()) && tune.open(QIODevice::WriteOnly) && tune.write(sound) > 0;
	};
	for (int n = 0; n < 6000; ++n) QVERIFY(make(QStringLiteral("f%1/tune %2.wav").arg(n % 4).arg(n)));
	if (kept) {
		snurra_library first;
		first.set_folder(dir.path());
		QTRY_VERIFY_WITH_TIMEOUT(!first.loading() && first.shown().size() == 6000, 60000);
	}
	snurra_library browser;
	browser.resize(700, 500);
	browser.show();
	QVERIFY(QTest::qWaitForWindowExposed(&browser));
	QTreeView *list = qobject_cast<QTreeView *>(browser.list());
	list->sortByColumn(0, Qt::AscendingOrder);
	browser.set_view(snurra_library::view_t(view));
	browser.set_folder(dir.path());
	QTRY_VERIFY(list->model()->rowCount() > 0);
	if (view == snurra_library::folder_view) {
		QTRY_VERIFY(list->model()->rowCount() > 1);
		emit list->doubleClicked(list->model()->index(1, 0, list->rootIndex()));
	}
	if (view == snurra_library::tree_view) {
		QTRY_VERIFY(list->model()->rowCount() > 1);
		list->expand(list->model()->index(1, 0));
	}
	QTest::qWait(1);
	QScrollBar *bar = list->verticalScrollBar();
	QTRY_VERIFY(bar->maximum() > 60);
	bar->setValue(40);
	const auto seen = [&] {
		const QModelIndex row = list->indexAt(QPoint(4, 1));
		return QStringLiteral("%1 at %2 in %3").arg(row.data().toString()).arg(list->visualRect(row).top()).arg(list->rootIndex().data().toString());
	};
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualRect(list->indexBelow(list->indexAt(QPoint(4, 1)))).center());
	const QString before = seen(), chosen = browser.current();
	QVERIFY(!chosen.isEmpty());
	QStringList moved;
	const auto watch = [&](const char *when, const std::function<bool()> &until) {
		for (QElapsedTimer took = [] { QElapsedTimer t; t.start(); return t; }(); moved.isEmpty() && !until() && took.elapsed() < 60000;) {
			QTest::qWait(2);
			if (seen() != before || browser.current() != chosen)
				moved << QStringLiteral("%1 +%2 ms: %3, chosen %4; was %5, %6").arg(QLatin1String(when)).arg(took.elapsed()).arg(seen(), browser.current(), before, chosen);
		}
	};
	watch("filling", [&] { return !browser.loading(); });
	const qsizetype listed = browser.shown().size();
	QVERIFY(make(QStringLiteral("f1/aaa.wav")) && make(QStringLiteral("f0/aaa.wav")) && make(QStringLiteral("a new one/tune.wav")));
	QApplication::sendEvent(&browser, new QEvent(QEvent::WindowActivate));
	watch("new ones", [&] { return browser.shown().size() > listed; });
	QElapsedTimer more;
	more.start();
	watch("after", [&] { return more.elapsed() > 2500; });
	QVERIFY2(moved.isEmpty(), qPrintable(moved.join(QLatin1Char('\n'))));
}

void embed_test::every_control_on_a_phone_is_whole_and_within_reach() {
#ifdef CONFIG_SNURRA_DJ
	QFETCH(QSize, size);
	QTemporaryDir dir;
	for (const char *name : { "A long name of a tune by somebody", "b", "c" }) {
		QDir().mkpath(dir.filePath(QLatin1String("folder")));
		for (const char *in : { "", "folder/" }) {
			QFile file(dir.filePath(QLatin1String(in) + QLatin1String(name) + ".wav"));
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(make_wav(48000 * 12));
		}
		snurra_cache_beats(dir.filePath(QLatin1String(name) + ".wav"), -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	}
	{
		/* With words, whose line takes its height from the rest. */
		QFile lrc(dir.filePath(QStringLiteral("b.lrc")));
		QVERIFY(lrc.open(QIODevice::WriteOnly));
		lrc.write("[00:00.00]the first line of it\n[00:09.00]\n");
	}
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), size);
	QVERIFY(browser);
	browser->set_view(snurra_library::folder_view);
	QTRY_VERIFY(!browser->scanning() && browser->shown().size() == 3);
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = browser->shown().at(deck);
		QVERIFY(dj.load(deck, media));
	}
	QTest::qWait(600);
	constexpr int FINGER = 32;   /* the least either way; TOUCH, 42, is what the main ones have */
	QStringList wrong;
	auto name_of = [](const QWidget *one) {
		const QString text = one->property("text").toString();
		return (one->accessibleName().isEmpty() ? one->objectName().isEmpty() ? QString::fromLatin1(one->metaObject()->className()) : one->objectName() : one->accessibleName())
		       + (text.isEmpty() ? QString() : QStringLiteral(" \"%1\"").arg(text));
	};
	for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>()) {
		const QString in = section->text();
		section->click();
		QTest::qWait(150);
		if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/all-%2x%3-%4.png").arg(qEnvironmentVariable("SNURRA_SHOTS")).arg(size.width()).arg(size.height()).arg(in));
		QSet<QString> said;
		auto tell = [&](const QWidget *one, const QString &what) {
			const QString line = QStringLiteral("%1: %2 %3").arg(in, name_of(one), what);
			if (!said.contains(line)) wrong << line;
			said.insert(line);
		};
		if (dj.size() != size) wrong << QStringLiteral("%1: the view is %2 x %3").arg(in).arg(dj.width()).arg(dj.height());
		for (QWidget *one : dj.findChildren<QWidget *>()) {
			const bool control = qobject_cast<QAbstractButton *>(one) || qobject_cast<QAbstractSlider *>(one) || qobject_cast<QComboBox *>(one) || qobject_cast<QLineEdit *>(one);
			const QLabel *label = qobject_cast<QLabel *>(one);
			if (!one->isVisible() || (!control && !label) || one->window() != &dj || qobject_cast<QScrollBar *>(one)) continue;
			if (one->parentWidget() && (qobject_cast<QComboBox *>(one->parentWidget()) || qobject_cast<QLineEdit *>(one->parentWidget()))) continue;
			/* In a scrolling part, brought into sight first. */
			bool scrolled = false;
			for (QWidget *up = one->parentWidget(); up && up != &dj; up = up->parentWidget())
				if (QScrollArea *area = qobject_cast<QScrollArea *>(up)) {
					/* Of a text field Qt brings the cursor alone. */
					area->ensureWidgetVisible(one, 0, qobject_cast<QLineEdit *>(one) ? one->height() : 0);
					scrolled = true;
				}
			if (scrolled) QCoreApplication::processEvents();
			const QRect at(one->mapTo(&dj, QPoint(0, 0)), one->size());
			if (label) {
				if (label->text().isEmpty() || label->wordWrap() || label->sizePolicy().horizontalPolicy() == QSizePolicy::Ignored) continue;
				if (label->textFormat() != Qt::RichText && label->fontMetrics().horizontalAdvance(label->text()) > label->width()) tell(one, QStringLiteral("cut: %1 wide").arg(label->width()));
				continue;
			}
			if (!dj.rect().contains(at)) tell(one, QStringLiteral("outside: %1,%2 %3x%4").arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height()));
			/* A fader longer than the part it scrolls in is pulled where it shows. */
			const bool longer = scrolled && one->height() > dj.height() / 3;
			if (!longer && one->visibleRegion().boundingRect() != one->rect()) tell(one, QStringLiteral("clipped: %1x%2 shown of %3x%4").arg(one->visibleRegion().boundingRect().width()).arg(one->visibleRegion().boundingRect().height()).arg(one->width()).arg(one->height()));
			QWidget *hit = dj.childAt(at.center());
			while (hit && hit != one) hit = hit->parentWidget();
			if (hit != one) {
				QWidget *over = dj.childAt(at.center());
				tell(one, QStringLiteral("covered by %1").arg(over ? name_of(over) : QStringLiteral("nothing")));
			}
			if (std::max(one->width(), one->height()) < FINGER || std::min(one->width(), one->height()) < FINGER * 2 / 3) tell(one, QStringLiteral("small: %1x%2").arg(one->width()).arg(one->height()));
			if (QAbstractButton *button = qobject_cast<QAbstractButton *>(one); button && !button->text().isEmpty() && !(qobject_cast<QToolButton *>(one) && qobject_cast<QToolButton *>(one)->toolButtonStyle() == Qt::ToolButtonIconOnly && !button->icon().isNull())
			    && button->fontMetrics().horizontalAdvance(button->text()) > button->width())
				tell(one, QStringLiteral("cut: %1 wide of %2").arg(button->width()).arg(button->fontMetrics().horizontalAdvance(button->text())));
			if (QComboBox *box = qobject_cast<QComboBox *>(one); box && box->fontMetrics().horizontalAdvance(box->currentText()) > box->width() - 8)
				tell(one, QStringLiteral("cut: \"%1\" in %2").arg(box->currentText()).arg(box->width()));
		}
	}
	/* And the music's list long enough to look through. */
	for (QToolButton *section : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>())
		if (section->text() == QLatin1String("music")) section->click();
	QTest::qWait(150);
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	const int rows = list->viewport()->height() / std::max(1, list->sizeHintForRow(0));
	if (rows < (size.width() > size.height() ? 3 : 6)) wrong << QStringLiteral("music: the list shows %1 rows").arg(rows);
	QVERIFY2(wrong.isEmpty(), qPrintable(QLatin1Char('\n') + wrong.join(QLatin1Char('\n'))));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}


/*
 * A phone's browser in the deck view scrolls under a finger, and stays
 * where it was left while a deck plays (the holder on the Fold3,
 * 2026-12-15: "scrolling the browser is broken"): two hundred tunes, one
 * playing on deck A, a finger drawn up the list; it has moved, and two
 * seconds on it is still there.
 */
void embed_test::a_phones_browser_scrolls_under_a_finger_and_stays() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	for (int i = 0; i < 200; ++i) {
		QFile file(dir.filePath(QStringLiteral("tune%1.wav").arg(i, 3, 10, QLatin1Char('0'))));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * (i == 0 ? 20 : 1)));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(317, 790);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 200, 10000);
	browser->choose_row(0);
	QToolButton *load = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"));
	QVERIFY(load);
	load->click();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(deck && deck->deck()->length() > 0, 5000);
	deck->set_playing(true);
	QWidget *bar = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"));
	for (QToolButton *one : bar->findChildren<QToolButton *>())
		if (one->text() == QLatin1String("music")) one->click();
	QTRY_VERIFY(browser->isVisible());
	QTest::qWait(300);
	QTreeView *view = browser->findChild<QTreeView *>();
	QVERIFY(view && view->isVisible());
	QWidget *port = view->viewport();
	QVERIFY2(port->height() > 100, qPrintable(QStringLiteral("the list %1 high").arg(port->height())));
	view->verticalScrollBar()->setValue(0);
	QCOMPARE(view->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
	/* Pulled down past the top, and across: the list's frame stays where
	 * it is -- Qt's overshoot moved it, any way the finger went. */
	const QRect frame = port->geometry();
	{
		QPoint from(port->width() / 2, 20);
		QTest::mousePress(port, Qt::LeftButton, {}, from);
		bool still = true;
		for (int step = 0; step < 20; ++step) {
			from += QPoint(4, 12);
			QMouseEvent move(QEvent::MouseMove, from, port->mapToGlobal(from), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
			QApplication::sendEvent(port, &move);
			QTest::qWait(16);
			still = still && port->geometry() == frame;
		}
		QTest::mouseRelease(port, Qt::LeftButton, {}, from);
		QVERIFY2(still && port->geometry() == frame, "the list's frame moved under the finger");
		QTRY_VERIFY_WITH_TIMEOUT(QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
		QCOMPARE(view->verticalScrollBar()->value(), 0);
		QCOMPARE(view->horizontalScrollBar()->value(), 0);
	}
	QPoint at(port->width() / 2, port->height() - 10);
	QTest::mousePress(port, Qt::LeftButton, {}, at);
	for (int step = 0; step < 20; ++step) {
		at.ry() -= std::max(1, (port->height() - 20) / 20);
		QMouseEvent move(QEvent::MouseMove, at, port->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
		QApplication::sendEvent(port, &move);
		QTest::qWait(16);
	}
	QTest::mouseRelease(port, Qt::LeftButton, {}, at);
	QTRY_VERIFY_WITH_TIMEOUT(view->verticalScrollBar()->value() > 0, 2000);
	QTRY_VERIFY_WITH_TIMEOUT(QScroller::scroller(port)->state() == QScroller::Inactive, 5000);
	const int left = view->verticalScrollBar()->value();
	QTest::qWait(2000);
	QVERIFY2(view->verticalScrollBar()->value() == left && deck->playing(),
	         qPrintable(QStringLiteral("left at %1, now at %2").arg(left).arg(view->verticalScrollBar()->value())));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* Four decks on a phone: C and D, made after the layout was applied,
 * show the section the others do and are laid out for a finger --
 * they had every section at once and buttons of a mouse's size
 * (2026-12-24). */
void embed_test::a_phones_four_decks_show_a_section_at_a_time_each_for_a_finger() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	for (const char *name : { "a.wav", "b.wav" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	QWidget *bar = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"));
	auto choose = [bar](const QString &section) {
		for (QToolButton *one : bar->findChildren<QToolButton *>())
			if (one->text() == section) {
				one->click();
				return one->isChecked();
			}
		return false;
	};
	auto named = [](QWidget *in, const QString &name) -> QWidget * {
		for (QWidget *one : in->findChildren<QWidget *>())
			if (one->accessibleName() == name) return one;
		return nullptr;
	};
	/* The EQ chosen with two, then two more: C and D, empty, show the EQ
	 * alone, and their load is a finger's. */
	QVERIFY(choose(QStringLiteral("EQ")));
	dj.set_deck_count(4);
	QTest::qWait(60);
	for (const char *letter : { "c", "d" }) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-") + QLatin1String(letter));
		QVERIFY(place);
		QToolButton *load = place->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"));
		QVERIFY2(load && load->minimumHeight() >= snurra_tile::TOUCH, qPrintable(QStringLiteral("deck %1's load asks %2 high").arg(QLatin1String(letter)).arg(load ? load->minimumHeight() : -1)));
		for (const char *part : { "cues_part", "eq_part", "fx_part", "drums_part" }) {
			QWidget *one = place->findChild<QWidget *>(QLatin1String(part));
			QVERIFY2(one && one->isVisible() == (QByteArray(part) == "eq_part"), qPrintable(QStringLiteral("deck %1, the EQ chosen: its %2 %3").arg(QLatin1String(letter), QLatin1String(part), one && one->isVisible() ? QStringLiteral("shown") : QStringLiteral("hidden"))));
		}
	}
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 2, 5000);
	for (int deck = 0; deck < 4; ++deck) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + deck)))));
		QVERIFY(place);
		snurra_media media;
		media.path = dir.filePath(deck % 2 ? QStringLiteral("b.wav") : QStringLiteral("a.wav"));
		QVERIFY(dj.load(deck, media));
	}
	QTRY_VERIFY_WITH_TIMEOUT(!dj.loaded(3).isEmpty(), 5000);
	/* Loaded, still the EQ alone; then the cues, chosen. */
	for (const char *section : { "", "cues" }) {
		if (*section) QVERIFY(choose(QLatin1String(section)));
		else section = "EQ";
		QTest::qWait(60);
		for (int deck = 0; deck < 4; ++deck) {
			const QString letter(QChar(QLatin1Char(char('a' + deck))));
			QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-") + letter);
			QWidget *cue = named(place, QStringLiteral("Hot cue 1"));
			QWidget *lock = named(place, QStringLiteral("Key lock"));
			QVERIFY2(cue && lock, qPrintable(letter));
			QVERIFY2(cue->isVisible() == (QByteArray(section) == "cues"), qPrintable(QStringLiteral("deck %1, %2: its hot cues %3").arg(letter, QLatin1String(section), cue->isVisible() ? QStringLiteral("shown") : QStringLiteral("hidden"))));
			QVERIFY2(lock->isVisible() == (QByteArray(section) == "EQ"), qPrintable(QStringLiteral("deck %1, %2: its key lock %3").arg(letter, QLatin1String(section), lock->isVisible() ? QStringLiteral("shown") : QStringLiteral("hidden"))));
			QToolButton *load = place->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"));
			QVERIFY2(load->minimumHeight() >= snurra_tile::TOUCH, qPrintable(QStringLiteral("deck %1's load asks %2 high").arg(letter).arg(load->minimumHeight())));
		}
	}
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/phone-four-decks.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* A section's button in the reader's language, and still the section it
 * names: the layout's word had been shown as it is in the file. */
void embed_test::a_sections_name_is_in_the_readers_language() {
#ifdef CONFIG_SNURRA_DJ
	class shouting : public QTranslator {
	public:
		QString translate(const char *context, const char *source, const char *, int) const override {
			if (QByteArray(context) == "snurra_dj" && (QByteArray(source) == "cues" || QByteArray(source) == "EQ"))
				return QString::fromLatin1(source).toUpper() + QStringLiteral("!");
			return {};
		}
		bool isEmpty() const override { return false; }
	};
	shouting translator;
	QVERIFY(QCoreApplication::installTranslator(&translator));
	auto out = qScopeGuard([&translator] { QCoreApplication::removeTranslator(&translator); });
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	QWidget *bar = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"));
	QStringList names;
	QToolButton *cues = nullptr, *eq = nullptr;
	for (QToolButton *one : bar->findChildren<QToolButton *>()) {
		names << one->text();
		if (one->text() == QLatin1String("CUES!")) cues = one;
		if (one->text() == QLatin1String("EQ!")) eq = one;
	}
	QVERIFY2(cues && eq, qPrintable(names.join(QStringLiteral(", "))));
	/* What has no translation, as the file says it. */
	QVERIFY2(names.contains(QStringLiteral("FX")), qPrintable(names.join(QStringLiteral(", "))));
	QCOMPARE(cues->accessibleName(), QStringLiteral("Show CUES!"));
	cues->click();
	QVERIFY(cues->isChecked() && !eq->isChecked());
	eq->click();
	QVERIFY(eq->isChecked() && !cues->isChecked());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* The deck's tools -- continuous, tone, the crossfader side -- whole
 * in their row in compact, however they flow: at 1024 x 600 they went
 * under one another onto a line the row had no height for, "tone" and
 * the side cut off (2026-12-24). */
void embed_test::a_compact_decks_tools_stand_whole_in_their_row() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("tools.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	for (const int count : { 2, 4 }) {
		snurra_dj dj;
		dj.set_deck_count(count);
		dj.choose_layout(QStringLiteral("compact"));
		dj.resize(1024, 600);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		snurra_media media;
		media.path = path;
		for (int i = 0; i < count; ++i) QVERIFY(dj.load(i, media));
		QTest::qWait(200);
		if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/compact-%2-decks.png").arg(qEnvironmentVariable("SNURRA_SHOTS")).arg(count));
		for (int i = 0; i < count; ++i) {
			QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))));
			QWidget *right = place->findChild<QWidget *>(QStringLiteral("snurra-deck-tools-right"));
			QVERIFY(right && right->isVisible());
			const QString where = QStringLiteral("%1 decks, deck %2 at %3 x %4").arg(count).arg(QChar(QLatin1Char(char('A' + i)))).arg(dj.width()).arg(dj.height());
			QVERIFY2(right->height() >= right->heightForWidth(right->width()),
			         qPrintable(QStringLiteral("%1: its tools %2 high of the %3 their flow asks at %4 wide").arg(where).arg(right->height()).arg(right->heightForWidth(right->width())).arg(right->width())));
			for (QToolButton *one : right->findChildren<QToolButton *>()) {
				if (!one->isVisibleTo(right)) continue;
				const QRect at(one->mapTo(place, QPoint()), one->size());
				QVERIFY2(place->rect().contains(at) && right->rect().contains(one->geometry()),
				         qPrintable(QStringLiteral("%1: \"%2\" at %3,%4 %5x%6, its row %7 high, the deck %8 x %9").arg(where, one->text()).arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height()).arg(right->height()).arg(place->width()).arg(place->height())));
			}
		}
		/* And the crossfader whole in the window. */
		QWidget *fader = dj.findChild<QWidget *>(QStringLiteral("snurra-crossfader"));
		if (fader) QVERIFY2(dj.rect().contains(QRect(fader->mapTo(&dj, QPoint()), fader->size())), qPrintable(QStringLiteral("%1 decks: the crossfader past the window").arg(count)));
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* Four decks in snurra's own layout on a 1600 x 900 screen, its window a
 * title bar less: the window was 1072 high, and the crossfader and the
 * music under the screen's edge (2026-12-24). Every deck's controls whole
 * there, and the crossfader in sight. */
void embed_test::four_decks_fit_a_900_high_screen_in_snurras_layout() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	const QString path = made_with_grid(dir, QStringLiteral("four.wav"), 20, 124, 4);
	QVERIFY(!path.isEmpty());
	snurra_dj dj;
	dj.set_deck_count(4);
	dj.choose_layout(QStringLiteral("snurra"));
	const QSize screen(1600, 900 - 30);
	dj.resize(screen);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	for (int i = 0; i < 4; ++i) QVERIFY(dj.load(i, media));
	QTest::qWait(300);
	/* Sized again once loaded, as a person's window manager would: what
	 * is asked is the window's least, not what it was first given. */
	dj.resize(screen);
	QTest::qWait(100);
	if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/four-decks-1600.png").arg(qEnvironmentVariable("SNURRA_SHOTS")));
	QVERIFY2(dj.minimumSizeHint().height() <= screen.height() && dj.size() == screen,
	         qPrintable(QStringLiteral("four decks ask %1 x %2 and are %3 x %4").arg(dj.minimumSizeHint().width()).arg(dj.minimumSizeHint().height()).arg(dj.width()).arg(dj.height())));
	QWidget *fader = dj.findChild<QWidget *>(QStringLiteral("snurra-crossfader"));
	QVERIFY(fader && fader->isVisible());
	QVERIFY2(dj.rect().contains(QRect(fader->mapTo(&dj, QPoint()), fader->size())), "the crossfader past the window's foot");
	for (int i = 0; i < 4; ++i) {
		QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))));
		for (QToolButton *one : place->findChildren<QToolButton *>()) {
			if (!one->isVisibleTo(&dj) || !one->isVisible()) continue;
			QVERIFY2(one->height() >= one->minimumSizeHint().height() && QRect(QPoint(), place->size()).contains(QRect(one->mapTo(place, QPoint()), one->size())),
			         qPrintable(QStringLiteral("deck %1: \"%2\" (%3) %4 x %5, asking %6 high").arg(QChar(QLatin1Char(char('A' + i)))).arg(one->text(), one->accessibleName()).arg(one->width()).arg(one->height()).arg(one->minimumSizeHint().height())));
		}
	}
	/* And the music under them, a row of it at least. */
	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser && browser->isVisible() && browser->mapTo(&dj, QPoint(0, browser->height())).y() <= dj.height());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_phones_decks_fit_and_show_a_section_at_a_time() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QTemporaryDir dir;
	for (const char *name : { "a.wav", "b.wav" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	dj.set_browser_folder(dir.path());
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 2, 5000);
	QWidget *places[2] = { dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a")), dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b")) };
	for (int deck = 0; deck < 2; ++deck) {
		QToolButton *load = places[deck]->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"));
		QVERIFY(load && load->isVisible());
		browser->choose_row(1 - deck);
		QCOMPARE(browser->chosen().size(), 1);
		load->click();
		QCOMPARE(dj.loaded(deck), snurra_shown_name(browser->shown().at(1 - deck)));
	}
	QTest::qWait(200);
	QWidget *bar = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"));
	auto named = [](QWidget *in, const QString &name) -> QWidget * {
		for (QWidget *one : in->findChildren<QWidget *>())
			if (one->accessibleName() == name) return one;
		return nullptr;
	};
	/* Each section by a control only it has. */
	QList<QPair<QString, QString>> sections{ { QStringLiteral("music"), QString() },
		                                 { QStringLiteral("cues"), QStringLiteral("Hot cue 1") },
		                                 { QStringLiteral("EQ"), QStringLiteral("Key lock") },
		                                 { QStringLiteral("FX"), QStringLiteral("Roll 1/4") },
		                                 { QStringLiteral("drums"), QStringLiteral("Drum loop") },
		                                 { QStringLiteral("pad"), QString() },
		                                 { QStringLiteral("followers"), QString() },
		                                 { QStringLiteral("master"), QString() } };
#ifndef CONFIG_SNURRA_FOLLOWERS
	/* Built without the followers, no section for them. */
	sections.removeAt(6);
	for (QToolButton *one : bar->findChildren<QToolButton *>())
		QVERIFY2(one->text() != QLatin1String("followers"),
		         qPrintable(one->text()));
#endif
	auto choose = [bar](const QString &section) {
		for (QToolButton *one : bar->findChildren<QToolButton *>())
			if (one->text() == section) {
				one->click();
				return one->isChecked();
			}
		return false;
	};
	/* And with letters 15 % larger, as Android's "large" text has them:
	 * the Fold3's cover screen asked 3 px more than it has under a font a
	 * little wider than this machine's, and more with large text
	 * (2026-12-18). */
	const QFont usual = QApplication::font();
	auto put_back = qScopeGuard([usual] { QApplication::setFont(usual); });
	const std::initializer_list<std::pair<QSize, double>> sizes{ { QSize(412, 683), 1 },    { QSize(860, 364), 1 },    { QSize(317, 790), 1 },
		                                                      { QSize(317, 790), 1.15 }, { QSize(412, 683), 1.15 }, { QSize(860, 364), 1.15 } };
	for (const auto &[size, larger] : sizes) {
		QFont font = usual;
		font.setPointSizeF(usual.pointSizeF() * larger);
		QApplication::setFont(font);
		dj.resize(size);
		const bool wide = size.width() > size.height();
		QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), wide ? QStringLiteral("phone-wide") : QStringLiteral("phone"), 1000);
		if (wide) {
			/* Turned, the section it had. */
			QVERIFY(dj.findChild<QWidget *>(QStringLiteral("snurra-master-fx"))->isVisible());
		}
		/* Every section's name readable: ten in one row at 412 were
		 * squeezed to a few letters each (the Fold3, 2026-12-15). */
		QTest::qWait(60);
		for (QToolButton *one : bar->findChildren<QToolButton *>())
			QVERIFY2(one->width() >= one->sizeHint().width(),
			         qPrintable(QStringLiteral("\"%1\" %2 wide of %3, at %4").arg(one->text()).arg(one->width()).arg(one->sizeHint().width()).arg(size.width())));
		for (const auto &section : sections) {
			QVERIFY2(choose(section.first), qPrintable(section.first));
			QTest::qWait(60);
			const QSize least = dj.minimumSizeHint();
			/* Too large: what in deck A asks it, part by part. */
			auto asking = [&dj, &places]() {
				QStringList said;
				for (QWidget *one : places[0]->findChildren<QWidget *>()) {
					if (!one->isVisible()) continue;
					const QSize wants = one->minimumSizeHint().expandedTo(one->minimumSize());
					if (wants.width() * 2 > places[0]->width() || wants.height() > 60)
						said << QStringLiteral("%1 %2 '%3' %4x%5 least %6x%7").arg(QLatin1String(one->metaObject()->className()), one->objectName(), one->accessibleName().left(20)).arg(one->width()).arg(one->height()).arg(wants.width()).arg(wants.height());
				}
				return QStringLiteral("; deck A %1x%2 least %3x%4: ").arg(places[0]->width()).arg(places[0]->height()).arg(places[0]->minimumSizeHint().width()).arg(places[0]->minimumSizeHint().height()) + said.join(QStringLiteral(", ")) + QStringLiteral(" (the view's least %1x%2)").arg(dj.minimumSizeHint().width()).arg(dj.minimumSizeHint().height());
			};
			QVERIFY2(least.width() <= size.width() && least.height() <= size.height() && dj.size() == size,
			         qPrintable(QStringLiteral("%1 asks %2 x %3 and is %4 x %5").arg(section.first).arg(least.width()).arg(least.height()).arg(dj.width()).arg(dj.height()) + QStringLiteral(", letters x%1").arg(larger) + asking()));
			QCOMPARE(browser->isVisible(), section.first == QLatin1String("music"));
			QCOMPARE(dj.findChild<QWidget *>(QStringLiteral("snurra-master-fx"))->isVisible(), section.first == QLatin1String("master"));
			/* Continuous play, beside the EQ on both decks, its word whole. */
			if (section.first == QLatin1String("EQ"))
				for (QToolButton *onward : dj.findChildren<QToolButton *>(QStringLiteral("snurra-deck-continuous")))
					if (onward->isVisible())
						QVERIFY2(onward->width() >= onward->sizeHint().width(),
						         qPrintable(QStringLiteral("\"%1\" %2 wide of %3, at %4").arg(onward->text()).arg(onward->width()).arg(onward->sizeHint().width()).arg(size.width())));
			if (qEnvironmentVariableIsSet("SNURRA_SHOTS")) dj.grab().save(QStringLiteral("%1/phone-%2-%3.png").arg(qEnvironmentVariable("SNURRA_SHOTS")).arg(size.width()).arg(section.first));
			/* The EQ's row whole in its deck: at 317, the Fold3's cover,
			 * its knobs beside the line ran 18 past a deck's 155. */
			if (section.first == QLatin1String("EQ"))
				for (QWidget *place : places)
					for (QWidget *row : place->findChildren<QWidget *>(QStringLiteral("snurra-row-eq"))) {
						if (!row->isVisible()) continue;
						QVERIFY2(row->mapTo(place, QPoint(row->width(), 0)).x() <= place->width(), qPrintable(QStringLiteral("the EQ row past its deck at %1").arg(size.width())));
						/* What the row lays out: the spectrum behind the line
						 * follows the line's place a tick later. */
						for (QWidget *part : row->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
							if (!part->isVisible() || row->layout()->indexOf(part) < 0) continue;
							/* The line grows and may be given its least; the
							 * name and the knobs, what they ask. */
							const bool grows = part->sizePolicy().horizontalPolicy() & QSizePolicy::ExpandFlag;
							const int needs = grows ? std::max(part->minimumWidth(), part->minimumSizeHint().width()) : part->sizeHint().width();
							for (QWidget *other : row->findChildren<QWidget *>(Qt::FindDirectChildrenOnly))
								if (other != part && other->isVisible() && row->layout()->indexOf(other) >= 0)
									QVERIFY2(!other->geometry().intersects(part->geometry()), qPrintable(QStringLiteral("%1 over %2 at %3").arg(part->objectName(), other->objectName()).arg(size.width())));
							QVERIFY2(row->rect().contains(part->geometry()) && part->width() >= needs,
							         qPrintable(QStringLiteral("%1 %6 %7,%8 %9x%10 at %2 of a row %3 wide, asking %4, at %5")
							                            .arg(part->metaObject()->className())
							                            .arg(part->geometry().right())
							                            .arg(row->width())
							                            .arg(needs)
							                            .arg(size.width()).arg(part->objectName()).arg(part->x()).arg(part->y()).arg(part->width()).arg(part->height())));
						}
					}
#ifdef CONFIG_SNURRA_FOLLOWERS
			/* The followers a section of their own, never a window. */
			QCOMPARE(dj.findChild<QWidget *>(QStringLiteral("snurra-follower-rack"))->isVisible(), section.first == QLatin1String("followers"));
			QVERIFY(!dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"))->isVisible());
			QVERIFY(!dj.findChild<QWidget *>(QStringLiteral("snurra-followers-toggle"))->isVisible());
#endif
			for (QWidget *place : places) {
				for (const auto &other : sections) {
					if (other.second.isEmpty()) continue;
					QWidget *one = named(place, other.second);
					QVERIFY2(one && one->isVisible() == (other.first == section.first), qPrintable(section.first + QLatin1Char('/') + other.second));
				}
				for (const char *always : { "Play or pause", "Cue: set it paused, back to it playing", "Waveform", "Level", "Tempo" }) {
					QWidget *one = named(place, QLatin1String(always));
					/* But where a section needs the room more (the layouts'
					 * `not_in`): the music's list and the followers' rack the
					 * tempo, and on its side the level too; upright, the FX
					 * the tempo. */
					const bool tempo = QByteArray(always) == "Tempo", level = QByteArray(always) == "Level";
					const bool roomy = section.first == QLatin1String("music") || section.first == QLatin1String("followers");
					if ((tempo && (roomy || (!wide && section.first == QLatin1String("FX")))) || (level && wide && roomy)) {
						QVERIFY2(one && !one->isVisible(), always);
						continue;
					}
					QVERIFY2(one && one->isVisible(), always);
					QVERIFY2(one->height() >= 34, qPrintable(QStringLiteral("%1 %2 high").arg(QLatin1String(always)).arg(one->height())));
					if (one->inherits("QToolButton")) QVERIFY2(one->width() >= 34, qPrintable(QStringLiteral("%1 %2 wide").arg(QLatin1String(always)).arg(one->width())));
					const QRect at(one->mapTo(&dj, QPoint()), one->size());
					QVERIFY2(dj.rect().contains(at), always);
				}
				/* The jumps, in every section (the holder, 2026-12-12: on a
				 * phone they "sometimes don't exist, they are important"). */
				for (const char *jump : { "snurra-back", "snurra-forward" }) {
					QToolButton *one = place->findChild<QToolButton *>(QLatin1String(jump));
					QVERIFY2(one && one->isVisible(), qPrintable(section.first + QLatin1Char('/') + QLatin1String(jump)));
					QVERIFY2(one->height() >= 34 && one->width() >= one->fontMetrics().horizontalAdvance(one->text()), jump);
					QVERIFY2(dj.rect().contains(QRect(one->mapTo(&dj, QPoint()), one->size())), jump);
				}
				/* Not twice: the tile's own play is the head's here. */
				QVERIFY(!place->findChild<QWidget *>(QStringLiteral("snurra-play"))->isVisible());
			}
		}
	}
	/* A fold's cover screen, 317 wide: the jumps there, each face whole --
	 * "4b" where "4 bars" has not the room, never cut. */
	dj.resize(317, 820);
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	QVERIFY(choose(QStringLiteral("FX")));
	/* A beat known, the step is bars: "4 bars", wider than "10 s". */
	for (QWidget *place : places)
		for (snurra_tile *tile : place->findChildren<snurra_tile *>()) tile->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	QTest::qWait(60);
	QCOMPARE(places[0]->findChild<QToolButton *>(QStringLiteral("snurra-back"))->accessibleName(), QStringLiteral("Back 4 bars"));
	/* And the position there half the deck or more, its time whole: beside
	 * the time and the loop it had a few pixels. */
	QVERIFY(choose(QStringLiteral("cues")));
	QTest::qWait(60);
	for (QWidget *place : places) {
		QWidget *position = named(place, QStringLiteral("Position"));
		QLabel *time = place->findChild<QLabel *>(QStringLiteral("snurra-time"));
		QVERIFY2(position && position->isVisible() && position->width() * 2 >= place->width(), qPrintable(QString::number(position ? position->width() : -1)));
		QVERIFY2(time && time->width() >= time->sizeHint().width(), qPrintable(time ? time->text() : QString()));
	}
	/* The effects' and drums' words whole there too, the decks' and the
	 * master's: five or ten across cut "brake" to "b...e". */
	for (const char *section : { "FX", "drums", "master" }) {
		QVERIFY(choose(QLatin1String(section)));
		QTest::qWait(100);
		QStringList cut;
		for (snurra_fx_panel *panel : dj.findChildren<snurra_fx_panel *>())
			for (QToolButton *one : panel->findChildren<QToolButton *>())
				if (one->isVisibleTo(&dj) && !one->text().isEmpty() && one->width() < one->fontMetrics().horizontalAdvance(one->text()) + 4)
					cut << QStringLiteral("%1 in %2").arg(one->text()).arg(one->width());
		QVERIFY2(cut.isEmpty(), qPrintable(QLatin1String(section) + QStringLiteral(": ") + cut.join(QStringLiteral(", "))));
	}
	QVERIFY(choose(QStringLiteral("FX")));
	QTest::qWait(60);
	for (QWidget *place : places)
		for (const char *jump : { "snurra-back", "snurra-forward" }) {
			QToolButton *one = place->findChild<QToolButton *>(QLatin1String(jump));
			QVERIFY2(one && one->isVisible(), jump);
			QVERIFY2(!one->icon().isNull() && one->width() >= one->fontMetrics().horizontalAdvance(one->text()) + one->iconSize().width(),
			         qPrintable(QStringLiteral("%1 \"%2\" in %3").arg(QLatin1String(jump), one->text()).arg(one->width())));
		}
	/* A larger screen -- a fold opened. */
	dj.resize(1200, 900);
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("snurra"), 1000);
	QTest::qWait(60);
	QVERIFY(browser->isVisible());
	QVERIFY(dj.findChild<QWidget *>(QStringLiteral("snurra-mixer"))->isVisible());
	for (const char *name : { "snurra-player-view", "snurra-master-toggle", "snurra-render" })
		QVERIFY2(dj.findChild<QWidget *>(QLatin1String(name))->isVisible(), name);
	for (QWidget *place : places) {
		QVERIFY(named(place, QStringLiteral("Hot cue 1"))->isVisible() && named(place, QStringLiteral("Key lock"))->isVisible());
		QVERIFY(named(place, QStringLiteral("Hot cue 1"))->height() < 40);
		QVERIFY(!place->findChild<QWidget *>(QStringLiteral("snurra-deck-load"))->isVisible());
	}
	/* And one chosen stays. */
	dj.choose_layout(QStringLiteral("traktor"));
	dj.resize(1100, 800);
	QTest::qWait(60);
	QCOMPARE(dj.layout_name(), QStringLiteral("traktor"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A phone is played with more than one finger: a roll held while another
 * pulls the crossfader, two drum pads at a time. Qt makes the mouse of
 * the first finger alone, so each takes its own; one finger still presses
 * as it did, once.
 */
void embed_test::two_fingers_play_two_things_at_once() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(media.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 20));
	}
	snurra_dj dj;
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	QVERIFY(dj.load(0, media));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	auto section = [&dj](const QString &name) {
		for (QToolButton *one : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>())
			if (one->text() == name) one->click();
		QTest::qWait(60);
	};
	auto named = [place](const QString &said) -> QToolButton * {
		for (QToolButton *one : place->findChildren<QToolButton *>())
			if (one->accessibleName() == said) return one;
		return nullptr;
	};
	std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice());
	section(QStringLiteral("FX"));
	QToolButton *roll = named(QStringLiteral("Roll 1/4"));
	QSlider *crossfader = dj.findChild<QSlider *>(QStringLiteral("snurra-crossfader"));
	QVERIFY(roll && roll->isVisible() && crossfader);
	snurra_deck *deck = place->findChild<snurra_tile *>()->deck();
	const QPoint on_roll = roll->rect().center(), on_fader = crossfader->rect().center();
	QTest::touchEvent(&dj, screen.get()).press(0, on_roll, roll);
	QVERIFY(roll->isDown());
	QVERIFY(deck->fx(1).on());
	QTest::touchEvent(&dj, screen.get()).stationary(0).press(1, on_fader, crossfader);
	QTest::touchEvent(&dj, screen.get()).stationary(0).move(1, on_fader + QPoint(30, 0), crossfader);
	QVERIFY2(dj.crossfader() > 0.2, qPrintable(QString::number(dj.crossfader())));
	QVERIFY(deck->fx(1).on());
	QTest::touchEvent(&dj, screen.get()).stationary(0).release(1, on_fader + QPoint(30, 0), crossfader);
	QVERIFY(deck->fx(1).on());
	QTest::touchEvent(&dj, screen.get()).release(0, on_roll, roll);
	QVERIFY(!deck->fx(1).on() && !roll->isDown());

	/* Tapped twice, the crossfader is in its middle again. */
	for (int tap = 0; tap < 2; ++tap) {
		QTest::touchEvent(&dj, screen.get()).press(0, on_fader, crossfader);
		QTest::touchEvent(&dj, screen.get()).release(0, on_fader, crossfader);
	}
	QCOMPARE(dj.crossfader(), 0.0);

	/* Two pads of the drums, into the loop together. */
	section(QStringLiteral("drums"));
	named(QStringLiteral("Drum loop"))->click();
	QToolButton *kick = named(QStringLiteral("Kick")), *hat = named(QStringLiteral("Hat"));
	QTest::touchEvent(&dj, screen.get()).press(0, kick->rect().center(), kick).press(1, hat->rect().center(), hat);
	QTest::touchEvent(&dj, screen.get()).release(0, kick->rect().center(), kick).release(1, hat->rect().center(), hat);
	QTRY_VERIFY_WITH_TIMEOUT(deck->fx(1).steps(snurra_fx::kick) != 0 && deck->fx(1).steps(snurra_fx::hat) != 0, 2000);

	/* One finger, one press: play, and it plays. */
	QToolButton *play = named(QStringLiteral("Play or pause"));
	QTest::touchEvent(&dj, screen.get()).press(0, play->rect().center(), play);
	QTest::touchEvent(&dj, screen.get()).release(0, play->rect().center(), play);
	QVERIFY(place->findChild<snurra_tile *>()->playing());
	/* A press that takes the decks back to a mouse's, its own finger's
	 * handling with them; then a phone's again. */
	{
		QObject once;
		bool taken = false;
		connect(play, &QToolButton::pressed, &once, [&dj, &taken] { taken = dj.set_layout(QStringLiteral("snurra")); });
		QTest::touchEvent(&dj, screen.get()).press(0, play->rect().center(), play);
		QTest::touchEvent(&dj, screen.get()).release(0, play->rect().center(), play);
		QTest::qWait(50);
		QVERIFY(taken && dj.layout_name() != QLatin1String("phone"));
		QVERIFY(!play->testAttribute(Qt::WA_AcceptTouchEvents));
	}
	dj.set_layout_by_screen(true);
	QTRY_COMPARE_WITH_TIMEOUT(dj.layout_name(), QStringLiteral("phone"), 1000);
	if (!place->findChild<snurra_tile *>()->playing()) play->click();
	QVERIFY(place->findChild<snurra_tile *>()->playing());
	/* Slid off before it is let go, a button is not pressed, as with a
	 * mouse. */
	QTest::touchEvent(&dj, screen.get()).press(0, play->rect().center(), play);
	QTest::touchEvent(&dj, screen.get()).move(0, QPoint(play->width() * 3, 300), play);
	QTest::touchEvent(&dj, screen.get()).release(0, QPoint(play->width() * 3, 300), play);
	QVERIFY(place->findChild<snurra_tile *>()->playing());

	/* A hot cue's menu by a finger held, and again: the menu takes the
	 * finger's letting go, which the pad then never hears of. */
	section(QStringLiteral("cues"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	tile->hot_cue(1);
	QToolButton *pad = named(QStringLiteral("Hot cue 2"));
	QVERIFY(pad && pad->isVisible() && tile->hot_cue_us(1) >= 0);
	for (int time = 0; time < 3; ++time) {
		QTest::touchEvent(&dj, screen.get()).press(0, pad->rect().center(), pad);
		QTRY_VERIFY2_WITH_TIMEOUT(tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu")), qPrintable(QString::number(time)), 2000);
		QMenu *menu = tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu"));
		QTest::touchEvent(menu, screen.get()).release(0, QPoint(-5, -5), menu);
		menu->close();
		QTRY_VERIFY_WITH_TIMEOUT(!tile->findChild<QMenu *>(QStringLiteral("snurra-hot-cue-menu")), 2000);
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A file for a drum pad is every deck's, is remembered as that and
 * nothing else, and one with no sound in it says so and leaves snurra's
 * own.
 */
void embed_test::a_drum_pad_is_given_a_file_on_every_deck() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString file = dir.filePath(QStringLiteral("stab.wav")), broken = dir.filePath(QStringLiteral("not a sound.wav"));
	for (const auto &[path, bytes] : { std::pair{ file, make_wav(4800) }, { broken, QByteArray("nothing of the kind") } }) {
		QFile out(path);
		QVERIFY(out.open(QIODevice::WriteOnly));
		out.write(bytes);
	}
	snurra_media media;
	media.path = file;
	snurra_drum_sounds &all = snurra_drum_sounds::all();
	auto clean = qScopeGuard([&all] { all.choose(snurra_fx::snare, QString()); });
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	QVERIFY(!kept.contains(QStringLiteral("drums/snare")));
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QToolButton *pads[2];
	for (int i = 0; i < 2; ++i) {
		QVERIFY(dj.load(i, media));
		for (QToolButton *one : dj.findChild<QWidget *>(i ? QStringLiteral("snurra-deck-b") : QStringLiteral("snurra-deck-a"))->findChildren<QToolButton *>()) {
			if (one->accessibleName() == QLatin1String("Snare")) pads[i] = one;
			/* Chosen from its menu, a line a pad. */
			if (one->accessibleName() != QLatin1String("Drum sounds")) continue;
			emit one->menu()->aboutToShow();
			/* And two a pad sampled from the deck (its sampler), apart. */
			QCOMPARE(one->menu()->actions().size(), snurra_fx::HITS + 2 + 2 * snurra_fx::HITS);
			QCOMPARE(one->menu()->actions().at(snurra_fx::HITS + 1)->text(), QStringLiteral("Kick: the last bar played"));
		}
	}
	all.choose(snurra_fx::snare, file);
	QTRY_VERIFY_WITH_TIMEOUT(all.sound(snurra_fx::snare), 5000);
	QCOMPARE(all.sound(snurra_fx::snare)->frames.size(), size_t(4800 * 2));
	kept.sync();
	QCOMPARE(kept.value(QStringLiteral("drums/snare")).toString(), file);
	QVERIFY(!kept.contains(QStringLiteral("drums/kick")));
	for (QToolButton *pad : pads) QVERIFY2(pad->toolTip().startsWith(QLatin1String("stab.wav")), qPrintable(pad->toolTip()));
	/* Struck, and on the deck's unit; on one already made, at once. */
	auto unit = [&dj](int i) -> snurra_fx & {
		return dj.findChild<QWidget *>(i ? QStringLiteral("snurra-deck-b") : QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()->deck()->fx(1);
	};
	for (int i = 0; i < 2; ++i) {
		emit pads[i]->pressed();
		emit pads[i]->released();
		QCOMPARE(unit(i).sample(snurra_fx::snare), all.sound(snurra_fx::snare).get());
		QVERIFY(!unit(i).sample(snurra_fx::kick));
	}
	all.choose(snurra_fx::snare, broken);
	QVERIFY(!unit(0).sample(snurra_fx::snare));
	QTRY_VERIFY_WITH_TIMEOUT(all.failed(snurra_fx::snare), 5000);
	QVERIFY(!all.sound(snurra_fx::snare) && pads[0]->toolTip().startsWith(QLatin1String("A snare")));
	all.choose(snurra_fx::snare, QString());
	kept.sync();
	QVERIFY(!kept.contains(QStringLiteral("drums/snare")) && !all.failed(snurra_fx::snare));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* What an engine playing to capture:`dir` put out, both channels, in
 * order: every period's frames. */
static std::vector<float> captured(const QString &dir) {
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
static std::vector<float> captured_as_long_as(const QString &dir, const std::vector<float> &made) {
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
static std::vector<float> frames_of(const QString &path) {
	std::vector<float> out;
	std::unique_ptr<snurra_source> source = snurra_open_source(path, 48000, 0);
	std::vector<float> block(2 * 4096);
	for (int n; source && (n = source->read(block.data(), 4096)) > 0;) out.insert(out.end(), block.begin(), block.begin() + 2 * n);
	return out;
}

/* The first frame heard, and how far `heard` from there is from `made`
 * from its own: the worst sample, and where. */
static double apart(const std::vector<float> &heard, const std::vector<float> &made, size_t &where) {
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
static std::vector<snurra_tile_state> two_with_beats(const QString &dir) {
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

/*
 * And as it stood by 2026-12-16 a render had neither: a stem taken off a
 * track was back in the file, and the followers playing along were not.
 * A track whose stems are a 220 Hz and a 660 Hz tone, the 220 off, is
 * rendered without it; and over a silent track, a bass and drums turned on
 * in the window's rack are in its file, on the track's beats, and not in
 * one rendered with them off.
 */
void embed_test::a_render_has_the_stems_off_and_the_followers_on() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	auto samples = [](const QString &path) {
		std::vector<float> all;
		std::unique_ptr<snurra_source> source = snurra_open_source(path, 48000, 0);
		std::vector<float> some(2 * 4096);
		while (source && !source->stand_in()) {
			const int n = source->read(some.data(), 4096);
			if (n <= 0) break;
			for (int i = 0; i < n; ++i) all.push_back(some[size_t(2 * i)]);
		}
		return all;
	};
#ifdef CONFIG_SNURRA_STEMS
	{
		auto tone = [](const std::vector<float> &all, double hz) {
			double c = 0, s = 0;
			const size_t from = 48000, frames = 48000;
			if (all.size() < from + frames) return -1.0;
			for (size_t i = 0; i < frames; ++i) {
				c += all[from + i] * std::cos(2 * M_PI * hz * double(i) / 48000);
				s += all[from + i] * std::sin(2 * M_PI * hz * double(i) / 48000);
			}
			return 2 * std::sqrt(c * c + s * s) / double(frames);
		};
		const QString path = dir.filePath(QStringLiteral("tones.stem.mka"));
		QProcess encode;
		encode.start(ffmpeg, { "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
		                       "aevalsrc=0.2*sin(2*PI*220*t)+0.2*sin(2*PI*660*t)|0.2*sin(2*PI*220*t)+0.2*sin(2*PI*660*t):s=48000:d=4", "-f", "lavfi", "-i",
		                       "aevalsrc=0.2*sin(2*PI*220*t)|0.2*sin(2*PI*220*t):s=48000:d=4", "-f", "lavfi", "-i", "aevalsrc=0|0:s=48000:d=4", "-f", "lavfi", "-i",
		                       "aevalsrc=0.2*sin(2*PI*660*t)|0.2*sin(2*PI*660*t):s=48000:d=4", "-map", "0", "-map", "1", "-map", "2", "-map", "3", "-map", "2",
		                       "-metadata:s:a:1", "title=drums", "-metadata:s:a:2", "title=bass", "-metadata:s:a:3", "title=other", "-metadata:s:a:4", "title=vocals",
		                       "-c:a", "flac", path });
		QVERIFY(encode.waitForFinished(60000));
		QVERIFY2(encode.exitCode() == 0, encode.readAllStandardError().constData());
		QCOMPARE(snurra_stem_names(path).size(), 4);
		snurra_tile_state state;
		state.source = path;
		state.duration_us = 4000000;
		const QString whole = dir.filePath(QStringLiteral("whole.flac")), without = dir.filePath(QStringLiteral("without.flac")),
		              none = dir.filePath(QStringLiteral("none.flac"));
		QString why;
		QVERIFY2(snurra_render_set({ state }, whole, {}, 48000, nullptr, &why), qPrintable(why));
		state.stem_levels = { 0.0f, 1.0f, 1.0f, 1.0f };
		QVERIFY2(snurra_render_set({ state }, without, {}, 48000, nullptr, &why), qPrintable(why));
		state.stem_levels = { 0.0f, 0.0f, 0.0f, 0.0f };
		QVERIFY2(snurra_render_set({ state }, none, {}, 48000, nullptr, &why), qPrintable(why));
		const double high = tone(samples(whole), 660);
		QVERIFY2(high > 0.05 && std::abs(tone(samples(whole), 220) - high) < 0.01 * high, qPrintable(QString::number(high)));
		QVERIFY2(tone(samples(without), 220) < 0.001 * high, qPrintable(QString::number(tone(samples(without), 220))));
		QVERIFY(std::abs(tone(samples(without), 660) - high) < 0.01 * high);
		QVERIFY(tone(samples(none), 660) < 0.001 * high && tone(samples(none), 660) >= 0);
	}
#endif
#ifdef CONFIG_SNURRA_FOLLOWERS
	{
		auto forget = [] {
			for (const char *group : { "followers", "bass", "drum" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
		};
		forget();
		auto clean = qScopeGuard(forget);
		/* Silent but for a step no one hears, its beats told. */
		const QString path = dir.filePath(QStringLiteral("still.wav"));
		{
			QFile file(path);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(make_wav_of(12 * 48000, [](int) { return 0; }));
		}
		snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 6000, 10, 48000 });
		snurra_node node;
		node.set_stays_open(true);
		node.show();
		snurra_tile_state state;
		state.source = path;
		state.duration_us = 12000000;
		node.add_tile(state);
		QTRY_VERIFY_WITH_TIMEOUT(node.findChild<snurra_tile *>()->beats().valid(), 10000);
		auto rendered = [&](const QString &name) {
			const QString to = dir.filePath(name);
			node.render_set(to);
			QElapsedTimer waited;
			waited.start();
			do QTest::qWait(50);
			while (node.findChild<QProgressDialog *>() && waited.elapsed() < 30000);
			return samples(to);
		};
		auto loudest = [](const std::vector<float> &all, size_t from, size_t to) {
			float most = 0;
			for (size_t i = from; i < std::min(to, all.size()); ++i) most = std::max(most, std::abs(all[i]));
			return most;
		};
		snurra_follower_rack *rack = node.followers();
		const std::vector<float> off = rendered(QStringLiteral("off.flac"));
		QVERIFY(off.size() == 12 * 48000 && loudest(off, 0, off.size()) < 1e-4f);
		rack->panel(QStringLiteral("drum"))->findChild<QDial *>(QStringLiteral("snurra-drum-follow"))->setValue(0);
		for (const char *word : { "drum", "bass" }) rack->panel(QLatin1String(word))->set_on(true);
		const std::vector<float> on = rendered(QStringLiteral("on.flac"));
		QVERIFY2(on.size() >= 12 * 48000, qPrintable(QString::number(on.size())));
		/* In every bar, and the first hit of one on the beats the track
		 * has: a kick on a beat rises within its first 20 ms. */
		int struck = 0;
		for (int bar = 0; bar < 5; ++bar) {
			const size_t at = size_t(6000 + 96000 * bar);
			QVERIFY2(loudest(on, at, at + 96000) > 0.02f, qPrintable(QStringLiteral("bar %1").arg(bar)));
			for (int beat = 0; beat < 4; ++beat) {
				const size_t here = at + size_t(24000 * beat);
				struck += loudest(on, here, here + 960) > 2 * loudest(on, here - 960, here) + 0.01f;
			}
		}
		QVERIFY2(struck >= 5, qPrintable(QString::number(struck)));
		/* And it ends: their last notes died away, not cut or endless. */
		QVERIFY2(on.size() < 23 * 48000 && loudest(on, on.size() - 480, on.size()) < 2e-3f, qPrintable(QString::number(on.size())));
	}
#endif
}

/*
 * A render is the main output (the holder, 2026-12-10: "shouldn't a
 * render sound exactly like what you play on the main output?"): a train
 * of two with beats -- so they cross on the bars, not over the plain
 * 3 s -- one under an EQ and an envelope, through a master turned down,
 * cut in the lows and with an echo on; played by a window whose output
 * is captured, and rendered by it. From the first sound to the echo's
 * last, the two are the same samples.
 */
void embed_test::a_render_is_what_the_main_output_plays() {
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	std::vector<snurra_tile_state> player = two_with_beats(dir.path());
	QCOMPARE(int(player.size()), 2);
	player[0].eq.set_part(2, -6);
	player[0].envelope << qMakePair(qint64(500000), 1.0f) << qMakePair(qint64(1500000), 0.6f);
	player[1].level = 70;
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	for (const snurra_tile_state &one : player) node.add_tile(one);
	const QList<snurra_tile *> tiles = node.findChildren<snurra_tile *>();
	QCOMPARE(tiles.size(), 2);
	for (snurra_tile *tile : tiles) QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() == 6 * 48000 && tile->beats().valid(), 10000);
	const snurra_timeline timeline = snurra_timeline_from(node.set_states(), 48000);
	QVERIFY2(timeline.overlap(0) > 0 && timeline.overlap(0) != 3 * 48000, qPrintable(QString::number(timeline.overlap(0))));

	snurra_engine *engine = node.findChild<snurra_engine *>();
	QVERIFY(engine);
	engine->set_master_level(0.8f);
	engine->set_master_eq(0, -4);
#ifdef CONFIG_SNURRA_FX
	snurra_fx_settings echo;
	echo.kind = snurra_fx::echo;
	echo.on = true;
	echo.beats = 0.75f;
	echo.amount = 0.6f;
	echo.param = 0.4f;
	engine->master_fx(0).set(echo);
	/* Its pads are a hand's: what they are set to is in no render. */
	engine->master_fx(1).set_kind(snurra_fx::crush);
#endif

	const QString path = dir.filePath(QStringLiteral("set.flac"));
	node.render_set(path);
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path) && !node.findChild<QProgressDialog *>(), 20000);
	const std::vector<float> made = frames_of(path);
	const int64_t length = timeline.end(1);
	qInfo("a set of %.3f s rendered as %.3f s, its echo's tail in it", double(length) / 48000, double(made.size() / 2) / 48000);
#ifdef CONFIG_SNURRA_FX
	QVERIFY(int64_t(made.size() / 2) > length + 24000);
#endif

	snurra_tile *first = tiles.at(0)->column() == 0 ? tiles.at(0) : tiles.at(1);
	first->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(first->playing(), 2000);
	const std::vector<float> heard = captured_as_long_as(captures.path(), made);
	size_t where = 0;
	const double worst = apart(heard, made, where);
	qInfo("the render is at worst %.3g from the main output, at %.3f s", worst, double(where) / 48000);
	QVERIFY2(worst < 2e-4, qPrintable(QStringLiteral("%1 at %2 s").arg(worst).arg(double(where) / 48000)));
}

/*
 * And from the decks (the same day): the two unfolded, the crossfader a
 * little toward A, A's gain knob up and its filter closed some way, a
 * gate on B on its beat and a reverb on the master. What the decks play
 * from the start, captured, is what their render holds.
 */
void embed_test::the_decks_render_is_what_they_play() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, dir, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] {
		qunsetenv("SNURRA_RUNTIME_DIR");
		qputenv("SNURRA_OUTPUT", "null");
	});
	const std::vector<snurra_tile_state> player = two_with_beats(dir.path());
	QCOMPARE(int(player.size()), 2);
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("as played");
	offer.deck = 0;
	for (snurra_tile_state one : player) {
		one.sampled_at_us = snurra_clock_us();
		offer.states << one;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	QTest::qWait(300);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(a && b);
	for (snurra_tile *tile : { a, b }) QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->opened() && tile->beats().valid(), 10000);
	dj.set_crossfader(-0.3);
	a->set_gain_db(3);
	a->set_filter(-0.5f);
	snurra_fx_settings gate;
	gate.kind = snurra_fx::gate;
	gate.on = true;
	gate.beats = 0.25f;
	gate.amount = 1;
	b->deck()->fx(0).set(gate);
	/* The master's by its own panel, as a hand sets it. */
	QWidget *panel = dj.findChild<QWidget *>(QStringLiteral("snurra-master-fx"));
	QVERIFY(panel);
	for (QComboBox *box : panel->findChildren<QComboBox *>())
		if (box->accessibleName() == QLatin1String("Effect")) box->setCurrentIndex(box->findData(int(snurra_fx::reverb)));
	for (QToolButton *button : panel->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Effect on")) button->click();

	const QString path = dir.filePath(QStringLiteral("decks.flac"));
	QVERIFY(dj.render_set(path));
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path) && !dj.findChild<QProgressDialog *>(), 20000);
	const std::vector<float> made = frames_of(path);
	QVERIFY(!made.empty());
	a->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(a->playing(), 2000);
	const std::vector<float> heard = captured_as_long_as(captures.path(), made);
	size_t where = 0;
	const double worst = apart(heard, made, where);
	qInfo("%.3f s of the decks: the render is at worst %.3g from the main output, at %.3f s", double(made.size() / 2) / 48000, worst,
	      double(where) / 48000);
	QVERIFY2(worst < 2e-4, qPrintable(QStringLiteral("%1 at %2 s").arg(worst).arg(double(where) / 48000)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A deck's echo is the channel's, as a mixer's: the next track loaded on
 * the deck -- a silent one here -- does not cut off what still rings of
 * the one before.
 */
void embed_test::an_echo_rings_on_as_its_deck_takes_another_track() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	snurra_media tune, silence;
	tune.path = dir.filePath(QStringLiteral("tune.wav"));
	silence.path = dir.filePath(QStringLiteral("silence.wav"));
	for (const snurra_media &one : { tune, silence }) {
		const bool sounds = one.path == tune.path;
		QFile file(one.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(6 * 48000, [sounds](int i) { return sounds ? int(12000 * std::sin(i * 0.05)) : 0; }));
	}
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.load(0, tune));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(tile);
	snurra_fx_settings echo;
	echo.kind = snurra_fx::echo;
	echo.on = true;
	echo.amount = 1;
	echo.param = 0.8f;
	tile->deck()->fx(0).set(echo);
	tile->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->frame_now() > 43200, 20000);
	const size_t before = captured(captures.path()).size();
	QVERIFY(dj.load(0, silence));
	QTRY_VERIFY_WITH_TIMEOUT(captured(captures.path()).size() > before + 2 * 48000, 20000);
	const std::vector<float> heard = captured(captures.path());
	float first = 0, later = 0;
	for (size_t i = before - 2 * 4800; i < before; ++i) first = std::max(first, std::abs(heard[i]));
	for (size_t i = before + 2 * 24000; i < before + 2 * 48000; ++i) later = std::max(later, std::abs(heard[i]));
	QVERIFY2(first > 0.3f, qPrintable(QString::number(first)));
	QVERIFY2(later > 0.1f, qPrintable(QStringLiteral("%1 of the echo half a second on").arg(later)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A crossfade by hand on the mixer's channel faders (project.md sec 3f,
 * step 5; the holder, 2026-12-10: "cut the silent tail"): two tracks
 * conducted, the second in, the first's fader pulled to nothing before
 * its end. The first ends there, the crossing that much shorter and the
 * second where it was; and the set rendered is what the decks played, to
 * what a fader sampled fifty times a second can say. Handed to a window,
 * the first plays no further than it was let.
 */
void embed_test::a_crossfade_by_hand_ends_the_track_it_faded_out() {
#ifdef CONFIG_SNURRA_DJ
	/* Three tries: on a machine with other work what is played has gaps
	 * now and then, which are no render's fault; a wrong render has them
	 * every time. */
	double worst = 1;
	for (int tried = 0; tried < 3 && worst >= 0.012; ++tried) {
		cross_by_hand(worst);
		if (QTest::currentTestFailed()) return;
	}
	QVERIFY2(worst < 0.012, qPrintable(QStringLiteral("a track %1 from what was heard").arg(worst)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::cross_by_hand(double &worst) {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, dir, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] {
		qunsetenv("SNURRA_RUNTIME_DIR");
		qputenv("SNURRA_OUTPUT", "null");
	});
	const std::vector<snurra_tile_state> player = two_with_beats(dir.path());
	QCOMPARE(int(player.size()), 2);
	const snurra_timeline before = snurra_timeline_from(player, 48000);
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("by hand");
	offer.deck = 0;
	for (snurra_tile_state one : player) {
		one.sampled_at_us = snurra_clock_us();
		offer.states << one;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	dj.set_crossfader(0);
	QTest::qWait(300);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->opened(), 10000);
	QSlider *fader = nullptr;
	for (QSlider *slider : dj.findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Deck A fader")) fader = slider;
	QVERIFY(fader && fader->isVisible());
	a->request_playing(true);
	/* The second in for 0.8 s, then the first out over some 0.8 s: well
	 * short of its own end. */
	const int64_t second_in = before.start(1);
	QTRY_VERIFY_WITH_TIMEOUT(a->frame_now() > second_in + 48000 * 8 / 10, 10000);
	/* By where the track is, so a busy machine moves it in fewer steps,
	 * not later. */
	const int64_t from_frame = a->frame_now();
	while (fader->value() > 0 && a->frame_now() < 6 * 48000 - 12000) {
		fader->setValue(int(std::lround(100 - 100 * std::min(1.0, double(a->frame_now() - from_frame) / 38400))));
		QTest::qWait(10);
	}
	const int64_t let_go = a->frame_now();
	dj.set_crossfader(0.6);   /* further to B, after: A was heard at the middle */
	worst = 1;
	if (fader->value() > 0) return;   /* this thread held up: the track all but over first */
	QTest::qWait(200);

	const QString path = dir.filePath(QStringLiteral("hand.flac"));
	QVERIFY(dj.render_set(path));
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(path) && !dj.findChild<QProgressDialog *>(), 20000);
	const std::vector<float> made = frames_of(path);
	QVERIFY(std::abs(int64_t(made.size() / 2) - before.end(1)) <= 2);   /* the second ends where it did */
	const std::vector<float> heard = captured_as_long_as(captures.path(), made);
	size_t h = 0, m = 0;
	while (h < heard.size() && std::abs(heard[h]) < 1e-5f) ++h;
	while (m < made.size() && std::abs(made[m]) < 1e-5f) ++m;
	QVERIFY(heard.size() - h + 4800 >= made.size() - m);
	/* By tenths of a second, how loud each track is: its own tone. */
	double at = 0;
	worst = 0;
	for (size_t from = 0; m + from + 9600 < made.size(); from += 9600) {
		for (const double hz : { 220.0, 311.0 }) {
			auto level = [from, hz](const std::vector<float> &v, size_t first) {
				double real = 0, imaginary = 0;
				for (size_t i = 0; i < 4800; ++i) {
					const double turn = 2 * M_PI * hz * double(i) / 48000;
					real += double(v[first + from + 2 * i]) * std::cos(turn);
					imaginary += double(v[first + from + 2 * i]) * std::sin(turn);
				}
				return std::hypot(real, imaginary) / 2400;
			};
			const double off = std::abs(level(heard, h) - level(made, m));
			if (off <= worst) continue;
			worst = off;
			at = double(from) / 96000;
		}
	}
	qInfo("let go at %.3f s; a track at worst %.4f apart, at %.1f s", double(let_go) / 48000, worst, at);
	if (worst >= 0.012) return;

	QVERIFY(dj.fold());
	QTest::qWait(300);
	snurra_tile *folded = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(folded && folded->state().player.size() == 2);
	const std::vector<snurra_tile_state> kept = folded->state().player;
	const int64_t end = snurra_us_to_frames(kept[0].end_us, 48000);
	QVERIFY2(kept[0].end_us > 0 && std::abs(end - let_go) < 48000 / 10, qPrintable(QStringLiteral("ends at %1, let go at %2").arg(end).arg(let_go)));
	QVERIFY(kept[1].hand_faded);
	const snurra_timeline after = snurra_timeline_from(kept, 48000);
	QVERIFY2(std::abs(after.start(1) - second_in) <= 2, qPrintable(QStringLiteral("%1, was %2").arg(after.start(1)).arg(second_in)));
	QCOMPARE(after.end(0), end);
	QVERIFY(after.overlap(0) < before.overlap(0));
	QVERIFY(kept[0].envelope.size() <= snurra_deck::ENVELOPE_POINTS && kept[1].envelope.size() <= snurra_deck::ENVELOPE_POINTS);

	/* In a window: as long as it was let be, stopping there, and whole
	 * again when asked. */
	qputenv("SNURRA_OUTPUT", "null");
	snurra_node node;
	node.set_stays_open(true);
	for (const snurra_tile_state &one : kept) node.add_tile(one);
	snurra_tile *first = nullptr;
	for (snurra_tile *tile : node.findChildren<snurra_tile *>())
		if (tile->column() == 0) first = tile;
	QVERIFY(first);
	QTRY_COMPARE_WITH_TIMEOUT(first->deck()->whole_length(), int64_t(6 * 48000), 5000);
	QCOMPARE(first->length_frames(), end);
	QTest::qWait(150);
	QVERIFY(std::abs(first->state().duration_us - kept[0].end_us) <= 21);
	first->deck()->seek(end - 12000);
	first->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(!first->playing(), 2000);
	QVERIFY2(std::abs(first->frame_now() - end) <= 480, qPrintable(QStringLiteral("%1, not %2").arg(first->frame_now()).arg(end)));
	node.own_end(first);
	QCOMPARE(first->length_frames(), int64_t(6 * 48000));
	QVERIFY(first->state().envelope.isEmpty());
	for (const snurra_tile_state &one : node.set_states()) QVERIFY(!one.hand_faded && one.end_us < 0);
#else
	(void)worst;
#endif
}

/*
 * A player handed to an empty window while two of its tracks cross: its
 * tiles go on along the crossing, the first falling and the second rising
 * on a quarter circle, where both played full until the first one ended.
 */
void embed_test::a_player_taken_mid_crossfade_goes_on_crossing() {
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(node.listen());
	snurra_tile_state holder;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 10000000;
		tone.column = i;
		tone.overlap_us = i ? 5000000 : -1;
		holder.player.push_back(tone);
	}
	holder.source = QStringLiteral("2 tracks");
	holder.duration_us = 15000000;
	holder.position_us = 6000000;   /* a second into the crossing */
	holder.sampled_at_us = snurra_clock_us();
	holder.playing = true;
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("crossing");
	offer.states << holder;
	{
		QLocalSocket giver;
		giver.connectToServer(node.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	}
	/* The giver gone, what was taken fades in by itself. */
	snurra_tile *tiles[2] = {};
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) tiles[tile->column()] = tile;
	QVERIFY(tiles[0] && tiles[1] && tiles[0]->playing() && tiles[1]->playing());
	QTest::qWait(1000);
	for (int sample = 0; sample < 3; ++sample) {
		const double into = std::clamp(double(tiles[1]->frame_now()) / (5.0 * 48000), 0.0, 1.0) * M_PI_2;
		const double first = double(tiles[0]->deck()->heard_gain()), second = double(tiles[1]->deck()->heard_gain());
		QVERIFY2(std::abs(first - std::cos(into)) < 0.04 && std::abs(second - std::sin(into)) < 0.04,
		         qPrintable(QStringLiteral("%1 and %2, where the crossing has %3 and %4").arg(first).arg(second).arg(std::cos(into)).arg(std::sin(into))));
		QTest::qWait(500);
	}
	/* Over, the second goes on at full and the first is done -- the
	 * controls out on the first as it ends, as a hand on it has them. */
	tiles[0]->set_controls(true);
	QVERIFY(!tiles[1]->controls());
	QTRY_VERIFY_WITH_TIMEOUT(!tiles[0]->playing(), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tiles[1]->deck()->heard_gain() - 1) < 0.001f, 1000);
	QTest::qWait(300);
	QVERIFY(tiles[1]->playing() && tiles[1]->controls());
}

/*
 * The other side of it: decks folded while two tracks cross. Each fades
 * out from where it is in the crossing -- from full, the two were heard
 * jumping up for the tenth of a second before -- so no stretch of the
 * output is louder than the crossing was, both tones at equal power.
 */
void embed_test::decks_folded_mid_crossfade_do_not_jump_up() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] {
		qunsetenv("SNURRA_RUNTIME_DIR");
		qputenv("SNURRA_OUTPUT", "null");
	});
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("fold");
	offer.deck = 0;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 10000000;
		tone.column = i;
		tone.overlap_us = i ? 5000000 : -1;
		tone.sampled_at_us = snurra_clock_us();
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	dj.set_crossfader(0);
	QTest::qWait(300);
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	/* Straight to the middle of the crossing, and play. */
	emit a->seek_requested(a, 7500000);
	a->request_playing(true);
	QTest::qWait(700);
	QVERIFY(dj.fold());
	const size_t folded = captured(captures.path()).size();
	QTRY_VERIFY_WITH_TIMEOUT(captured(captures.path()).size() > folded + 2 * 14400, 10000);
	const std::vector<float> heard = captured(captures.path());
	/* Over ten whole beats of the two, 110 Hz apart: their power, however
	 * their phases stand. */
	auto loudest = [&heard](size_t from, size_t to) {
		double most = 0;
		for (size_t at = from; at + 2 * 4364 < to; at += 2 * 480) {
			double sum = 0;
			for (size_t i = 0; i < 4364; ++i) sum += double(heard[at + 2 * i]) * heard[at + 2 * i];
			most = std::max(most, std::sqrt(sum / 4364));
		}
		return most;
	};
	const double before = loudest(folded - 2 * 19200, folded), during = loudest(folded, folded + 2 * 14400);
	qInfo("crossing %.4f, as it was folded %.4f", before, during);
	QVERIFY(before > 0.05);
	QVERIFY2(during < before * 1.08, qPrintable(QStringLiteral("%1 over %2").arg(during).arg(before)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A player unfolded onto the decks while it plays: the deck that held it
 * hands over to the decks on one frame, the same samples from either, so
 * nothing is heard twice or not at all.
 */
void embed_test::a_player_unfolded_while_it_plays_stays_as_loud() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto as_it_was = qScopeGuard([] {
		qunsetenv("SNURRA_RUNTIME_DIR");
		qputenv("SNURRA_OUTPUT", "null");
	});
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("unfold");
	offer.deck = 0;
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 20000000;
		tone.column = i;
		tone.position_us = i ? 0 : 2000000;
		tone.playing = i == 0;
		tone.sampled_at_us = snurra_clock_us();
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	dj.set_crossfader(-1);   /* all of deck A, which holds it and then its first track */
	QTest::qWait(1000);
	const size_t asked = captured(captures.path()).size();
	QElapsedTimer took;
	took.start();
	QVERIFY(dj.unfold(0));
	qInfo("unfolded in %lld ms", (long long)took.elapsed());
	QTRY_VERIFY_WITH_TIMEOUT(captured(captures.path()).size() > asked + 2 * 24000, 10000);
	const std::vector<float> heard = captured(captures.path());
	/* By a turn of the tone and a half, its peak. */
	double least = 1, most = 0;
	for (size_t at = asked - 2 * 9600; at + 2 * 218 < asked + 2 * 24000; at += 2 * 218) {
		double peak = 0;
		for (size_t i = 0; i < 218; ++i) peak = std::max(peak, std::abs(double(heard[at + 2 * i])));
		least = std::min(least, peak);
		most = std::max(most, peak);
	}
	qInfo("the tone's peak from %.4f to %.4f over the handover", least, most);
	QVERIFY2(most < least * 1.05, qPrintable(QStringLiteral("%1 to %2").arg(least).arg(most)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* The worst sample of `made` against the stretch of `sent` it is, which
 * begins on a period of the output's; 1e9 where it is none of it. */
static double off_what_was_sent(const std::vector<float> &made, const std::vector<float> &sent) {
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

/*
 * The record button (the holder, 2026-12-10: "add the record button for
 * the main output"): on the decks, a tune playing through a master turned
 * down, a roll held and drums hit while it records -- a hand's, in no
 * render. The file is the samples that went out from the press to the
 * next, to the 24 bits kept. Again at once, it is another file.
 */
void embed_test::a_recording_is_what_was_sent_out() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString into = dir.filePath(QStringLiteral("sets/recorded"));
	recording_into folder(into);
	snurra_media tune;
	tune.path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(tune.path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(20 * 48000, [](int at) { return int(9000 * std::sin(at * (0.02 + at * 1e-7))); }));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_record_button *record = dj.findChild<snurra_record_button *>();
	QVERIFY(record && record->isVisible() && !record->isChecked());
	QCOMPARE(record->text(), QStringLiteral("record"));
	const int wide = record->width();
	QVERIFY(dj.load(0, tune));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	tile->set_playing(true);
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-master-toggle"));
	QVERIFY(toggle);
	toggle->click();
	dj.findChild<snurra_mixer *>(QStringLiteral("snurra-mixer"))->master().level->setValue(60);
	QTRY_VERIFY_WITH_TIMEOUT(tile->frame_now() > 9600, 5000);

	record->click();
	QVERIFY(record->isChecked());
	QTest::qWait(400);
	snurra_fx &pads = tile->deck()->fx(1);
	pads.set_kind(snurra_fx::roll);
	pads.set_beats(0.25f);
	pads.set_amount(1);
	pads.set_on(true);
	pads.hit(snurra_fx::kick);
	QTest::qWait(500);
	pads.set_on(false);
	QTest::qWait(400);
	QCOMPARE(record->text(), QStringLiteral("0:01"));
	QCOMPARE(record->width(), wide);
	record->click();
	QVERIFY(!record->isChecked());
	QCOMPARE(record->text(), QStringLiteral("record"));
	const QStringList one = QDir(into).entryList({ QStringLiteral("*.flac") });
	QCOMPARE(one.size(), 1);
	const std::vector<float> made = frames_of(QDir(into).filePath(one.first()));
	QVERIFY2(made.size() > 2 * 48000, qPrintable(QString::number(made.size() / 2)));
	/* What was sent is captured along the clock, its last part a moment
	 * after the recording has stopped: read at once on a loaded machine (the
	 * NAS, twice), it was shorter than the recording's end, which then fitted
	 * nowhere in it. It is given a while to catch up. */
	double worst = 1e9;
	size_t sent_frames = 0;
	QTRY_VERIFY2_WITH_TIMEOUT((worst = off_what_was_sent(made, [&] {
		                          const std::vector<float> sent = captured(captures.path());
		                          sent_frames = sent.size() / 2;
		                          return sent;
	                          }())) <= 1.0 / 8388608,
	                          qPrintable(QStringLiteral("at worst %1 from what was sent; %2 frames recorded, %3 captured").arg(worst).arg(made.size() / 2).arg(sent_frames)),
	                          5000);
	qInfo("%.3f s recorded, at worst %.3g from what was sent", double(made.size() / 2) / 48000, worst);
	float loudest = 0;
	for (float v : made) loudest = std::max(loudest, std::abs(v));
	QVERIFY(loudest > 0.1f);

	/* Two more within a second: files of their own. */
	for (int i = 0; i < 2; ++i) {
		record->click();
		QTest::qWait(100);
		record->click();
	}
	const QStringList all = QDir(into).entryList({ QStringLiteral("*.flac") });
	QCOMPARE(all.size(), 3);
	QCOMPARE(frames_of(QDir(into).filePath(one.first())).size(), made.size());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * What can go wrong with it: a folder that is not there is said at the
 * start; a disk with no room ends it, and says so; sound faster than it
 * can be written is counted as lost, the rest all there; and a file cut
 * off in the middle -- as the program killed would leave it -- plays to
 * where it was cut.
 */
void embed_test::a_recording_survives_what_cuts_it_off() {
	QTemporaryDir dir;
	snurra_recording recording(48000);
	QVERIFY(!recording.start(dir.filePath(QStringLiteral("none/there.flac"))));
	QVERIFY(!recording.going() && !recording.error().isEmpty());

	std::vector<float> noise(2 * 480);
	uint32_t seed = 1;
	auto next = [&noise, &seed] {
		for (float &v : noise) {
			seed = seed * 1664525 + 1013904223;
			v = float(int32_t(seed)) / 2147483648.0f * 0.5f;
		}
	};
	if (QFileInfo::exists(QStringLiteral("/dev/full"))) {
		QVERIFY2(recording.start(QStringLiteral("/dev/full")) || !recording.error().isEmpty(), "neither begun nor said");
		for (int i = 0; i < 100 && recording.going(); ++i) {
			next();
			recording.put(noise.data(), 480);
		}
		if (recording.going()) {
			QTRY_VERIFY_WITH_TIMEOUT(recording.failed(), 5000);
			QVERIFY(!recording.stop());
		}
		QVERIFY(!recording.error().isEmpty());
		qInfo("no room: %s", qPrintable(recording.error()));
	}

	const QString path = dir.filePath(QStringLiteral("long.flac"));
	QVERIFY(recording.start(path));
	QVERIFY(recording.error().isEmpty() && !recording.failed());
	for (int i = 0; i < 6000; ++i) {
		next();
		recording.put(noise.data(), 480);
	}
	QTest::qWait(1500);
	/* As it is on the disk now, its writer still going. */
	const QString cut = dir.filePath(QStringLiteral("cut.flac"));
	QVERIFY(QFile::copy(path, cut));
	QVERIFY(recording.stop());
	const int64_t whole = int64_t(frames_of(path).size() / 2), until = int64_t(frames_of(cut).size() / 2);
	qInfo("%lld frames put, %lld lost, %lld in the file, %lld where it was cut", 6000LL * 480, qlonglong(recording.lost()), qlonglong(whole), qlonglong(until));
	QCOMPARE(recording.frames() + recording.lost(), int64_t(6000) * 480);
	QVERIFY(recording.lost() > 0);
	QCOMPARE(whole, recording.frames());
	QVERIFY(whole >= 10 * 48000);
	QVERIFY2(until > whole - 3 * 4608 && until <= whole, qPrintable(QString::number(until)));
}

/* A player window has it on its bar, and one left recording as the window
 * closes is a whole file. */
void embed_test::a_windows_record_button_records_it() {
	QTemporaryDir dir;
	recording_into folder(dir.path());
	{
		snurra_node node;
		node.set_stays_open(true);
		node.show();
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:440");
		tone.duration_us = 60000000;
		tone.playing = true;
		tone.sampled_at_us = snurra_clock_us();
		node.add_tile(tone);
		snurra_record_button *record = node.findChild<snurra_record_button *>();
		QVERIFY(record && record->isVisible());
		record->click();
		QTest::qWait(700);
		QVERIFY(record->isChecked());
	}
	const QStringList made = QDir(dir.path()).entryList({ QStringLiteral("*.flac") });
	QCOMPARE(made.size(), 1);
	std::unique_ptr<snurra_source> file = snurra_open_source(dir.filePath(made.first()), 48000, 0);
	QVERIFY2(file && file->length() > 24000, "no length in its header: not finished");
	const std::vector<float> sound = frames_of(dir.filePath(made.first()));
	QCOMPARE(int64_t(sound.size() / 2), file->length());
	float loudest = 0;
	for (float v : sound) loudest = std::max(loudest, std::abs(v));
	QVERIFY(loudest > 0.1f);
}

/*
 * Marks (marks.h; the holder, 2026-12-07: "mark played tracks in the
 * browser -- small mark, we may need other types of marks too"). The
 * store: a kind set, read back, cleared; a name that is neither a file
 * nor lasting is not marked; "played" counts for twelve hours. Then on
 * the decks: two 3 s WAVs, A heard and B playing with its fader down;
 * once A has been heard for half its length it is marked played, and its
 * row in the browser beside them shows the mark -- a sign before the
 * name, "Played at" in its tooltip -- while B's shows none.
 */
void embed_test::a_track_heard_is_marked_played_in_the_browser() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString a = dir.filePath(QStringLiteral("heard.wav"));
	const QString b = dir.filePath(QStringLiteral("down.wav"));
	for (const QString &path : { a, b }) {
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(3 * 48000, [](int i) { return (i / 60) % 2 ? 8000 : -8000; }));
	}
	snurra_set_mark(a, QStringLiteral("other"), QStringLiteral("x"));
	QCOMPARE(snurra_marks_of(a).value(QStringLiteral("other")), QStringLiteral("x"));
	snurra_clear_mark(a, QStringLiteral("other"));
	QVERIFY(snurra_marks_of(a).isEmpty());
	snurra_set_mark(QStringLiteral("tone:440"), QStringLiteral("played"), QStringLiteral("now"));
	QVERIFY(snurra_marks_of(QStringLiteral("tone:440")).isEmpty());
	const QDateTime now = QDateTime::currentDateTimeUtc();
	QVERIFY(snurra_played_lately(now.addSecs(-11 * 3600), now));
	QVERIFY(!snurra_played_lately(now.addSecs(-13 * 3600), now));
	QVERIFY(!snurra_played_lately(QDateTime(), now));

	snurra_dj dj;
	dj.resize(1200, 900);
	dj.set_browser_folder(dir.path());
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 2, 5000);
	snurra_media media;
	media.path = a;
	QVERIFY(dj.load(0, media));
	media.path = b;
	QVERIFY(dj.load(1, media));
	snurra_tile *heard = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *down = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(heard && down);
	down->set_level(0);
	heard->set_playing(true);
	down->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(snurra_played_lately(snurra_played_at(a)), 5000);
	QTest::qWait(1000);
	QVERIFY(!snurra_played_at(b).isValid());
	/* And into the night's history crate, B not. A set past midnight is
	 * still the evening's. */
	const QString history = snurra_library::crate_file(snurra_library::history_crate(QDateTime::currentDateTime()));
	QCOMPARE(snurra_playlist(history).filter(QStringLiteral("heard.wav")).size(), 1);
	QVERIFY(snurra_playlist(history).filter(QStringLiteral("down.wav")).isEmpty());
	QCOMPARE(snurra_library::history_crate(QDateTime(QDate(2026, 12, 13), QTime(2, 30))), QStringLiteral("History 2026-12-12"));
	QCOMPARE(snurra_library::history_crate(QDateTime(QDate(2026, 12, 12), QTime(20, 0))), QStringLiteral("History 2026-12-12"));
	QFile::remove(history);
	QAbstractItemModel *model = browser->findChild<QTreeView *>()->model();
	auto row_of = [&](const QString &name) {
		for (int row = 0; row < model->rowCount(); ++row)
			if (model->index(row, 0).data().toString() == name) return row;
		return -1;
	};
	/* The marks said by kind (UserRole + 4, library.cpp's), the sign a
	 * check where played and a blank of its size where not. */
	const int marks_role = Qt::UserRole + 4;
	QTRY_COMPARE_WITH_TIMEOUT(model->index(row_of(QStringLiteral("heard")), 0).data(marks_role).toString(), QStringLiteral("played"), 5000);
	QVERIFY(model->index(row_of(QStringLiteral("heard")), 0).data(Qt::ToolTipRole).toString().contains(QLatin1String("Played at")));
	QVERIFY(model->index(row_of(QStringLiteral("down")), 0).data(marks_role).toString().isEmpty());
	const QPixmap check = model->index(row_of(QStringLiteral("heard")), 0).data(Qt::DecorationRole).value<QPixmap>();
	const QPixmap blank = model->index(row_of(QStringLiteral("down")), 0).data(Qt::DecorationRole).value<QPixmap>();
	QVERIFY(!check.isNull() && check.size() == blank.size());
	QVERIFY(check.toImage() != blank.toImage());

	/* By hand, from the right-click on the chosen tunes: "Played" on for
	 * the one with its fader down, then off again for the one heard. */
	QTreeView *view = browser->findChild<QTreeView *>();
	auto right_click = [&](const QString &name) {
		view->selectionModel()->select(model->index(row_of(name), 0),
		                               QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		QTimer::singleShot(100, [] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			if (QAction *played = menu->findChild<QAction *>(QStringLiteral("snurra-mark-played"))) played->trigger();
			menu->close();
		});
		emit view->customContextMenuRequested(view->visualRect(model->index(row_of(name), 0)).center());
	};
	right_click(QStringLiteral("down"));
	QCOMPARE(model->index(row_of(QStringLiteral("down")), 0).data(marks_role).toString(), QStringLiteral("played"));
	right_click(QStringLiteral("heard"));
	QVERIFY(model->index(row_of(QStringLiteral("heard")), 0).data(marks_role).toString().isEmpty());
	QVERIFY(!snurra_played_at(a).isValid());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The deck view's layouts (layout.h; the holder, 2026-12-08: "at least
 * one of the layouts to look like traktor ... maybe the qt designer could
 * be used to create custom layouts?"). Every built-in places each of the
 * six slots once; a file that is not XML, or names a slot twice, is
 * refused, the view as it was. Switched to Traktor's, the waveforms, the
 * decks and the browser are in one splitter, the buttons above it, the
 * same widgets as before -- a deck loaded stays loaded -- and the choice
 * is kept for the next deck view; a layout of the person's own, here one
 * without the waveforms, hides them; Default writes nothing.
 */
void embed_test::the_decks_take_a_layout_from_a_designer_file() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/layout")); });
	QHash<QString, QWidget *> named;
	QWidget scratch;
	for (const char *name : { "set", "waves", "decks", "buttons", "crossfader", "browser", "mixer", "folders", "lyrics" }) named.insert(QLatin1String(name), new QWidget(&scratch));
	for (const QString &builtin : snurra_dj::builtin_layouts()) {
		QString why;
		QStringList placed = snurra_layout::placed(snurra_dj::layout_file(builtin), named, &why);
		placed.sort();
		QStringList expected = builtin == QLatin1String("compact") ? QStringList{ "browser", "buttons", "crossfader", "decks", "set" }
		                             : builtin == QLatin1String("side")
		                                     ? QStringList{ "browser", "buttons", "crossfader", "decks", "mixer", "set", "waves" }
		                             : builtin == QLatin1String("phone-wide") ? QStringList{ "browser", "buttons", "crossfader", "decks" }
		                             : builtin == QLatin1String("phone")
		                                     ? QStringList{ "browser", "buttons", "crossfader", "decks", "waves" }
		                             : builtin == QLatin1String("traktor")
		                                     ? QStringList{ "browser", "buttons", "crossfader", "decks", "folders", "set", "waves" }
		                                     : QStringList{ "browser", "buttons", "crossfader", "decks", "set", "waves" };
		expected << QStringLiteral("lyrics");   /* the line sung, over every one's decks */
		expected.sort();
		QVERIFY2(placed == expected, qPrintable(builtin + QStringLiteral(": ") + placed.join(QLatin1Char(',')) + QLatin1Char(' ') + why));
	}
	/* And inside each one's decks, one deck: all its parts. */
	QHash<QString, QWidget *> parts;
	const QStringList every{ "bpm", "key", "tempo", "tile", "time", "title", "tools", "transport" };
	for (const QString &name : every) parts.insert(name, new QWidget(&scratch));
	for (const QString &row : snurra_tile::row_names()) parts.insert(row, new QWidget(&scratch));
	for (const QString &builtin : snurra_dj::builtin_layouts()) {
		QString why;
		QStringList placed = snurra_layout::placed(snurra_dj::layout_file(builtin), parts, &why, QStringLiteral("decks"));
		placed.sort();
		/* The tile's rows apart only in Traktor's: in the others, in the
		 * tile. */
		QStringList expected = every;
		if (builtin == QLatin1String("traktor"))
			expected << QStringLiteral("pads") << QStringLiteral("jump") << QStringLiteral("position") << QStringLiteral("waveform")
			         << QStringLiteral("bar");
		if (builtin == QLatin1String("compact")) expected << QStringLiteral("bar");
		/* A phone's has every row a place of its own, its tempo the
		 * tile's, and nothing left for the tile itself. */
		if (builtin.startsWith(QLatin1String("phone"))) {
			expected = QStringList{ "bpm", "key", "time", "title", "tools", "transport" };
			for (const QString &row : snurra_tile::row_names())
				if (row != QLatin1String("bar")) expected << row;
		}
		expected.sort();
		QVERIFY2(placed == expected, qPrintable(builtin + QStringLiteral(": ") + placed.join(QLatin1Char(',')) + QLatin1Char(' ') + why));
	}
	QString why;
	QVERIFY(snurra_layout::placed("<ui><widget", named, &why).isEmpty());
	QVERIFY2(why.contains(QLatin1String("not a .ui file")), qPrintable(why));
	const QByteArray twice = "<ui version=\"4.0\"><widget class=\"QWidget\" name=\"top\"><layout class=\"QVBoxLayout\">"
	                         "<item><widget class=\"QWidget\" name=\"waves\"/></item><item><widget class=\"QWidget\" name=\"waves\"/></item>"
	                         "</layout></widget></ui>";
	QVERIFY(snurra_layout::placed(twice, named, &why).isEmpty());
	QVERIFY2(why.contains(QLatin1String("placed twice")), qPrintable(why));

	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("deck.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	{
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QCOMPARE(dj.layout_name(), QStringLiteral("snurra"));
		snurra_media media;
		media.path = path;
		QVERIFY(dj.load(0, media));
		snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves"));
		snurra_library *browser = dj.findChild<snurra_library *>();
		QWidget *decks = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-decks"));
		QWidget *buttons = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-buttons"));
		QVERIFY(waves && browser && decks && buttons);
		QVERIFY(!qobject_cast<QSplitter *>(waves->parentWidget()));

		/* A broken file: refused, the view as it was. */
		const QString broken = dir.filePath(QStringLiteral("broken.ui"));
		{
			QFile file(broken);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write("<ui><widget");
		}
		QVERIFY(!dj.set_layout(broken, &why));
		QCOMPARE(dj.layout_name(), QStringLiteral("snurra"));
		QVERIFY(waves->isVisible());

		dj.choose_layout(QStringLiteral("traktor"));
		QCOMPARE(dj.layout_name(), QStringLiteral("traktor"));
		QSplitter *parts = qobject_cast<QSplitter *>(waves->parentWidget());
		QVERIFY(parts);
		QCOMPARE(parts->orientation(), Qt::Vertical);
		/* The browser with its folders, in a splitter of their own in it. */
		QSplitter *browsing = qobject_cast<QSplitter *>(browser->parentWidget());
		QVERIFY(browsing && browsing->orientation() == Qt::Horizontal);
		QCOMPARE(qobject_cast<QSplitter *>(browsing->parentWidget()), parts);
		QVERIFY(parts->isAncestorOf(decks));
		QVERIFY(!parts->isAncestorOf(buttons));
		QVERIFY(waves->isVisible() && browser->isVisible() && decks->isVisible() && buttons->isVisible());
		QVERIFY(buttons->mapTo(&dj, QPoint(0, 0)).y() < waves->mapTo(&dj, QPoint(0, 0)).y());
		QCOMPARE(dj.loaded(0), QStringLiteral("deck"));
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/layout")).toString(),
		         QStringLiteral("traktor"));

		/* Traktor's folder tree beside the browser: shown there only,
		 * and a folder pressed is the browser's folder. */
		QTreeView *folders = dj.findChild<QTreeView *>(QStringLiteral("snurra-folders"));
		QVERIFY(folders);
		QTRY_VERIFY(folders->isVisible());
		QTRY_VERIFY(folders->mapTo(&dj, QPoint(0, 0)).x() < browser->mapTo(&dj, QPoint(0, 0)).x());
		QCOMPARE(folders->mapTo(&dj, QPoint(0, 0)).y(), browser->mapTo(&dj, QPoint(0, 0)).y());
		const QString was = browser->folder();
		QFileSystemModel *files = qobject_cast<QFileSystemModel *>(folders->model());
		QVERIFY(files);
		QTRY_VERIFY(files->index(dir.path()).isValid());
		QTRY_COMPARE(files->filePath(folders->currentIndex()), was);
		/* Opened to it, in sight, not only chosen behind closed folders. */
		QTRY_VERIFY(folders->viewport()->rect().intersects(folders->visualRect(folders->currentIndex())));
		folders->scrollTo(files->index(dir.path()));
		QTRY_VERIFY(folders->visualRect(files->index(dir.path())).isValid());
		QTest::mouseClick(folders->viewport(), Qt::LeftButton, {}, folders->visualRect(files->index(dir.path())).center());
		QCOMPARE(browser->folder(), QDir(dir.path()).absolutePath());
		browser->set_folder(was);
		QTRY_COMPARE(files->filePath(folders->currentIndex()), was);
		/* The mixer apart (the "mixer" slot, 2026-12-08): out of the
		 * decks' grid, the decks closed up side by side; back between them
		 * in a layout that does not place it. */
		QWidget *mixer = dj.findChild<QWidget *>(QStringLiteral("snurra-mixer"));
		QVERIFY(mixer);
		QWidget *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
		auto column_of = [decks](QWidget *w) {
			QGridLayout *grid = qobject_cast<QGridLayout *>(decks->layout());
			const int at = grid ? grid->indexOf(w) : -1;
			if (at < 0) return -1;
			int row = 0, column = 0, rows = 0, columns = 0;
			grid->getItemPosition(at, &row, &column, &rows, &columns);
			return column;
		};
		QCOMPARE(column_of(mixer), 1);
		QCOMPARE(column_of(b), 2);
		dj.choose_layout(QStringLiteral("side"));
		QCOMPARE(column_of(mixer), -1);
		QVERIFY(!decks->isAncestorOf(mixer));
		QCOMPARE(column_of(b), 1);
		QVERIFY(mixer->isVisible());
		QVERIFY(mixer->mapTo(&dj, QPoint(0, 0)).x() > b->mapTo(&dj, QPoint(0, 0)).x());
		dj.choose_layout(QStringLiteral("traktor"));
		QCOMPARE(column_of(mixer), 1);
		QCOMPARE(column_of(b), 2);
		QVERIFY(mixer->isVisible());

		/* The person's own, saved from the built-in and edited: without
		 * the waveforms, which are hidden, not gone. */
		QByteArray own = snurra_dj::layout_file(QStringLiteral("snurra"));
		own.replace("<item>\n    <widget class=\"QWidget\" name=\"waves\" native=\"true\"/>\n   </item>\n", "");
		QVERIFY(!own.contains("name=\"waves\""));
		const QString mine = dir.filePath(QStringLiteral("mine.ui"));
		{
			QFile file(mine);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(own);
		}
		dj.choose_layout(mine);
		QCOMPARE(dj.layout_name(), mine);
		QVERIFY(!waves->isVisible());
		QVERIFY(dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves")) == waves);
		QVERIFY(decks->isVisible() && browser->isVisible());
		/* Left out by the last layout is not hidden by choice: placed
		 * again, shown again (compact then snurra's kept them hidden). */
		dj.choose_layout(QStringLiteral("compact"));
		dj.choose_layout(QStringLiteral("snurra"));
		QVERIFY(waves->isVisible());
		QVERIFY(!folders->isVisible());

		/* A deck's own parts (the holder, 2026-12-08): laid out as the
		 * layout's "decks" holds one deck. snurra's: the transport in the
		 * head, above the tile; Traktor's: under it; compact's: the head
		 * one line. */
		QWidget *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		auto part = [a](const char *name) { return a->findChild<QWidget *>(QStringLiteral("snurra-deck-") + QLatin1String(name)); };
		QWidget *transport = part("transport");
		QWidget *tile_part = part("tile");
		QWidget *title = part("title");
		QWidget *tools = part("tools");
		QWidget *fader = a->findChild<QWidget *>(QStringLiteral("snurra-deck-tempo"));
		QVERIFY(transport && tile_part && title && tools && fader);
		QVERIFY(tile_part->isAncestorOf(a->findChild<snurra_tile *>()));
		auto top = [&dj](QWidget *w) { return w->mapTo(&dj, QPoint(0, 0)).y(); };
		QTRY_VERIFY(transport->isVisible() && tile_part->isVisible());
		QTRY_VERIFY2(top(transport) < top(tile_part), qPrintable(QStringLiteral("%1 %2").arg(top(transport)).arg(top(tile_part))));
		/* The hot cue pads: in the tile in snurra's; in Traktor's, lent
		 * to the deck's "pads" part, under the tile and over the
		 * transport, and given back to the tile in snurra's again. */
		snurra_tile *held = a->findChild<snurra_tile *>();
		QWidget *pads_part = part("pads");
		QWidget *hot = a->findChild<QWidget *>(QStringLiteral("snurra-hot-cues"));
		QVERIFY(held && pads_part && hot);
		QVERIFY(held->isAncestorOf(hot));
		dj.choose_layout(QStringLiteral("traktor"));
		QVERIFY(!held->isAncestorOf(hot));
		QVERIFY(pads_part->isAncestorOf(hot));
		/* And its other rows Traktor's places: the jumps at the foot, the
		 * loop under the tile; the EQ, which it does not, in the tile. */
		QWidget *jumps = a->findChild<QWidget *>(QStringLiteral("snurra-back"));
		QWidget *loop = a->findChild<QWidget *>(QStringLiteral("snurra-loop"));
#ifdef CONFIG_SNURRA_EQ_LINE
		QWidget *eq = a->findChild<QWidget *>(QStringLiteral("snurra-eq"));
#else
		QWidget *eq = a->findChild<QWidget *>(QStringLiteral("snurra-eq-knobs"));   /* knobs only */
#endif
		QVERIFY(jumps && loop && eq);
		QVERIFY(part("jump")->isAncestorOf(jumps) && part("position")->isAncestorOf(loop) && held->isAncestorOf(eq));
		QTRY_VERIFY(jumps->isVisible() && loop->isVisible());
		QTRY_VERIFY(top(loop) >= top(tile_part) + tile_part->height() - 1 && top(loop) < top(hot));
		QTRY_COMPARE(top(jumps) + jumps->height() / 2 > top(transport), true);
		QTRY_VERIFY(hot->isVisible());
		QTRY_VERIFY(top(hot) > top(tile_part) + tile_part->height() - 1 && top(hot) < top(transport));
		/* Its waveform over the tile, under the deck's title; its own bar
		 * -- the name it is dragged by, and close -- at the foot. */
		auto waveform_of = [](QWidget *in) -> QWidget * {
			for (QWidget *one : in->findChildren<QWidget *>())
				if (one->accessibleName() == QLatin1String("Waveform")) return one;
			return nullptr;
		};
		QWidget *wave = waveform_of(a);
		QWidget *handle = a->findChild<QWidget *>(QStringLiteral("snurra-handle"));
		QVERIFY(wave && handle);
		QVERIFY(part("waveform")->isAncestorOf(wave) && part("bar")->isAncestorOf(handle));
		QVERIFY(!held->isAncestorOf(wave) && !held->isAncestorOf(handle));
		QTRY_VERIFY(wave->isVisible() && handle->isVisible());
		QTRY_VERIFY(top(wave) > top(title) && top(wave) < top(tile_part));
		QTRY_COMPARE(top(handle) + handle->height() / 2 > top(transport), true);
		/* Loaded again there: the old tile's pads go with it, the new
		 * one's take their place. */
		QVERIFY(dj.load(0, media));
		QTRY_COMPARE(a->findChildren<QWidget *>(QStringLiteral("snurra-hot-cues")).size(), 1);
		held = a->findChild<snurra_tile *>();
		hot = a->findChild<QWidget *>(QStringLiteral("snurra-hot-cues"));
		QVERIFY(pads_part->isAncestorOf(hot) && held);
		dj.choose_layout(QStringLiteral("snurra"));
		QVERIFY(held->isAncestorOf(hot));
		QTRY_VERIFY(hot->isVisible());
		/* Given back in their order: the jumps over the position, the
		 * position over the pads. */
		jumps = a->findChild<QWidget *>(QStringLiteral("snurra-back"));
		loop = a->findChild<QWidget *>(QStringLiteral("snurra-loop"));
		QVERIFY(held->isAncestorOf(jumps) && held->isAncestorOf(loop));
		QTRY_VERIFY(top(jumps) < top(loop) && top(loop) < top(hot));
		/* The bar over the waveform, the waveform over the controls. */
		wave = waveform_of(held);
		handle = held->findChild<QWidget *>(QStringLiteral("snurra-handle"));
		QVERIFY(wave && handle);
		QTRY_VERIFY(handle->isVisible() && wave->isVisible());
		QTRY_VERIFY(top(handle) < top(wave) && top(wave) < top(jumps));
		dj.choose_layout(QStringLiteral("traktor"));
		QTRY_VERIFY(transport->isVisible());
		QTRY_VERIFY2(top(transport) > top(tile_part), qPrintable(QStringLiteral("%1 %2").arg(top(transport)).arg(top(tile_part))));
		dj.choose_layout(QStringLiteral("compact"));
		QTRY_VERIFY(transport->isVisible());
		QTRY_VERIFY2(top(transport) + transport->height() / 2 > top(title) && top(transport) + transport->height() / 2 < top(title) + title->height(),
		             qPrintable(QStringLiteral("transport %1+%2, title %3+%4").arg(top(transport)).arg(transport->height()).arg(top(title)).arg(title->height())));
		/* The person's deck without its tools or its tempo fader: hidden,
		 * and the fader stays so with the mixer shown; a deck added later
		 * is laid out the same. */
		QByteArray bare = snurra_dj::layout_file(QStringLiteral("snurra"));
		for (const char *name : { "tools", "tempo" }) {
			const QByteArray line = QByteArray("<widget class=\"QWidget\" name=\"") + name + "\" native=\"true\"/>";
			QVERIFY(bare.contains(line));
			bare.replace(line, "<spacer/>");
		}
		const QString lean = dir.filePath(QStringLiteral("lean.ui"));
		{
			QFile file(lean);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(bare);
		}
		dj.choose_layout(lean);
		QCOMPARE(dj.layout_name(), lean);
		QVERIFY(!tools->isVisible() && !fader->isVisible());
		QVERIFY(transport->isVisible() && tile_part->isVisible());
		dj.set_deck_count(4);
		QWidget *d = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-d"));
		QVERIFY(d);
		QTRY_VERIFY(d->findChild<QWidget *>(QStringLiteral("snurra-deck-transport"))->isVisible());
		QVERIFY(!d->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->isVisible());
		/* Back to snurra's: all of it again, the fader beside the mixer. */
		dj.choose_layout(QStringLiteral("snurra"));
		QVERIFY(tools->isVisible());
		QCOMPARE(fader->isVisible(), mixer->isVisible());
		dj.set_deck_count(2);
		/* A file whose decks hold nothing: snurra's deck. */
		dj.choose_layout(QStringLiteral("compact"));
		const QString plain = dir.filePath(QStringLiteral("plain.ui"));
		{
			QFile file(plain);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write("<ui version=\"4.0\"><widget class=\"QWidget\" name=\"top\"><layout class=\"QVBoxLayout\">"
			           "<item><widget class=\"QWidget\" name=\"decks\"/></item></layout></widget></ui>");
		}
		dj.choose_layout(plain);
		QCOMPARE(dj.layout_name(), plain);
		QTRY_VERIFY(transport->isVisible() && tools->isVisible());
		QTRY_VERIFY(top(transport) < top(tile_part));
		dj.choose_layout(mine);
	}
	/* Opened in Traktor's at 1400 wide, the browser shows its folder:
	 * narrow while the view first laid itself out, it had kept the
	 * narrow columns, fitted at the browser's resize before its list
	 * followed (2026-12-08). */
	{
		const QString kept = QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/layout")).toString();
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/layout"), QStringLiteral("traktor"));
		snurra_dj wide;
		wide.resize(1400, 900);
		wide.show();
		QVERIFY(QTest::qWaitForWindowExposed(&wide));
		QTreeView *list = wide.findChild<snurra_library *>()->findChild<QTreeView *>();
		QTRY_VERIFY2(!list->header()->isSectionHidden(4), qPrintable(QString::number(list->viewport()->width())));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("decks/layout"), kept);
	}
	/* Kept: the next deck view opens in it. */
	{
		snurra_dj again;
		QVERIFY(again.layout_name().endsWith(QLatin1String("mine.ui")));
		again.choose_layout(QString());
		QCOMPARE(again.layout_name(), QStringLiteral("snurra"));
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/layout")));
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The waveforms' layout (the holder, 2026-11-24: "waveforms horizontally
 * side by side or on top of each other or vertical"): stacked by default;
 * vertical chosen, the lanes need a reading's height and the choice is
 * kept, so the next deck view opens so; Default chosen again writes
 * nothing -- it follows the build's (a config file records choices).
 */
void embed_test::the_waveforms_layout_is_kept_as_chosen() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.remove(QStringLiteral("decks/waveforms"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("decks/waveforms")); });
	snurra_deck_waves waves;
	waves.set_deck_count(4);
	QCOMPARE(waves.layout(), snurra_deck_waves::stacked);
	QCOMPARE(waves.minimumHeight(), 4 * 26);   /* four lanes 26 each, that four decks fit 900 px */
	waves.choose_layout(QStringLiteral("vertical"));
	QCOMPARE(waves.layout(), snurra_deck_waves::vertical);
	QCOMPARE(waves.minimumHeight(), 240);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("decks/waveforms")).toString(), QStringLiteral("vertical"));
	{
		snurra_deck_waves again;
		QCOMPARE(again.layout(), snurra_deck_waves::vertical);
	}
	/* Running up (2026-11-25, "like other players especially if its used
	 * on a long screen"): kept, and a point's place along its lane
	 * measured from the bottom. */
	waves.choose_layout(QStringLiteral("vertical up"));
	QCOMPARE(waves.layout(), snurra_deck_waves::vertical_up);
	QCOMPARE(waves.minimumHeight(), 240);
	{
		snurra_deck_waves again;
		QCOMPARE(again.layout(), snurra_deck_waves::vertical_up);
	}
	waves.resize(800, 300);
	double along = -1;
	QCOMPARE(waves.lane_at(QPointF(10, 290), along), 0);
	QCOMPARE(along, 10.0);
	waves.choose_layout(QStringLiteral("side by side"));
	QCOMPARE(waves.layout(), snurra_deck_waves::side_by_side);
	waves.choose_layout(QString());
	QCOMPARE(waves.layout(), snurra_deck_waves::stacked);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("decks/waveforms")));
	/* And each lays out and paints without a deck to fill it. */
	for (const QString &layout : { QStringLiteral("stacked"), QStringLiteral("side by side"), QStringLiteral("vertical"), QStringLiteral("vertical up") }) {
		waves.choose_layout(layout);
		waves.resize(800, 300);
		QImage shot(waves.size(), QImage::Format_RGB32);
		waves.render(&shot);
	}
}

/*
 * The decks' waveforms (project.md sec 3f, the holder's trial of
 * 2026-11-24, Traktor's look): stacked full width above the decks, a row
 * a deck. A 4 s WAV on deck A is read at a hundred columns a second --
 * 400, kept under its own name beside the overview's -- and its row says
 * where the deck is as it plays; an empty deck's row is empty.
 */
void embed_test::the_decks_waveforms_scroll_stacked_above_them() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("four.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4 * 48000, [](int i) { return (i / 2400) % 2 ? 12000 : 0; }));
	}
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>(QStringLiteral("snurra-deck-waves"));
	QVERIFY(waves && waves->isVisible());
	QCOMPARE(waves->deck_count(), 2);
	QVERIFY(waves->height() >= 2 * 48);
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QTRY_COMPARE_WITH_TIMEOUT(waves->columns(0), 400, 5000);
	QCOMPARE(waves->columns(1), 0);
	/* Kept once it is whole, a moment after its last column is shown. */
	const QString fine = qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/peaks/") + snurra_kept_key(path, -1) + QStringLiteral("-400b");
	QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(fine), 5000);
	snurra_deck_waves::deck where, empty;
	waves->fill(0, where);
	waves->fill(1, empty);
	QVERIFY(where.loaded);
	QVERIFY(!empty.loaded);
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	tile->set_playing(true);
	QTest::qWait(600);
	waves->fill(0, where);
	QVERIFY2(where.playing && where.seconds > 0.3 && where.seconds < 1.5, qPrintable(QStringLiteral("at %1 s").arg(where.seconds)));
	/* What the lane shows boxed on the deck's stripe, as Traktor's: two
	 * seconds of four around the playhead. Drawn with the lanes shown and
	 * again with them hidden, the two differ, and only there. */
	tile->set_playing(false);
	waves->set_span(2);
	QWidget *stripe = waveform_of(tile);
	QVERIFY(stripe);
	auto shot_of = [stripe] {
		QImage shot(stripe->size(), QImage::Format_ARGB32);
		shot.fill(Qt::black);
		stripe->render(&shot);
		return shot;
	};
	QTest::qWait(200);
	waves->fill(0, where);
	const double from = (where.seconds - 1) / 4, to = (where.seconds + 1) / 4;
	const QImage boxed = shot_of();
	waves->hide();
	const QImage bare = shot_of();
	waves->show();
	int first = -1, last = -1;
	for (int x = 0; x < boxed.width(); ++x)
		for (int y = 0; y < boxed.height(); ++y)
			if (boxed.pixel(x, y) != bare.pixel(x, y)) {
				if (first < 0) first = x;
				last = x;
			}
	const int w = stripe->width();
	QVERIFY2(first >= 0, "no box drawn");
	QVERIFY2(first >= int(std::max(0.0, from) * w) - 2 && last <= int(to * w) + 2 && last - first > w / 4,
	         qPrintable(QStringLiteral("box %1 to %2, the lane %3 to %4").arg(first).arg(last).arg(from * w).arg(to * w)));
	dj.set_deck_count(4);
	QCOMPARE(waves->deck_count(), 4);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A socket on a nested player's track (project.md sec 3f: "a nested
 * player inside a deck" is a tap), kept underneath since 2026-11-24 when
 * the decks stopped nesting on screen -- a player handed over unfolds,
 * unless it needs more than four decks at once. So this one does: four
 * tones from the start and a fifth, 880 Hz, coming in at 2.5 s, five at
 * once, handed onto deck A, whose fader is down. Plugged into the first
 * track the headphones hear 220 Hz alone; moved to the fifth before it
 * comes in, nothing; once it is in, 880 Hz, at full level.
 */
void embed_test::a_listener_hears_one_track_of_a_decks_player() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("nested");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	const int pitch[5] = { 220, 330, 550, 660, 880 };
	for (int i = 0; i < 5; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(pitch[i]);
		tone.duration_us = 6000000;
		tone.row = i;
		tone.column = 0;
		tone.lane_start_us = i == 4 ? 2500000 : 0;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("5 tracks"), 3000);
	QElapsedTimer since;
	since.start();
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QCOMPARE(tile->player_tracks(), 5);
	tile->set_level(0);
	QVERIFY(dj.add_listener(QStringLiteral("capture:") + captures.path()) == 0);
	/* Too many at once to unfold: still one player on deck A. */
	QTest::qWait(300);
	QCOMPARE(dj.loaded(0), QStringLiteral("5 tracks"));

	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	auto heard = [&capture](double &hz, double &rms) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 9600;
		if (left.size() < span) return false;
		int crossings = 0;
		double sum = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			if (i > left.size() - span && (left[i - 1] < 0) != (left[i] < 0)) ++crossings;
		}
		rms = std::sqrt(sum / double(span));
		hz = crossings / 2.0 / (double(span) / 48000);
		return true;
	};
	double hz = 0, rms = 0;
	dj.plug_track(0, 0, 0);
	QCOMPARE(dj.plugged(0), 0);
	QCOMPARE(dj.plugged_track(0), 0);
	QTest::qWait(600);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 220) < 20, qPrintable(QStringLiteral("the first track: %1 Hz at %2").arg(hz).arg(rms)));
	QVERIFY(since.elapsed() < 2000);
	dj.plug_track(0, 0, 4);
	QCOMPARE(dj.plugged_track(0), 4);
	QTest::qWait(400);
	QVERIFY(heard(hz, rms));
	QVERIFY2(since.elapsed() < 2400, "too slow to hear the second track before it comes in");
	QVERIFY2(rms < 0.01, qPrintable(QStringLiteral("the second track before it comes in: %1 Hz at %2").arg(hz).arg(rms)));
	QTest::qWait(int(std::max<qint64>(0, 3300 - since.elapsed())));
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 880) < 40, qPrintable(QStringLiteral("the second track, in: %1 Hz at %2").arg(hz).arg(rms)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Pre-listen as a plug (project.md sec 3f, step 7): deck A plays 440 Hz
 * with its fader down and the crossfader all the way to B, which plays
 * 1320 Hz. A listener on an output of its own -- a capture the test reads
 * -- plugged into A hears 440 Hz all the same, before the fader and the
 * crossfader; the plug moved to B, it hears 1320; unplugged, nothing.
 */
void embed_test::a_listener_hears_the_deck_its_plug_is_in() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir captures;
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = deck == 0 ? QStringLiteral("tone:440") : QStringLiteral("tone:1320");
		QVERIFY(dj.load(deck, media));
	}
	auto tile_of = [&dj](int deck) {
		QWidget *place = dj.findChild<QWidget *>(deck == 0 ? QStringLiteral("snurra-deck-a") : QStringLiteral("snurra-deck-b"));
		return place ? place->findChild<snurra_tile *>() : nullptr;
	};
	tile_of(0)->set_level(0);
	/* The level match's trim on A, as an analysis would set it: heard in
	 * the headphones as in the room, before the fader. */
	tile_of(0)->deck()->set_trim(0.5f);
	dj.set_crossfader(1);
	tile_of(0)->set_playing(true);
	tile_of(1)->set_playing(true);
	const int listener = dj.add_listener(QStringLiteral("capture:") + captures.path());
	QCOMPARE(listener, 0);
	QToolButton *listen = nullptr;
	/* The deck's own socket, not its tile's (shown only in a window). */
	for (QToolButton *button : dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<QWidget *>(QStringLiteral("snurra-deck-tools"))->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Listen here")) listen = button;
	QVERIFY2(listen && listen->isVisible(), "no socket on deck A");

	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	/* The last quarter second heard: its loudness, and its pitch by how
	 * often it crosses zero. */
	auto heard = [&capture](double &hz, double &rms) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 12000;
		if (left.size() < span) return false;
		int crossings = 0;
		double sum = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			if (i > left.size() - span && (left[i - 1] < 0) != (left[i] < 0)) ++crossings;
		}
		rms = std::sqrt(sum / double(span));
		hz = crossings / 2.0 / (double(span) / 48000);
		return true;
	};
	double hz = 0, rms = 0;
	listen->click();
	QCOMPARE(dj.plugged(0), 0);
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	/* A tone of 0.2 is 0.141 rms; at the trim's half, 0.071. */
	QVERIFY2(qAbs(rms - 0.0707) < 0.01 && qAbs(hz - 440) < 20, qPrintable(QStringLiteral("plugged into A: %1 Hz at %2").arg(hz).arg(rms)));
	dj.plug(0, 1);
	QVERIFY(!listen->isChecked());
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 1320) < 30, qPrintable(QStringLiteral("plugged into B: %1 Hz at %2").arg(hz).arg(rms)));
	dj.plug(0, -1);
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms < 1e-4, qPrintable(QStringLiteral("unplugged: %1").arg(rms)));

	/* A second pair of headphones: chosen by the crossfader, the "listen"
	 * moves that one's plug and leaves the first's. */
	QComboBox *headphones = nullptr;
	for (QComboBox *box : dj.findChildren<QComboBox *>())
		if (box->accessibleName() == QLatin1String("Headphones")) headphones = box;
	QVERIFY(headphones && !headphones->isVisible());
	QCOMPARE(dj.add_listener(QStringLiteral("null")), 1);
	QVERIFY(headphones->isVisible());
	QCOMPARE(headphones->count(), 2);
	dj.plug(0, 1);
	headphones->setCurrentIndex(1);
	QVERIFY(!listen->isChecked());
	listen->click();
	QCOMPARE(dj.plugged(1), 0);
	QCOMPARE(dj.plugged(0), 1);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A plug in a window's tile (project.md sec 3f): a window and a deck view
 * with headphones, each on the wire. The window finds the deck view's
 * listener and shows its tile's socket; clicked, the headphones hear the
 * tile's 440 Hz, which the window plays to its own output; paused there,
 * they fall silent; the socket clicked again, the plug is out.
 */
void embed_test::a_listener_plugs_into_a_windows_tile() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime, captures;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.listen());
	QCOMPARE(dj.add_listener(QStringLiteral("capture:") + captures.path()), 0);
	snurra_node window;
	QVERIFY(window.listen());
	snurra_tile_state state;
	state.source = QStringLiteral("tone:440");
	state.duration_us = 60000000;
	state.controls = true;
	state.playing = true;
	state.sampled_at_us = snurra_clock_us();
	snurra_tile *tile = window.add_tile(state);
	window.show();
	QToolButton *socket = nullptr;
	for (QToolButton *button : tile->findChildren<QToolButton *>())
		if (button->accessibleName() == QLatin1String("Listen here")) socket = button;
	QVERIFY(socket);
	QTRY_VERIFY_WITH_TIMEOUT(socket->isVisible(), 4000);
	socket->click();
	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	auto heard = [&capture](double &hz, double &rms) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 12000;
		if (left.size() < span) return false;
		int crossings = 0;
		double sum = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			if (i > left.size() - span && (left[i - 1] < 0) != (left[i] < 0)) ++crossings;
		}
		rms = std::sqrt(sum / double(span));
		hz = crossings / 2.0 / (double(span) / 48000);
		return true;
	};
	double hz = 0, rms = 0;
	QTRY_VERIFY_WITH_TIMEOUT(heard(hz, rms) && rms > 0.1 && qAbs(hz - 440) < 20, 3000);
	tile->set_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(heard(hz, rms) && rms < 1e-4, 3000);
	socket->click();
	QTRY_COMPARE_WITH_TIMEOUT(dj.plugged(0), -1, 2000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A deck started by hand (project.md sec 3f, step 5): two tones of 6 s,
 * the second to come in at 5 s, crossing the first by 1 s, and cued on
 * deck B until the conductor starts it a lead before. Started by hand at
 * 3 s, it comes in then and plays from its start; folded, the player has
 * it there -- crossing the first by some 3 s, not 1.
 */
void embed_test::a_deck_started_by_hand_is_where_its_track_comes_in() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.show();
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("by hand");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 6000000;
		tone.column = i;
		tone.overlap_us = i == 1 ? 1000000 : -1;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QElapsedTimer since;
	since.start();
	QVERIFY(dj.unfold(0));
	QVERIFY(!dj.start_now(0));   /* deck A's track has started already */
	QTest::qWait(int(std::max<qint64>(0, 3000 - since.elapsed())));
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
	snurra_tile *b = place->findChild<snurra_tile *>();
	QVERIFY(b && !b->playing());
	/* Where the player stands: deck A's track began with it. */
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a && a->playing());
	const qint64 player_at = a->state().position_now(snurra_clock_us());
	QVERIFY(dj.start_now(1));
	QVERIFY(!dj.start_now(1));   /* in now: nothing cued there */
	QTest::qWait(500);
	QVERIFY(b->playing());
	QVERIFY2(qAbs(b->state().position_us - 450000) < 250000, qPrintable(QStringLiteral("B at %1 us").arg(b->state().position_us)));
	QVERIFY(dj.fold());
	QWidget *a_place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QTest::qWait(300);
	snurra_tile *folded = a_place->findChild<snurra_tile *>();
	QVERIFY(folded && folded->state().player.size() == 2);
	const qint64 overlap = folded->state().player[1].overlap_us;
	/* Brought in a latency and 50 ms from the asking. */
	const qint64 meant = 6000000 - (player_at + 60000);
	QVERIFY2(qAbs(overlap - meant) < 250000, qPrintable(QStringLiteral("crossing %1 us, meant about %2").arg(overlap).arg(meant)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Moves on the decks written back (project.md sec 3f, step 5): a player
 * of two unfolded, deck A's fader held and pulled from 100 to 50 while it
 * plays. Let go, the ride is A's track's envelope -- ending at half --
 * and the fader is back at 100, so the automation plays the move.
 */
void embed_test::a_fader_ridden_is_written_into_the_track() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("ride");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(330 + 110 * i);
		tone.duration_us = 6000000;
		tone.column = i;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	/* After the tile that held the player has gone, which it does in the
	 * event loop: found before, it is the one found. */
	QTest::qWait(300);
	QWidget *place = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = place->findChild<snurra_tile *>();
	QVERIFY(tile && tile->playing());
	QCOMPARE(dj.loaded(0), QStringLiteral("tone:330"));
	QSlider *level = nullptr;
	for (QSlider *slider : place->findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Level")) level = slider;
	QVERIFY(level);
	emit level->sliderPressed();
	for (int value = 100; value >= 50; value -= 5) {
		level->setValue(value);
		QTest::qWait(60);
	}
	QTest::qWait(100);
	emit level->sliderReleased();
	const QList<QPair<qint64, float>> envelope = tile->state().envelope;
	QVERIFY2(envelope.size() >= 4, qPrintable(QString::number(envelope.size())));
	QVERIFY2(envelope.size() <= snurra_deck::ENVELOPE_POINTS, qPrintable(QString::number(envelope.size())));
	/* The ride's last point at half, then back to what was there. */
	QVERIFY2(qAbs(envelope.at(envelope.size() - 2).second - 0.5f) < 0.06f, qPrintable(QString::number(envelope.at(envelope.size() - 2).second)));
	QCOMPARE(envelope.last().second, 1.0f);
	QCOMPARE(tile->level(), 100);
	for (int i = 1; i < envelope.size(); ++i) QVERIFY(envelope[i].first > envelope[i - 1].first);

	/* Folded back: deck A holds the player again, as edited -- the ride
	 * in its first track's envelope -- where it stood, and B is empty. */
	/* A move of the EQ by hand on the conducted deck is the track's too. */
	tile->set_eq(-6, 0, SNURRA_EQ_KILL);
	const qint64 before = tile->state().position_us;
	/* No Fold on screen since 2026-11-24 ("Into a window" gathers it
	 * back and hands it over); the call stays. */
	QVERIFY(dj.fold());
	QCOMPARE(dj.loaded(0), QStringLiteral("2 tracks"));
	QVERIFY(dj.loaded(1).isEmpty());
	QTest::qWait(300);
	snurra_tile *folded = place->findChild<snurra_tile *>();
	QVERIFY(folded && folded->playing());
	QCOMPARE(int(folded->state().player.size()), 2);
	QCOMPARE(folded->state().player[0].envelope, envelope);
	QCOMPARE(folded->state().player[0].eq.part_db(0), -6.0f);
	QCOMPARE(folded->state().player[0].eq.part_db(2), SNURRA_EQ_KILL);
	QVERIFY2(folded->state().position_us > before && folded->state().position_us < before + 1500000,
	         qPrintable(QStringLiteral("folded at %1 us, was at %2").arg(folded->state().position_us).arg(before)));
	QVERIFY(!dj.fold());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A player unfolded across the decks (project.md sec 3f, step 4): a train
 * of three tones, 3 s each crossing over 1 s, handed onto deck A whole
 * over the wire, then unfolded. Its tracks take decks A, B, A: the first
 * plays on A, the second waits cued on B and comes in at 2 s fading in
 * while A fades out, and once A's track has ended the third is cued there
 * and comes in at 4 s. A hand on B's fader takes B from the automation --
 * no fade on it while held -- and gives it back when let go.
 */
/*
 * Both views at once, a first step (sec 3f: "both show the one
 * timeline"): a player unfolded on the decks shows above them as its
 * timeline -- three tracks on two channels, the one sounding filled, the
 * playhead moving -- and folded back, the strip goes.
 */
void embed_test::the_decks_show_the_player_they_play() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);
	QWidget *view = dj.findChild<QWidget *>(QStringLiteral("snurra-set-view"));
	QVERIFY(view && !view->isVisible());
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("shown");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 3000000;
		tone.column = i;
		tone.overlap_us = i > 0 ? 1000000 : -1;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("3 tracks"), 3000);
	QVERIFY(!view->isVisible());
	QVERIFY(dj.unfold(0));
	QTRY_VERIFY_WITH_TIMEOUT(view->isVisible(), 2000);
	view->repaint();
	QCOMPARE(view->property("tracks").toInt(), 3);
	QVERIFY(view->height() >= 2 * view->fontMetrics().height());   /* two channels */
	const double first = view->property("now_x").toDouble();
	QTest::qWait(600);
	view->repaint();
	QVERIFY2(view->property("now_x").toDouble() > first, "the playhead stood still");
	/* Pressed near its end, the player goes there: the playhead drawn
	 * where it was pressed. */
	const int near_end = view->width() * 9 / 10;
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, QPoint(near_end, 4));
	view->repaint();
	QVERIFY2(std::abs(view->property("now_x").toDouble() - near_end) < view->width() / 20.0,
	         qPrintable(QStringLiteral("playhead at %1, pressed at %2").arg(view->property("now_x").toDouble()).arg(near_end)));
	QVERIFY(dj.fold());
	QVERIFY(!view->isVisible());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Both views open at once (sec 3f): a window following the player the
 * decks play holds its tracks as tiles, silent and in step with the
 * decks; an EQ turned on a deck shows on that track's tile, and one
 * turned in the window on the deck; a crossing moved in the window is the
 * decks'; a seek in the window moves the decks; folded, the window goes.
 */
void embed_test::a_window_follows_the_player_on_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("followed");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	/* Long enough that the last track comes only by the seek. */
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 10000000;
		tone.column = i;
		tone.overlap_us = i > 0 ? 1000000 : -1;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("3 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	/* "In a window too" off the screen: one player or its decks, not
	 * both (sec 3f, 2026-11-24); following stays underneath. */
	QWidget *also = dj.findChild<QWidget *>(QStringLiteral("snurra-set-window"));
	QTest::qWait(300);
	QVERIFY(also && !also->isVisible());

	snurra_node node;
	node.set_stays_open(true);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.follow(dj.socket_path());
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 3, 3000);
	/* The way back (2026-11-25): the window in the background, the decks'
	 * "player" brings it forward. */
	/* Quiet while nothing of it is seen (the holder, 2026-11-25: "stop
	 * redrawing the player if it's behind the decks window or
	 * minimized"): its tiles draw nothing minimized, and again when
	 * brought back. */
	snurra_tile *shown = node.findChild<snurra_tile *>();
	QVERIFY(shown && !shown->quiet());
	node.showMinimized();
	QTRY_VERIFY_WITH_TIMEOUT(node.windowState() & Qt::WindowMinimized, 2000);
	QTRY_VERIFY_WITH_TIMEOUT(shown->quiet(), 2000);
	QToolButton *player = dj.findChild<QToolButton *>(QStringLiteral("snurra-player-view"));
	QVERIFY(player && player->isVisible());
	QTest::qWait(300);   /* asked to follow at least once */
	player->click();
	QTRY_VERIFY_WITH_TIMEOUT(!(node.windowState() & Qt::WindowMinimized), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(!shown->quiet(), 2000);
	/* Behind the decks: they in front, wholly over it. */
	node.setGeometry(QRect(dj.geometry().topLeft() + QPoint(40, 40), QSize(300, 200)));
	dj.activateWindow();
	QTRY_VERIFY_WITH_TIMEOUT(dj.isActiveWindow(), 2000);
	QTRY_VERIFY_WITH_TIMEOUT(shown->quiet(), 3000);
	node.activateWindow();
	QTRY_VERIFY_WITH_TIMEOUT(!shown->quiet(), 3000);
	auto window_tile = [&](const QString &source) -> snurra_tile * {
		for (snurra_tile *tile : node.findChildren<snurra_tile *>())
			if (tile->isVisible() && tile->state().source == source) return tile;
		return nullptr;
	};
	auto deck_tile = [&](const QString &source) -> snurra_tile * {
		for (snurra_tile *tile : dj.findChildren<snurra_tile *>())
			if (tile->isVisible() && tile->state().source == source) return tile;
		return nullptr;
	};
	const QString first = QStringLiteral("tone:220"), last = QStringLiteral("tone:440");
	QTRY_VERIFY_WITH_TIMEOUT(window_tile(first) && window_tile(first)->playing(), 2000);
	/* Its tracks are the decks': no menu to remove one or take it into a
	 * window of its own (which would sound it twice), no "decks". */
	QWidget *to_decks = node.findChild<QWidget *>(QStringLiteral("snurra-bar-decks"));
	QVERIFY(to_decks && !to_decks->isVisible());
	bool menu_shown = false;
	QTimer::singleShot(200, [&menu_shown] {
		if (QWidget *menu = QApplication::activePopupWidget()) {
			menu_shown = true;
			menu->close();
		}
	});
	const QPoint over = window_tile(first)->geometry().center();
	QContextMenuEvent asked(QContextMenuEvent::Mouse, over, node.mapToGlobal(over));
	QCoreApplication::sendEvent(&node, &asked);
	QTest::qWait(300);
	QVERIFY2(!menu_shown, "a following window offered its tracks' menu");
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) QCOMPARE(tile->deck()->mix(), 0.0f);

	/* The deck's EQ, turned there, on the window's tile. */
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(first), 2000);
	snurra_eq eq = deck_tile(first)->state().eq;
	eq.set_part(0, -12);
	deck_tile(first)->set_eq(eq);
	QTRY_COMPARE_WITH_TIMEOUT(window_tile(first)->state().eq.part_db(0), -12.0f, 2000);

	/* And back (live both ways): the treble turned in the window is on
	 * the deck, the bass the deck's hand turned kept there. */
	snurra_eq mine = window_tile(first)->state().eq;
	mine.set_part(2, 4);
	window_tile(first)->set_eq(mine);
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(first)->state().eq.part_db(2), 4.0f, 2000);
	QCOMPARE(deck_tile(first)->state().eq.part_db(0), -12.0f);
	/* A crossing moved in the window is the decks' player's. */
	auto told = [&]() -> QList<snurra_tile_state> {
		QLocalSocket asking;
		asking.connectToServer(dj.socket_path());
		if (!asking.waitForConnected(1000)) return {};
		snurra_wire::message follow;
		follow.type = snurra_wire::FOLLOW;
		asking.write(snurra_wire::encode(follow));
		asking.flush();
		QByteArray buffer;
		QElapsedTimer waited;
		waited.start();
		while (waited.elapsed() < 1000) {
			QCoreApplication::processEvents();
			asking.waitForReadyRead(20);
			buffer += asking.readAll();
			const QList<snurra_wire::message> got = snurra_wire::decode(buffer);
			if (!got.isEmpty()) return got.first().states;
		}
		return {};
	};
	/* A level set in the window moves the deck's fader; the fader pulled
	 * on the deck is a ride in the window's envelope, its level kept. */
	window_tile(first)->set_level(60);
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(first)->level(), 60, 2000);
	QTest::qWait(300);
	QCOMPARE(told().at(0).level, 60);
	QVERIFY(told().at(0).envelope.isEmpty());
	deck_tile(first)->set_level(30);
	QTRY_VERIFY_WITH_TIMEOUT(!window_tile(first)->state().envelope.isEmpty(), 2000);
	QVERIFY2(std::abs(window_tile(first)->state().envelope.last().second - 0.5f) < 0.02f,
	         qPrintable(QString::number(window_tile(first)->state().envelope.last().second)));
	QCOMPARE(window_tile(first)->level(), 60);
	deck_tile(first)->set_level(60);
	window_tile(QStringLiteral("tone:330"))->set_overlap_us(3000000);
	QTRY_VERIFY_WITH_TIMEOUT(told().size() == 3 && told().at(1).overlap_us == 3000000, 3000);
	QCOMPARE(window_tile(QStringLiteral("tone:330"))->state().overlap_us, qint64(3000000));

	/* The window's seek, into the last track: the decks play it, and the
	 * window with them. */
	snurra_tile *third = window_tile(last);
	QVERIFY(third);
	emit third->seek_requested(third, 1000000);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(last) && deck_tile(last)->playing(), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(window_tile(last) && window_tile(last)->playing(), 3000);
	QVERIFY(!window_tile(first)->playing());

	/* A second window following, closed by the hand: it stops asking,
	 * so it can end -- not hidden and polling on. */
	snurra_node closed;
	closed.set_stays_open(true);
	closed.show();
	QVERIFY(QTest::qWaitForWindowExposed(&closed));
	closed.follow(dj.socket_path());
	QTRY_COMPARE_WITH_TIMEOUT(closed.tile_count(), 3, 3000);
	QTest::keyClick(&closed, Qt::Key_Escape);
	QCOMPARE(closed.tile_count(), 0);
	QVERIFY2(!closed.follows_decks(), "a following window closed by the hand followed on");

	/* A tune loaded by hand on a deck ends the decks' player: the window
	 * stays, its tracks its own again -- paused, heard, its decks button
	 * back -- not closed (the holder, 2026-12-12). ("Into a window", which
	 * gives the player to another window, still ends it: handover_test.) */
	QTemporaryDir tunes;
	QFile wav(tunes.filePath(QStringLiteral("by-hand.wav")));
	QVERIFY(wav.open(QIODevice::WriteOnly));
	wav.write(make_wav(48000));
	wav.close();
	snurra_media by_hand;
	by_hand.path = wav.fileName();
	QVERIFY(dj.load(1, by_hand));
	QTRY_VERIFY_WITH_TIMEOUT(!node.follows_decks(), 3000);
	QTest::qWait(300);
	QVERIFY(node.isVisible());
	QCOMPARE(node.tile_count(), 3);
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) {
		QVERIFY(!tile->playing());
		QCOMPARE(tile->deck()->mix(), 1.0f);
	}
	QVERIFY(bar_offers(node, QStringLiteral("snurra-bar-decks")));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A player of two lanes opened onto the decks (sec 3b, "A strip at each
 * lane's left"; sec 3f): its lane muted there is silent on its deck, the
 * deck's mix holding it apart from the deck's fader, which the rides
 * read; unmuted in the window following the decks, it sounds there.
 */
void embed_test::the_decks_take_the_lanes_strips_of_the_player_they_play() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	dj.set_unfold_on_arrival(false);
	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("lanes");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 10000000;
		tone.row = i;
		tone.playing = true;
		tone.sampled_at_us = now;
		tone.lane_muted = i == 1;
		tone.lane_pan = i == 0 ? -60 : 0;   /* the first lane to the left */
		offer.states << tone;
	}
	{
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("2 tracks"), 3000);
	QVERIFY(dj.unfold(0));
	auto deck_tile = [&](const QString &source) -> snurra_tile * {
		for (snurra_tile *tile : dj.findChildren<snurra_tile *>())
			if (tile->isVisible() && tile->state().source == source) return tile;
		return nullptr;
	};
	const QString heard = QStringLiteral("tone:220"), muted = QStringLiteral("tone:330");
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(heard) && deck_tile(muted), 3000);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(heard)->playing() && deck_tile(muted)->playing(), 3000);
	QCOMPARE(deck_tile(muted)->deck()->mix(), 0.0f);
	QVERIFY(deck_tile(heard)->deck()->mix() > 0.5f);
	/* The first lane panned left in the player: so on its deck. */
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(heard)->deck()->pan(), -0.6f, 3000);
	QCOMPARE(deck_tile(muted)->deck()->pan(), 0.0f);
	/* Its fader where the track's level has it: no hand on it to read. */
	QCOMPARE(deck_tile(muted)->level(), 100);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(heard)->deck()->heard_gain() > 0.5f, 3000);
	QCOMPARE(deck_tile(muted)->deck()->heard_gain(), 0.0f);

	snurra_node node;
	node.set_stays_open(true);
	node.resize(700, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	node.follow(dj.socket_path());
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(lane_strips(&node).size(), 2, 3000);
	QToolButton *mute = lane_strips(&node).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-mute"));
	QVERIFY(mute && mute->isChecked());
	QTest::qWait(300);   /* asked to follow at least once */
	QTest::mouseClick(mute, Qt::LeftButton);
	QVERIFY(!mute->isChecked());
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(muted) && deck_tile(muted)->deck()->mix() > 0.5f, 3000);
	QTRY_VERIFY_WITH_TIMEOUT(deck_tile(muted)->deck()->heard_gain() > 0.5f, 3000);
	QCOMPARE(deck_tile(muted)->level(), 100);
	/* And soloed there, the other lane is left out on its deck. */
	QToolButton *solo = lane_strips(&node).at(1)->findChild<QToolButton *>(QStringLiteral("snurra-lane-solo"));
	QVERIFY(solo);
	QTest::mouseClick(solo, Qt::LeftButton);
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(heard)->deck()->mix(), 0.0f, 3000);
	QVERIFY(deck_tile(muted)->deck()->mix() > 0.5f);
	/* Panned right there, the second lane's deck is too. */
	QDial *pan = lane_strips(&node).at(1)->findChild<QDial *>(QStringLiteral("snurra-lane-pan"));
	QVERIFY(pan);
	pan->setValue(50);
	QTRY_COMPARE_WITH_TIMEOUT(deck_tile(muted)->deck()->pan(), 0.5f, 3000);
	QCOMPARE(deck_tile(heard)->deck()->pan(), -0.6f);
	/* The window itself stays silent: the decks are heard. */
	for (snurra_tile *tile : node.findChildren<snurra_tile *>()) QCOMPARE(tile->deck()->mix(), 0.0f);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_player_unfolds_across_the_decks() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir runtime;
	qputenv("SNURRA_RUNTIME_DIR", runtime.path().toLocal8Bit());
	auto no_runtime = qScopeGuard([] { qunsetenv("SNURRA_RUNTIME_DIR"); });
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.listen());
	/* Handed players kept whole until unfolded here: the machinery
	 * underneath, with no Unfold on screen (sec 3f, 2026-11-24). */
	dj.set_unfold_on_arrival(false);

	snurra_wire::message offer;
	offer.type = snurra_wire::OFFER;
	offer.token = QStringLiteral("unfold");
	offer.deck = 0;
	const qint64 now = snurra_clock_us();
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state tone;
		tone.source = QStringLiteral("tone:%1").arg(220 + 110 * i);
		tone.duration_us = 3000000;
		tone.column = i;
		tone.overlap_us = i > 0 ? 1000000 : -1;
		tone.playing = i == 0;
		tone.sampled_at_us = now;
		offer.states << tone;
	}
	{
		/* Handed over and gone: the deck view fades it in on its own. */
		QLocalSocket giver;
		giver.connectToServer(dj.socket_path());
		QVERIFY(giver.waitForConnected(2000));
		giver.write(snurra_wire::encode(offer));
		giver.flush();
		QTest::qWait(100);
	}
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("3 tracks"), 3000);
	/* No Unfold on screen (one player or its decks, sec 3f, 2026-11-24);
	 * the call underneath does it. */
	for (QToolButton *button : dj.findChildren<QToolButton *>())
		QVERIFY2(!(button->accessibleName() == QLatin1String("Unfold across the decks") && button->isVisible()), "an Unfold on screen");
	QElapsedTimer since;
	since.start();
	QVERIFY(dj.unfold(0));
	QCOMPARE(dj.loaded(0), QStringLiteral("tone:220"));
	QCOMPARE(dj.loaded(1), QStringLiteral("tone:330"));

	auto tile_of = [&dj](int deck) {
		const QString name = deck == 0 ? QStringLiteral("snurra-deck-a") : QStringLiteral("snurra-deck-b");
		QWidget *place = dj.findChild<QWidget *>(name);
		return place ? place->findChild<snurra_tile *>() : nullptr;
	};
	QVERIFY(tile_of(0)->playing());
	QVERIFY(!tile_of(1)->playing());
	/* At about 2.5 s: B in, half a second into its track, faded in; A on
	 * its way out. */
	QTest::qWait(int(std::max<qint64>(0, 2500 - since.elapsed())));
	QVERIFY(tile_of(1)->playing());
	QVERIFY2(qAbs(tile_of(1)->state().position_us - 500000) < 250000,
	         qPrintable(QStringLiteral("B at %1 us").arg(tile_of(1)->state().position_us)));
	QCOMPARE(tile_of(1)->deck()->fade_from(), 0.0f);
	QCOMPARE(tile_of(0)->deck()->fade_to(), 0.0f);
	/* And seen: each conducted deck's meter shows what is heard of it --
	 * B part of the way in, A part of the way out. */
	auto meter = [](snurra_tile *tile) {
		for (QProgressBar *bar : tile->window()->findChildren<QProgressBar *>())
			if (bar->accessibleName() == QLatin1String("Heard") && tile->isAncestorOf(bar) && bar->isVisible()) return bar->value();
		return -1;
	};
	QVERIFY2(meter(tile_of(1)) > 5 && meter(tile_of(1)) < 95, qPrintable(QStringLiteral("B heard at %1").arg(meter(tile_of(1)))));
	QVERIFY2(meter(tile_of(0)) > 5 && meter(tile_of(0)) < 95, qPrintable(QStringLiteral("A heard at %1").arg(meter(tile_of(0)))));

	/* A hand on B's fader: no automation while held, back when let go. */
	QSlider *level = nullptr;
	for (QSlider *slider : tile_of(1)->window()->findChildren<QSlider *>())
		if (slider->accessibleName() == QLatin1String("Level") && tile_of(1)->isAncestorOf(slider)) level = slider;
	if (!level)
		for (QSlider *slider : dj.findChildren<QSlider *>())
			if (slider->accessibleName() == QLatin1String("Level") && dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->isAncestorOf(slider))
				level = slider;
	QVERIFY(level);
	emit level->sliderPressed();
	QCOMPARE(tile_of(1)->deck()->fade_from(), 1.0f);
	QCOMPARE(tile_of(1)->deck()->fade_to(), 1.0f);
	emit level->sliderReleased();
	QVERIFY(tile_of(1)->deck()->fade_from() == 0.0f || tile_of(1)->deck()->fade_to() == 0.0f);

	/* A's track over at 3 s: the third cued there, in at 4 s -- started a
	 * lead ahead on the shared clock, as a train's next is, so standing
	 * at its first frame until then, half a second in at 4.5 s. */
	QTRY_COMPARE_WITH_TIMEOUT(dj.loaded(0), QStringLiteral("tone:440"), 2000);
	QVERIFY2(since.elapsed() < 3900, qPrintable(QString::number(since.elapsed())));
	QTest::qWait(int(std::max<qint64>(0, 3700 - since.elapsed())));
	QVERIFY2(tile_of(0)->state().position_us < 100000,
	         qPrintable(QStringLiteral("the third at %1 us at 3.7 s").arg(tile_of(0)->state().position_us)));
	QTest::qWait(int(std::max<qint64>(0, 4500 - since.elapsed())));
	QVERIFY2(qAbs(tile_of(0)->state().position_us - 500000) < 250000,
	         qPrintable(QStringLiteral("the third at %1 us at 4.5 s").arg(tile_of(0)->state().position_us)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The DJ player (embed.h 3, the holder's simplified Traktor): two decks
 * and a browser. Loaded by a call, by a double-click in the browser --
 * onto the deck that is empty -- and by a drop on a deck; the crossfader
 * sends A alone, both at equal power, or B alone; sync puts one deck's
 * beat on the other's; a tune let go over nothing opens no player.
 */
/*
 * A folder chosen while the one before is still being listed: only the
 * new one's tunes. The first scan's pieces, handed over before it was
 * stopped and still queued, showed beside them (seen under load in
 * the_dj_player_loads_two_decks_and_crosses_them, 5 for 3).
 */
void embed_test::a_folder_chosen_while_another_lists_shows_only_its_own() {
	QTemporaryDir first, second;
	for (const QString &name : { QStringLiteral("a.wav"), QStringLiteral("b.wav") }) {
		QFile file(first.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	for (const QString &name : { QStringLiteral("c.wav"), QStringLiteral("d.wav"), QStringLiteral("e.wav") }) {
		QFile file(second.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	snurra_library library;
	library.set_folder(first.path());
	/* The first scan done and its list queued, not yet taken. */
	QThread::msleep(300);
	library.set_folder(second.path());
	QTRY_COMPARE_WITH_TIMEOUT(library.shown().size(), 3, 5000);
	QTest::qWait(300);
	QCOMPARE(library.shown().size(), 3);
	for (const QString &path : library.shown()) QVERIFY2(path.startsWith(second.path()), qPrintable(path));
}

void embed_test::the_dj_player_loads_two_decks_and_crosses_them() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QStringList paths;
	for (const QString &name : { QStringLiteral("one.wav"), QStringLiteral("two.wav"), QStringLiteral("three.wav") }) {
		QFile file(dir.filePath(name));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 4));
		paths << file.fileName();
	}
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(dj.loaded(0).isEmpty() && dj.loaded(1).isEmpty());
	snurra_media media;
	media.path = paths[0];
	QVERIFY(dj.load(0, media));
	QCOMPARE(dj.loaded(0), QStringLiteral("one"));
	QVERIFY(!dj.load(2, media));

	snurra_library *browser = dj.findChild<snurra_library *>();
	QVERIFY(browser);
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 3, 5000);
	QTreeView *list = browser->findChild<QTreeView *>();
	const int row = int(browser->shown().indexOf(paths[2]));
	list->scrollTo(list->model()->index(row, 0));   /* the list may be two rows high */
	const QRect at = list->visualRect(list->model()->index(row, 0));
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, at.center());
	QTest::mouseDClick(list->viewport(), Qt::LeftButton, {}, at.center());
	QCOMPARE(dj.loaded(1), QStringLiteral("three"));

	/* Dropped on deck A: in place of what it had. */
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QVERIFY(deck_a);
	std::unique_ptr<QMimeData> mime(snurra_library::mime_for({ paths[1] }));
	const QPoint middle = deck_a->rect().center();
	QDragEnterEvent enter(middle, Qt::CopyAction, mime.get(), Qt::LeftButton, {});
	QCoreApplication::sendEvent(deck_a, &enter);
	QVERIFY(enter.isAccepted());
	QDropEvent drop(QPointF(middle), Qt::CopyAction, mime.get(), Qt::LeftButton, {});
	QCoreApplication::sendEvent(deck_a, &drop);
	QCOMPARE(dj.loaded(0), QStringLiteral("two"));

	/* The deck's tile shown: one replaced goes at the next turn of the loop. */
	auto shown_on = [](QWidget *deck) {
		for (snurra_tile *tile : deck->findChildren<snurra_tile *>())
			if (tile->isVisible()) return tile;
		return static_cast<snurra_tile *>(nullptr);
	};
	snurra_tile *a = shown_on(deck_a);
	snurra_tile *b = shown_on(dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b")));
	QCOMPARE(a->state().source, paths[1]);
	QVERIFY(a && b);
	/* With both decks in, it still fits a phone's portrait, 412 wide:
	 * each deck half of it, every control in its row. */
	qInfo("least width with two decks: %d", dj.minimumSizeHint().width());
	/* And at that width every button of a deck has the room it asks for:
	 * the key's three beside the tempo clipped their words (seen in this
	 * test, 2026-11-13: "in key" 28 wide of 47). */
	dj.resize(412, 915);
	QTest::qWait(50);
	a->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });   /* the jumps' widest words, "4 bars" */
	QTest::qWait(50);
	/* The browser there gives the name half or more (it had 38 of 370:
	 * Folder hidden, Artist narrowed); wide, Folder is back. */
	QHeaderView *columns = list->header();
	qInfo("browser at 412: %d wide, Name %d, Artist %d", list->viewport()->width(), columns->sectionSize(0), columns->sectionSize(1));
	QVERIFY2(columns->sectionSize(0) * 2 >= list->viewport()->width(), qPrintable(QString::number(columns->sectionSize(0))));
	QVERIFY(columns->isSectionHidden(4));
	for (QToolButton *button : deck_a->findChildren<QToolButton *>())
		if (button->isVisibleTo(&dj) && button->objectName().startsWith(QLatin1String("snurra-"))) {
			/* The jumps make do with a shorter face where they must: that
			 * face whole, then. */
			const bool jump = button->objectName() == QLatin1String("snurra-back") || button->objectName() == QLatin1String("snurra-forward");
			auto wanted = [button, jump] { return jump ? button->fontMetrics().horizontalAdvance(button->text()) + button->iconSize().width() : button->sizeHint().width(); };
			/* A word just changed has its room at the layout after it:
			 * asked between the two, one run in seven said "loop 55 wide
			 * of 64" (2026-12-16). */
			QVERIFY2(QTest::qWaitFor([&] { return button->width() >= wanted(); }, 2000),
			         qPrintable(QStringLiteral("%1 %2 wide of %3").arg(button->objectName()).arg(button->width()).arg(wanted())));
		}
	/* The browser's buttons too, and the search keeps room to type in. */
	for (QPushButton *button : browser->findChildren<QPushButton *>())
		if (button->isVisibleTo(&dj))
			QVERIFY2(button->width() >= button->sizeHint().width(),
			         qPrintable(QStringLiteral("%1 %2 wide of %3").arg(button->text()).arg(button->width()).arg(button->sizeHint().width())));
	QLineEdit *search = browser->findChild<QLineEdit *>();
	qInfo("browser at 412: search %d wide", search->width());
	QVERIFY2(search->width() >= 80, qPrintable(QString::number(search->width())));
	/* A fold's cover screen, 317 wide: the crates go into "more" rather
	 * than leave the search "Sear..." (seen 2026-12-12). */
	dj.resize(317, 892);
	browser->setMaximumWidth(307);   /* as a phone's layout has it: this one's decks are wider */
	QTest::qWait(50);
	qInfo("browser at 317: search %d wide", search->width());
	QVERIFY2(search->width() >= 80, qPrintable(QString::number(search->width())));
	QPushButton *crates = browser->findChild<QPushButton *>(QStringLiteral("snurra-crates"));
	QVERIFY(crates && crates->isHidden());
	QMenu *more = browser->findChild<QPushButton *>(QStringLiteral("snurra-library-more"))->menu();
	emit more->aboutToShow();
	bool crates_offered = false;
	for (QAction *action : more->actions()) crates_offered = crates_offered || action->objectName() == QLatin1String("snurra-crates-line");
	QVERIFY(crates_offered);
	browser->setMaximumWidth(QWIDGETSIZE_MAX);
	dj.resize(1366, 600);
	QTest::qWait(50);
	/* At a 1366 x 768 laptop's width (900 until 2026-12-14, when the
	 * mixer's EQ became two knobs across and the decks narrower there
	 * folded their effects onto a second line): low enough under its
	 * panel and the
	 * window's title, where the desktop's fonts ask some 50 more than
	 * here: it asked 678 here, 726 there, the list then at three rows
	 * and the waveforms 48 a deck. */
	/* Once laid out at this width: just widened from 412, the decks'
	 * taller wrapping there can still be what the layout holds. */
	QTRY_VERIFY2_WITH_TIMEOUT(dj.minimumSizeHint().height() <= 655, qPrintable(QString::number(dj.minimumSizeHint().height())), 3000);
	QVERIFY(!columns->isSectionHidden(4));
	/* Auto DJ after the views' three, not between them. */
	{
		QWidget *tree = browser->findChild<QWidget *>(QStringLiteral("snurra-view-tree"));
		QPushButton *automatic = nullptr;
		for (QPushButton *one : browser->findChildren<QPushButton *>())
			if (one->text() == QLatin1String("Auto DJ")) automatic = one;
		QVERIFY(tree && tree->isVisible() && automatic && automatic->isVisible());
		QVERIFY2(automatic->x() > tree->x(), qPrintable(QStringLiteral("Auto DJ at %1, Tree at %2").arg(automatic->x()).arg(tree->x())));
	}
	QVERIFY2(dj.minimumSizeHint().width() <= 412, qPrintable(QString::number(dj.minimumSizeHint().width())));
	/* And its buttons' words whole there but for their edges: what has no
	 * room folded into "more", each still there by its name. */
	dj.resize(412, 892);
	QTest::qWait(50);
	QWidget *button_slot = dj.findChild<QWidget *>(QStringLiteral("snurra-slot-buttons"));
	QToolButton *folded = button_slot->findChild<QToolButton *>(QStringLiteral("snurra-buttons-more"));
	QVERIFY(folded);
	QTRY_VERIFY(folded->isVisible());
	for (QToolButton *button : button_slot->findChildren<QToolButton *>())
		if (button->isVisible())
			QVERIFY2(button->width() >= button->fontMetrics().horizontalAdvance(button->text()),
			         qPrintable(QStringLiteral("%1 %2 wide").arg(button->text()).arg(button->width())));
#ifdef CONFIG_SNURRA_FOLLOWERS
	{
		QToolButton *bass = button_slot->findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
		QVERIFY(bass && !bass->isVisible());
		QTimer::singleShot(300, this, [] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			QAction *found = nullptr;
			if (menu)
				for (QAction *action : menu->actions())
					if (action->objectName() == QLatin1String("snurra-followers-toggle")) found = action;
			if (found) found->trigger();
			if (menu) menu->close();
		});
		folded->click();
		QTRY_VERIFY(bass->isChecked());
		QTRY_VERIFY(dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"))->isVisible());
		bass->click();
	}
#endif
	dj.resize(900, 600);
	dj.set_crossfader(-1);
	QCOMPARE(a->deck()->mix(), 1.0f);
	QVERIFY(b->deck()->mix() < 1e-6f);
	dj.set_crossfader(0);
	QVERIFY(qAbs(a->deck()->mix() - float(M_SQRT1_2)) < 1e-4f && qAbs(b->deck()->mix() - float(M_SQRT1_2)) < 1e-4f);
	dj.set_crossfader(1);
	QVERIFY(a->deck()->mix() < 1e-6f);
	QCOMPARE(b->deck()->mix(), 1.0f);

	/* Sync: B's 126 onto A's 120, from either deck's button. */
	a->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	b->set_beats(snurra_beat_grid{ 48000 * 60.0 / 126, 0, 10, 48000 });
	QToolButton *sync = nullptr;
	for (QToolButton *button : b->findChildren<QToolButton *>())
		if (button->text() == QLatin1String("sync")) sync = button;
	QVERIFY(sync && sync->isEnabled());
	sync->click();
	QVERIFY2(qAbs(b->tempo() - 120.0f / 126) < 1e-3f, qPrintable(QString::number(b->tempo())));

	/* Let go over nothing: no new player. */
	browser->dragged_out({ paths[0] }, false, QPoint(-10000, -10000));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* As a hand lets a drag go on `on`: come over it first, as Qt delivers a
 * drop only to the widget that took the enter. Whether the drop was taken,
 * and as what. */
static Qt::DropAction dropped_as(QWidget *on, const QPoint &at, const QMimeData *mime,
                                 Qt::DropActions offered = Qt::CopyAction, Qt::KeyboardModifiers held = {}) {
	QDragEnterEvent enter(at, offered, mime, Qt::LeftButton, held);
	QCoreApplication::sendEvent(on, &enter);
	if (!enter.isAccepted()) return Qt::IgnoreAction;
	QDropEvent drop(QPointF(at), offered, mime, Qt::LeftButton, held);
	QCoreApplication::sendEvent(on, &drop);
	return drop.isAccepted() ? drop.dropAction() : Qt::IgnoreAction;
}

/*
 * A text file, a picture or a cue sheet dragged from a file manager is no
 * tune: a deck refuses it as it comes over and keeps what it has, and of
 * several it takes the first that is one (the holder, 2026-12-24: drags
 * "that should be refused"; in Xvfb a text file took deck B's place with
 * "snurra cannot play this").
 */
void embed_test::a_file_that_is_no_tune_dropped_on_a_deck_is_refused() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QStringList paths;
	for (const char *name : { "one.wav", "two.wav", "notes.txt", "cover.jpg", "album.cue" }) {
		QFile file(dir.filePath(QLatin1String(name)));
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(QByteArray(name).endsWith(".wav") ? make_wav(48000) : QByteArray("not sound\n"));
		paths << file.fileName();
	}
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = paths[0];
	QVERIFY(dj.load(0, media));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QVERIFY(deck_a);
	for (int i = 2; i < 5; ++i) {
		QMimeData mime;
		mime.setUrls({ QUrl::fromLocalFile(paths[i]) });
		QVERIFY2(!snurra_drop_offers(&mime), qPrintable(paths[i]));
		QVERIFY2(snurra_dropped(&mime).isEmpty(), qPrintable(paths[i]));
		QCOMPARE(dropped_as(deck_a, deck_a->rect().center(), &mime), Qt::IgnoreAction);
		QCOMPARE(dj.loaded(0), QStringLiteral("one"));
	}
	QMimeData both;
	both.setUrls({ QUrl::fromLocalFile(paths[2]), QUrl::fromLocalFile(paths[1]) });
	QCOMPARE(snurra_dropped(&both), QStringList{ paths[1] });
	QVERIFY(dropped_as(deck_a, deck_a->rect().center(), &both) != Qt::IgnoreAction);
	QCOMPARE(dj.loaded(0), QStringLiteral("two"));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A playlist holds files: a link from a browser dropped on one is refused
 * as it comes over, and of a drop of both only the file goes in. Taken, it
 * was written as a path under the folder snurra ran in -- "https:" a
 * folder name -- and never listed (Xvfb, 2026-12-24).
 */
void embed_test::a_link_dropped_on_a_playlist_is_refused() {
	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("one.wav"));
	{
		QFile file(tune);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(4800));
	}
	const QString name = QStringLiteral("links refused"), file = snurra_library::crate_file(name);
	const auto gone = qScopeGuard([file] {
		QFile::remove(file);
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.remove(QStringLiteral("library/folder"));
		kept.remove(QStringLiteral("library/before_crate"));
	});
	snurra_library library(dir.path());
	library.resize(600, 400);
	library.show();
	QVERIFY(QTest::qWaitForWindowExposed(&library));
	QVERIFY(library.add_to_crate(name, {}));
	library.set_folder(file);
	QTRY_VERIFY(!library.loading());
	QTreeView *list = qobject_cast<QTreeView *>(library.list());
	const QString link = QStringLiteral("https://www.youtube.com/watch?v=dQw4w9WgXcQ");
	QMimeData text;
	text.setText(link);
	QCOMPARE(dropped_as(list->viewport(), QPoint(5, 5), &text), Qt::IgnoreAction);
	QCOMPARE(snurra_playlist(file), QStringList());
	QMimeData both;
	both.setUrls({ QUrl(link), QUrl::fromLocalFile(tune) });
	QVERIFY(dropped_as(list->viewport(), QPoint(5, 5), &both) != Qt::IgnoreAction);
	QCOMPARE(snurra_playlist(file), QStringList{ tune });
}

/*
 * A file manager that proposes a move -- Shift held, or its default --
 * and is answered "moved" may delete the file it gave (XDND's move): a
 * deck and a playlist answer "copied", whatever is proposed. Both took the
 * proposed action, and in Xvfb a drag offering copy or move came back a
 * move.
 */
void embed_test::a_file_dropped_on_a_deck_or_playlist_is_copied_not_moved() {
	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("one.wav"));
	{
		QFile file(tune);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(tune) });
	/* With Shift held a move is what is proposed, as a file manager does. */
	const Qt::DropActions either = Qt::MoveAction | Qt::CopyAction;
	QCOMPARE(QDropEvent(QPointF(5, 5), either, &mime, Qt::LeftButton, Qt::ShiftModifier).proposedAction(), Qt::MoveAction);
	const QString name = QStringLiteral("copied not moved"), file = snurra_library::crate_file(name);
	const auto gone = qScopeGuard([file] {
		QFile::remove(file);
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.remove(QStringLiteral("library/folder"));
		kept.remove(QStringLiteral("library/before_crate"));
	});
	{
		snurra_library library(dir.path());
		library.resize(600, 400);
		library.show();
		QVERIFY(QTest::qWaitForWindowExposed(&library));
		QVERIFY(library.add_to_crate(name, {}));
		library.set_folder(file);
		QTRY_VERIFY(!library.loading());
		QWidget *list = library.list();
		QCOMPARE(dropped_as(qobject_cast<QTreeView *>(list)->viewport(), QPoint(5, 5), &mime, either, Qt::ShiftModifier), Qt::CopyAction);
		QCOMPARE(snurra_playlist(file), QStringList{ tune });
	}
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QCOMPARE(dropped_as(deck_a, deck_a->rect().center(), &mime, either, Qt::ShiftModifier), Qt::CopyAction);
	QCOMPARE(dj.loaded(0), QStringLiteral("one"));
#endif
}

/*
 * The same for a player's window (2026-12-24): files proposed as a move
 * are taken as a copy, as a lane by the lower end and a track replaced
 * on a tile alike; and one of the window's own tiles dragged within it is
 * still taken as proposed, a move -- it is handed over, not copied.
 */
void embed_test::a_file_dropped_on_a_player_window_is_copied_not_moved() {
	QTemporaryDir dir;
	const QString tune = dir.filePath(QStringLiteral("one.wav")), other = dir.filePath(QStringLiteral("two.wav"));
	for (const QString &path : { tune, other }) {
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000));
	}
	const Qt::DropActions either = Qt::MoveAction | Qt::CopyAction;
	snurra_node node;
	QVERIFY(node.listen());
	snurra_tile *a = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	node.resize(500, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(tune) });
	QCOMPARE(dropped_as(&node, QPoint(a->geometry().center().x(), node.height() - 3), &mime, either, Qt::ShiftModifier), Qt::CopyAction);
	QTRY_COMPARE_WITH_TIMEOUT(node.tile_count(), 2, 3000);
	QMimeData on_a;
	on_a.setUrls({ QUrl::fromLocalFile(other) });
	QTest::qWait(200);
	QCOMPARE(dropped_as(&node, a->geometry().center(), &on_a, either, Qt::ShiftModifier), Qt::CopyAction);
	QVERIFY(QFileInfo::exists(tune) && QFileInfo::exists(other));
	/* Its own tile, within it: a move, as proposed. */
	QMimeData own;
	own.setData(QLatin1String(snurra_wire::TILE_MIME), (node.socket_path() + QStringLiteral("\n0")).toUtf8());
	QTest::qWait(200);
	snurra_tile *first = node.findChildren<snurra_tile *>().first();
	QCOMPARE(dropped_as(&node, first->geometry().center(), &own, either, Qt::ShiftModifier), Qt::MoveAction);
}

/*
 * A window's tile dragged onto a deck is asked of its window over the
 * wire; a deck view not on it (listen() not called, or failed) refuses the
 * drag, as it can ask nothing. It took it, and the window was told its
 * tile was taken while nothing came.
 */
void embed_test::a_tile_dragged_to_decks_off_the_wire_is_refused() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QMimeData mime;
	mime.setData(QLatin1String(snurra_wire::TILE_MIME), QByteArrayLiteral("/nowhere/a-window\n0"));
	QCOMPARE(dropped_as(deck_a, deck_a->rect().center(), &mime, Qt::MoveAction), Qt::IgnoreAction);
	QVERIFY(dj.listen());
	QCOMPARE(dropped_as(deck_a, deck_a->rect().center(), &mime, Qt::MoveAction), Qt::MoveAction);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Refused is not let go over nothing: a tile's drag that a deck view off
 * the wire refused ended with nothing taking it, and the tile was torn out
 * of its window into one of its own at the pointer, on the decks. Over a
 * window of snurra's it stays; over nothing it is pulled out, as before.
 */
void embed_test::a_tiles_drag_refused_over_the_decks_leaves_it_where_it_was() {
#ifdef CONFIG_SNURRA_DJ
	snurra_node node;
	node.add_tile(placed(QStringLiteral("a"), 0, 0));
	node.add_tile(placed(QStringLiteral("b"), 1, 0));
	node.move(0, 0);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_dj dj;
	dj.resize(300, 250);
	dj.move(450, 300);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QVERIFY(deck_a && deck_a->isVisible());
	const QPoint on_deck = deck_a->mapToGlobal(deck_a->rect().center());
	QVERIFY2(!node.drag_tears_out(nullptr, on_deck), qPrintable(QStringLiteral("torn out over the deck at %1,%2").arg(on_deck.x()).arg(on_deck.y())));
	QVERIFY(!node.drag_tears_out(nullptr, node.mapToGlobal(node.rect().center())));
	/* Over nothing: out. */
	const QPoint nowhere(dj.frameGeometry().right() + 20, 5);
	QVERIFY2(!QApplication::widgetAt(nowhere), "a window where nothing should be");
	QVERIFY(node.drag_tears_out(nullptr, nowhere));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A set dropped on a deck that plays is opened as "load" opens it, a
 * player on that deck, the other playing on: no tune to cut to, it was
 * handed to the cut's search for a next part, which said it could not be
 * played and left the deck as it was.
 */
void embed_test::a_set_dropped_on_a_playing_deck_opens_as_loaded() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	std::vector<snurra_tile_state> states;
	QStringList paths;
	for (int i = 0; i < 2; ++i) {
		paths << dir.filePath(QStringLiteral("%1.wav").arg(i));
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 8));
		snurra_tile_state state;
		state.source = paths.last();
		state.duration_us = 8000000;
		state.row = i;
		states.push_back(state);
	}
	const QString set = dir.filePath(QStringLiteral("evening.snurraset"));
	QVERIFY(snurra_write_set(set, states, snurra_master_settings{}, nullptr));
	snurra_dj dj;
	dj.resize(1200, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = paths[0];
	QVERIFY(dj.load(0, media));
	QWidget *deck_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *one = deck_a->findChild<snurra_tile *>();
	QVERIFY(one);
	one->set_playing(true);
	QSignalSpy failed(&dj, &snurra_dj::failed);
	QMimeData mime;
	mime.setUrls({ QUrl::fromLocalFile(set) });
	QVERIFY(dropped_as(deck_a, deck_a->rect().center(), &mime) != Qt::IgnoreAction);
	for (QMessageBox *box : dj.findChildren<QMessageBox *>()) box->close();
	QTRY_VERIFY_WITH_TIMEOUT([&] {
		for (snurra_tile *tile : deck_a->findChildren<snurra_tile *>())
			if (tile != one && tile->state().player.size() == 2) return true;
		return false;
	}(), 5000);
	QCOMPARE(failed.count(), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The cue, a DJ's (the holder's simplified Traktor): paused at 2 s, the
 * cue button sets it there; played on, the button goes back to 2 s and
 * stops; a handover keeps it.
 */
void embed_test::the_cue_is_set_paused_and_returned_to_playing() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("cue.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 20, [](int) { return 1000; }));
	file.close();
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_COMPARE_WITH_TIMEOUT(deck->state().duration_us, qint64(20000000), 3000);
	QToolButton *cue = deck->findChild<QToolButton *>(QStringLiteral("snurra-cue"));
	QVERIFY(cue);
	QCOMPARE(deck->cue_us(), qint64(-1));
	deck->seek_by(2000000);
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(deck->state().position_us - 2000000) < 20000, 2000);
	cue->click();
	QVERIFY2(qAbs(deck->cue_us() - 2000000) < 20000, qPrintable(QString::number(deck->cue_us())));
	deck->set_playing(true);
	QTest::qWait(700);
	QVERIFY(deck->state().position_us > 2400000);
	cue->click();
	QVERIFY2(!deck->playing(), "the cue did not stop it");
	QTRY_VERIFY_WITH_TIMEOUT(qAbs(deck->state().position_us - deck->cue_us()) < 20000, 2000);

#ifdef CONFIG_SNURRA_EQ_LINE
	/* The EQ's dials: the low one down to the kill, a step short of it
	 * -22 dB, kept by a handover, put back by a double-click. */
	QWidget *eq = deck->findChild<QWidget *>(QStringLiteral("snurra-eq"));
	QVERIFY(eq);
	/* The EQ line: a band pulled to the bottom is killed, to the top
	 * +6 dB; one stroke from the low band's bottom across to the high
	 * band's middle draws all three, the mid taking the height it was
	 * crossed at. */
	const int w = eq->width(), h = eq->height();
	auto at = [w, h](int band, int step) {   /* -12 the bottom, 12 the top */
		return QPoint(int((band + 0.5) * w / 3), int(std::lround(2.5 + (12 - step) / 24.0 * (h - 5))));
	};
	auto move_to = [eq](QPoint to) {
		QMouseEvent moved(QEvent::MouseMove, to, eq->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(eq, &moved);
	};
	QCOMPARE(deck->state().eq.part_db(0), 0.0f);
	QTest::mousePress(eq, Qt::LeftButton, Qt::NoModifier, at(0, 12));
	QCOMPARE(deck->state().eq.part_db(0), 6.0f);
	QCOMPARE(deck->state().eq.part_db(1), 0.0f);   /* the others untouched */
	move_to(at(0, -12));
	QCOMPARE(deck->state().eq.part_db(0), SNURRA_EQ_KILL);
	move_to(at(2, 0));   /* across the mid, at the middle */
	QCOMPARE(deck->state().eq.part_db(1), 0.0f);
	QCOMPARE(deck->state().eq.part_db(2), 0.0f);
	move_to(at(2, -6));
	QCOMPARE(deck->state().eq.part_db(2), -12.0f);
	QTest::mouseRelease(eq, Qt::LeftButton, Qt::NoModifier, at(2, -6));
	move_to(at(2, 12));   /* not held: nothing */
	QCOMPARE(deck->state().eq.part_db(2), -12.0f);
	/* A stroke skips no band: low to high in one move, the mid too. */
	QTest::mousePress(eq, Qt::LeftButton, Qt::NoModifier, at(0, 6));
	move_to(at(2, 6));
	QCOMPARE(deck->state().eq.part_db(1), 3.0f);
	QCOMPARE(deck->state().eq.part_db(2), 3.0f);
	QTest::mouseRelease(eq, Qt::LeftButton, Qt::NoModifier, at(2, 6));
	/* Drawn band by band, each keeps its own height: low down, mid
	 * flat, high up -- moving on into the next does not take the last
	 * with it. */
	QTest::mousePress(eq, Qt::LeftButton, Qt::NoModifier, at(0, -4));
	move_to(at(1, 0));
	move_to(at(2, 4));
	QTest::mouseRelease(eq, Qt::LeftButton, Qt::NoModifier, at(2, 4));
	QCOMPARE(deck->state().eq.part_db(0), -8.0f);
	QCOMPARE(deck->state().eq.part_db(1), 0.0f);
	QCOMPARE(deck->state().eq.part_db(2), 2.0f);
	deck->set_eq(3, 3, 3);
	QTest::mouseDClick(eq, Qt::LeftButton, Qt::NoModifier, at(1, 6));
	QCOMPARE(deck->state().eq.part_db(1), 0.0f);
	QCOMPARE(deck->state().eq.part_db(0), 3.0f);
	QTest::mousePress(eq, Qt::LeftButton, Qt::NoModifier, at(0, -12));
	QTest::mouseRelease(eq, Qt::LeftButton, Qt::NoModifier, at(0, -12));
	QCOMPARE(deck->state().eq.part_db(0), SNURRA_EQ_KILL);
	/* And a step short of the bottom is -22 dB. */
	deck->set_eq(-22, 0, 0);
	QCOMPARE(deck->state().eq.part_db(0), -22.0f);
	deck->set_eq(SNURRA_EQ_KILL, 3, 3);

	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << deck->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.cue_us, deck->cue_us());
	QCOMPARE(back.eq.part_db(0), SNURRA_EQ_KILL);
	QTest::mouseDClick(eq, Qt::LeftButton, Qt::NoModifier, at(0, 0));
	QCOMPARE(deck->state().eq.part_db(0), 0.0f);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#endif
}

/*
 * The EQ line split (project.md sec 4, The EQ): five bands set on the
 * tile, the sub killed, are drawn as the isolator does them -- the line
 * at the bottom under the sub, on the middle at 1 kHz, and partway down
 * on the slope at 125 Hz where they cross and just below it, not a step; a press sets the
 * band under it alone; a double-click on a split joins the two bands
 * there, the lower's height taken; the menu splits it into twelve; and a
 * slope drawn inside one band splits it.
 */
void embed_test::the_eq_line_draws_its_slopes_and_splits() {
#ifdef CONFIG_SNURRA_EQ_LINE
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	dj.resize(900, 600);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	/* Beside the mixer the drawn EQ is opened by hand (2026-11-25). */
	deck->set_eq_open(true);
	QTest::qWait(50);
	QWidget *line = deck->findChild<QWidget *>(QStringLiteral("snurra-eq"));
	QVERIFY(line && line->width() > 100);
	snurra_eq five;
	five.set_layout(snurra_eq::FIVE);
	five.set_band(0, SNURRA_EQ_KILL);
	five.set_band(4, -6.0f);   /* above 8 kHz: not flat beside 4 to 8, so kept apart */
	deck->set_eq(five);
	QCOMPARE(deck->state().eq.bands(), 5);
	const int w = line->width(), h = line->height();
	auto x_of = [w](double hz) { return int(std::lround(snurra_eq_fraction_of(hz) * w)); };
	/* Where the line is drawn in a column: the rows in the highlight's
	 * colour, averaged; -1 for none. */
	const QImage drawn = line->grab().toImage();
	const QColor ink = line->palette().color(QPalette::Highlight);
	auto row_at = [&](int x) {
		double rows = 0;
		int found = 0;
		const qreal ratio = drawn.devicePixelRatio();
		for (int y = 0; y < drawn.height(); ++y) {
			const QColor at = drawn.pixelColor(int(x * ratio), y);
			if (std::abs(at.red() - ink.red()) + std::abs(at.green() - ink.green()) + std::abs(at.blue() - ink.blue()) < 60) {
				rows += y / ratio;
				++found;
			}
		}
		return found ? rows / found : -1.0;
	};
	const double sub = row_at(x_of(45)), crossing = row_at(x_of(125)), flat = row_at(x_of(1000));
	qInfo("the line at 45 Hz row %.1f, at 125 Hz %.1f, at 1 kHz %.1f, of %d", sub, crossing, flat, h);
	QVERIFY2(sub > h * 0.85, "the killed sub not drawn at the bottom");
	QVERIFY2(std::abs(flat - h / 2.0) < h * 0.1, "the flat band not drawn on the middle");
	QVERIFY2(crossing > flat + h * 0.05 && crossing < sub - h * 0.05, "no slope where the bands cross");
	/* Inside the sub, a sixth of an octave from its split: a step would
	 * be at the bottom already, the crossover's slope is not yet. */
	const double near = row_at(x_of(105));
	qInfo("at 105 Hz row %.1f", near);
	QVERIFY2(near < sub - h * 0.1, "drawn as a step, not the crossover's slope");

	/* A press at the top of the band from 125 to 250 Hz: that band +6
	 * dB, the sub still killed, the mid still flat. */
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(175), 3));
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(175), 3));
	QCOMPARE(deck->state().eq.band_level(1), 6.0f);
	QCOMPARE(deck->state().eq.band_level(0), SNURRA_EQ_KILL);
	QCOMPARE(deck->state().eq.band_level(2), 0.0f);
	/* Hovered, it says which band and how loud. */
	QHelpEvent hovered(QEvent::ToolTip, QPoint(x_of(175), h / 2), line->mapToGlobal(QPoint(x_of(175), h / 2)));
	QCoreApplication::sendEvent(line, &hovered);
	QVERIFY2(QToolTip::text().startsWith(QStringLiteral("125 Hz to 250 Hz: +6.0 dB")), qPrintable(QToolTip::text()));
	QHelpEvent below(QEvent::ToolTip, QPoint(x_of(45), h / 2), line->mapToGlobal(QPoint(x_of(45), h / 2)));
	QCoreApplication::sendEvent(line, &below);
	QVERIFY2(QToolTip::text().startsWith(QStringLiteral("below 125 Hz: killed")), qPrintable(QToolTip::text()));
	QToolTip::hideText();
	/* Joined at 125 Hz: four bands, the joined one killed as the sub was. */
	QTest::mouseDClick(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(125), h / 2));
	QCOMPARE(deck->state().eq.bands(), 4);
	QCOMPARE(deck->state().eq.band_level(0), SNURRA_EQ_KILL);
	QCOMPARE(deck->state().eq.level(3), SNURRA_EQ_KILL);   /* up to 250 Hz */
	/* The parts' own splits are not joined: at 250 Hz, still four. */
	QTest::mouseDClick(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(250), h / 2));
	QCOMPARE(deck->state().eq.bands(), 4);
	/* The menu: twelve bands. */
	QTimer::singleShot(200, [] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		for (QAction *action : menu->actions())
			if (action->text().startsWith(QLatin1String("12"))) action->trigger();
		menu->close();
	});
	QContextMenuEvent asked(QContextMenuEvent::Mouse, QPoint(w / 2, h / 2), line->mapToGlobal(QPoint(w / 2, h / 2)));
	QCoreApplication::sendEvent(line, &asked);
	QCOMPARE(deck->state().eq.bands(), 12);
	QCOMPARE(deck->state().eq.level(0), SNURRA_EQ_KILL);   /* each band its middle's height */

	/* Drawn into more bands: three, and a stroke inside the mid from
	 * 400 Hz on the middle to 2.5 kHz at +4 dB splits it at 1 kHz, each
	 * half as drawn; on inside the upper half, from 1.2 kHz at +4 to 3.5
	 * kHz at -8, it splits again at 2 kHz. Pulled straight up, a band
	 * does not split. */
	deck->set_eq(snurra_eq{});
	QCOMPARE(deck->state().eq.bands(), 3);
	auto y_of = [h](int step) { return int(std::lround(2.5 + (12 - step) / 24.0 * (h - 5))); };
	auto move_to = [line](QPoint to) {
		QMouseEvent moved(QEvent::MouseMove, to, line->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(line, &moved);
	};
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(600), y_of(0)));
	move_to(QPoint(x_of(600), y_of(8)));
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(600), y_of(8)));
	QCOMPARE(deck->state().eq.bands(), 3);
	QCOMPARE(deck->state().eq.band_level(1), 4.0f);
	QCOMPARE(deck->state().eq.part_db(1), 4.0f);   /* three bands: the knobs */
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(400), y_of(0)));
	move_to(QPoint(x_of(2500), y_of(8)));
	QCOMPARE(deck->state().eq.bands(), 4);
	QCOMPARE(deck->state().eq.band_level(1), 0.0f);   /* 250 Hz to 1 kHz */
	QCOMPARE(deck->state().eq.band_level(2), 4.0f);   /* 1 to 4 kHz */
	move_to(QPoint(x_of(1200), y_of(8)));
	move_to(QPoint(x_of(3500), y_of(-4)));
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(3500), y_of(-4)));
	QCOMPARE(deck->state().eq.bands(), 5);
	QCOMPARE(deck->state().eq.band_level(2), 4.0f);   /* 1 to 2 kHz */
	QCOMPARE(deck->state().eq.band_level(3), -8.0f);  /* 2 to 4 kHz */
	QCOMPARE(deck->state().eq.band_level(0), 0.0f);   /* the low untouched */

	/* The mid knob -- a controller's -- moves the mid's three bands
	 * whole: killed, all three; back to 0, the shape as it was. */
	deck->set_eq(0, SNURRA_EQ_KILL, 0);
	for (int band = 1; band <= 3; ++band) QCOMPARE(deck->state().eq.band_level(band), SNURRA_EQ_KILL);
	QCOMPARE(deck->state().eq.band_level(0), 0.0f);
	deck->set_eq(0, 0, 0);
	QCOMPARE(deck->state().eq.bands(), 5);
	QCOMPARE(deck->state().eq.band_level(1), -4.0f);
	QCOMPARE(deck->state().eq.band_level(2), 0.0f);
	QCOMPARE(deck->state().eq.band_level(3), -12.0f);
	deck->set_eq(0, 2, 0);   /* up 2 dB: each band up 2 */
	QCOMPARE(deck->state().eq.band_level(1), -2.0f);
	QCOMPARE(deck->state().eq.band_level(3), -10.0f);
	deck->set_eq(0, 0, 0);

	/* Drawn back near 0 dB, neighbours join when let go: 2 to 4 kHz to
	 * 0 beside 1 to 2 kHz at 0, one band; then 250 Hz to 1 kHz to +0.5,
	 * and the mid is one band again, its knob the height. */
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(3000), y_of(0)));
	QCOMPARE(deck->state().eq.bands(), 5);   /* held: not yet */
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(3000), y_of(0)));
	QCOMPARE(deck->state().eq.bands(), 4);
	QCOMPARE(deck->state().eq.band_level(1), -4.0f);
	QTest::mousePress(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(500), y_of(1)));
	QTest::mouseRelease(line, Qt::LeftButton, Qt::NoModifier, QPoint(x_of(500), y_of(1)));
	QCOMPARE(deck->state().eq.bands(), 3);
	QVERIFY(std::abs(deck->state().eq.part_db(1) - 0.25f) < 0.01f);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without the drawn EQ (CONFIG_SNURRA_EQ_LINE)");
#endif
}

/*
 * The decks share the width alike (project.md sec 3f): on a phone's 412
 * wide, deck A loaded beside an empty deck B gets half, not what an empty
 * deck's words leave it -- seen on the API 36 emulator, a quarter, the EQ
 * line cut off after its low band.
 */
void embed_test::decks_share_a_phones_width() {
#ifdef CONFIG_SNURRA_DJ
	snurra_dj dj;
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	dj.resize(412, 892);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QTest::qWait(100);
	QWidget *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	QWidget *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
	QVERIFY(a && b);
	qInfo("deck A %d wide, deck B %d", a->width(), b->width());
	QVERIFY2(std::abs(a->width() - b->width()) <= 2, qPrintable(QStringLiteral("A %1, B %2").arg(a->width()).arg(b->width())));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Beat grids kept (beats.h): a 120 BPM kick analysed once is kept in the
 * cache -- this run's own, $SNURRA_CACHE -- given again at once and at
 * another rate, shown as its BPM in the library, and found again only
 * when the file changes.
 */
void embed_test::a_beat_found_once_is_kept_and_shown() {
	QTemporaryDir dir;
	const QString path = kick_file(dir, QStringLiteral("kick.wav"), 120, 0.1);
	snurra_beat_grid kept;
	QVERIFY2(!snurra_cached_beats(path, -1, 48000, kept), "a grid kept before any was found");
	auto analyse = [&path](snurra_beat_grid &grid) {
		std::atomic<bool> done{ false };
		QElapsedTimer took;
		took.start();
		snurra_beats beats(path, 48000, [&](const snurra_beat_grid &found) {
			grid = found;
			done = true;
		});
		while (!done && took.elapsed() < 20000) QTest::qWait(1);
		return took.elapsed();
	};
	snurra_beat_grid first;
	const qint64 first_ms = analyse(first);
	QVERIFY(first.valid());
	QVERIFY(snurra_cached_beats(path, -1, 48000, kept));
	QCOMPARE(kept.period, first.period);
	QCOMPARE(kept.first, first.first);
	QVERIFY(first.loudness_known && kept.loudness_known);
	QVERIFY(std::abs(kept.loudness - first.loudness) < 0.01);
	QVERIFY(std::abs(kept.peak - first.peak) < 0.001);
	/* Kept, it is what is given, not found again: a grid kept on purpose
	 * unlike the file's own comes back as it was kept. */
	snurra_beat_grid planted = first;
	planted.period = first.period * 1.5;
	snurra_cache_beats(path, -1, planted);
	snurra_beat_grid again;
	const qint64 again_ms = analyse(again);
	qInfo("found in %lld ms, then kept in %lld ms", first_ms, again_ms);
	QVERIFY2(again.period == planted.period, "the kept grid was not used");
	snurra_cache_beats(path, -1, first);
	snurra_beat_grid slower;
	QVERIFY(snurra_cached_beats(path, -1, 44100, slower));
	QVERIFY(qAbs(slower.bpm() - first.bpm()) < 1e-6);
	/* Its tempo kept by an older version of the tempo's reading -- before
	 * the dotted check, which turned 88 into 132 -- it is not given, but
	 * found again. */
	{
		QSettings ini(qEnvironmentVariable("SNURRA_CACHE") + QStringLiteral("/beats.ini"), QSettings::IniFormat);
		int aged = 0;
		for (const QString &key : ini.allKeys()) {
			QString value = ini.value(key).toString();
			const QStringList fields = value.split(QLatin1Char(' '));
			if (fields.size() > 2 && fields.at(2).startsWith(QLatin1Char('t'))) {
				QStringList older = fields;
				older[2] = QStringLiteral("t%1").arg(fields.at(2).mid(1).toInt() + 1000);
				ini.setValue(key, older.join(QLatin1Char(' ')));
				++aged;
			}
		}
		ini.sync();
		QVERIFY(aged > 0);
	}
	QVERIFY2(!snurra_cached_beats(path, -1, 48000, kept), "a grid an older analysis kept was given");
	snurra_cache_beats(path, -1, first);

	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	QTRY_COMPARE_WITH_TIMEOUT(model->index(0, 2).data().toString(), QString::number(first.bpm(), 'f', 1), 5000);

	/* Changed, the file is found again. */
	QFile file(path);
	QVERIFY(file.open(QIODevice::Append));
	file.write(QByteArray(4, '\0'));
	file.close();
	QVERIFY2(!snurra_cached_beats(path, -1, 48000, kept), "a changed file's old grid was given");
}

/*
 * The key (beats.h) in the library: a held C major chord and a bare kick.
 * Asked, the chord gets 8B C and the kick, with no key, none; sorted by
 * Key, the one with none is last whichever way.
 */
void embed_test::the_library_shows_each_tunes_key() {
	QTemporaryDir dir;
	const QString kick = kick_file(dir, QStringLiteral("a kick.wav"), 120, 0.1);
	const QString chord = dir.filePath(QStringLiteral("b chord.wav"));
	QFile file(chord);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 12, [](int i) {
		double v = 0;
		for (int midi : { 48, 60, 64, 67 })
			v += std::sin(2 * M_PI * 440 * std::pow(2.0, (midi - 69) / 12.0) * i / 48000.0);
		return int(5000 * v);
	}));
	file.close();
	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QCOMPARE(model->headerData(3, Qt::Horizontal).toString(), QStringLiteral("Key"));
	auto key_of = [&](const QString &path) { return model->index(int(library.shown().indexOf(path)), 3).data().toString(); };
	QLabel *status = library.findChild<QLabel *>(QStringLiteral("snurra-library-status"));
	library.findChild<QPushButton *>(QStringLiteral("snurra-find-tempos"))->click();
	/* Said as it goes and when done: a press looked like nothing (2026-12-13). */
	QVERIFY2(status->text().contains(QLatin1String("Scanning 2 tune(s) in full")), qPrintable(status->text()));
	QTRY_VERIFY_WITH_TIMEOUT(!library.finding_tempos(), 20000);
	QCOMPARE(key_of(chord), QStringLiteral("8B C"));
	QVERIFY(key_of(kick).isEmpty());
	QVERIFY2(status->text().contains(QLatin1String("of 2 tune(s)")) && status->text().startsWith(QLatin1String("A tempo or key found for 2")),
	         qPrintable(status->text()));
	view->sortByColumn(3, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ chord, kick }));
	view->sortByColumn(3, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ chord, kick }));
}

/*
 * The catchiness meter (beats.h) in the library: two tunes whose readings
 * are kept -- one that comes back, its hook first at 0:08, a clear beat,
 * in a key, its words sung twice (an LRC beside it); one that does not.
 * The Catchy column has each's number, sorts by it, and says the parts
 * and the hook in its tooltip; a deck playing the first goes to its hook
 * from the jump menu's "To the hook".
 */
void embed_test::the_library_shows_how_catchy_and_a_deck_jumps_to_its_hook() {
	QTemporaryDir dir;
	const QString catchy = dir.filePath(QStringLiteral("a catchy.wav"));
	const QString plain = dir.filePath(QStringLiteral("b plain.wav"));
	for (const QString &path : { catchy, plain }) {
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 20, [](int i) { return int(4000 * std::sin(2 * M_PI * 220 * i / 48000.0)); }));
	}
	{
		QFile lyrics(dir.filePath(QStringLiteral("a catchy.lrc")));
		QVERIFY(lyrics.open(QIODevice::WriteOnly));
		lyrics.write("[00:01.00]Get up, stand up\n[00:04.00]a verse\n[00:08.00]get up stand up!\n");
	}
	snurra_beat_grid comes_back{ 24000, 0, 12, 48000 };
	comes_back.key = 0;
	comes_back.key_fit = 0.9;
	comes_back.repeat = 0.8f;
	comes_back.hook = 1;
	comes_back.hook_at = 8 * 48000;
	comes_back.pulse = 12;
	snurra_beat_grid does_not{ 24000, 0, 3, 48000 };
	does_not.repeat = 0.1f;
	does_not.hook = 0;
	does_not.pulse = 3;
	does_not.key = 0;
	does_not.key_fit = 0.3;
	snurra_cache_beats(catchy, -1, comes_back);
	snurra_cache_beats(plain, -1, does_not);
	snurra_cache_voice(catchy, 0.4);
	const int high = snurra_catchiness(comes_back, 2.0 / 3, nullptr, 0.4);
	const int low = snurra_catchiness(does_not);
	QVERIFY2(high > low, qPrintable(QStringLiteral("%1 %2").arg(high).arg(low)));
	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QTreeView *view = library.findChild<QTreeView *>();
	QAbstractItemModel *model = view->model();
	QCOMPARE(model->headerData(5, Qt::Horizontal).toString(), QStringLiteral("Catchy"));
	auto cell = [&](const QString &path) { return model->index(int(library.shown().indexOf(path)), 5); };
	/* The first's voice known, kept: a sure number; the second's not. */
	QTRY_COMPARE_WITH_TIMEOUT(cell(catchy).data().toString(), QString::number(high), 5000);
	QCOMPARE(cell(plain).data().toString(), QString::number(low) + QLatin1Char('?'));
	QVERIFY(cell(plain).data(Qt::ToolTipRole).toString().contains(QLatin1String("separated into stems")));
	const QString said = cell(catchy).data(Qt::ToolTipRole).toString();
	QVERIFY2(said.contains(QLatin1String("its words come back 67")) && said.contains(QLatin1String("the hook first at 0:08")), qPrintable(said));
	view->sortByColumn(5, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ catchy, plain }));
	view->sortByColumn(5, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ plain, catchy }));
	/* A deck playing it: its hook, and the jump menu's way there. */
	snurra_engine engine(QStringLiteral("null"), nullptr);
	snurra_tile_state state = placed(catchy, 0, 0);
	state.duration_us = 20000000;   /* placed()'s four seconds would bound the seek */
	snurra_deck *deck = engine.add(snurra_tile::start_for(state, engine.rate()));
	QVERIFY(deck);
	auto tile = std::make_unique<snurra_tile>(state, deck);
	tile->resize(600, 200);
	tile->show();
	QTRY_VERIFY_WITH_TIMEOUT(tile->beats().valid() && tile->deck()->length() > 0, 10000);
	QCOMPARE(tile->hook_us(), qint64(8000000));
	tile->to_hook();
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(double(tile->frame_now()) / tile->deck()->rate() - 8) < 0.1,
	                          qPrintable(QStringLiteral("at %1 s").arg(double(tile->frame_now()) / tile->deck()->rate())), 5000);
	tile.reset();
	engine.retire(deck);
}

/*
 * A track whose key moves (beats.h, key_parts): a deck says the key where
 * it is -- C before ten seconds, E after -- and matches another's by it.
 */
/*
 * A track whose sound moves (scan_steps.h, snurra_sound_parts): a deck
 * tells the year and the genre the scan heard where it is -- 1975 and
 * Disco before ten seconds, 2005 and House after -- and the whole's where
 * the scan found it one throughout.
 */
void embed_test::a_tile_says_the_year_and_genre_of_the_part_it_plays() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("moving.wav")), still = dir.filePath(QStringLiteral("still.wav"));
	for (const QString &one : { path, still }) {
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(20 * 48000));
		file.close();
		snurra_beat_grid grid;
		grid.rate = 48000;
		grid.period = 24000;
		grid.complete = true;
		snurra_cache_beats(one, -1, grid);
		snurra_scans scans;
		QJsonObject year{ { QStringLiteral("year"), 1990 }, { QStringLiteral("spread"), 9 } }, genre{ { QStringLiteral("genre"), QStringLiteral("Funk") }, { QStringLiteral("sure"), 0.5 } };
		if (one == path) {
			year.insert(QStringLiteral("parts"), QJsonArray{ QJsonArray{ 0, 1975, 8 }, QJsonArray{ 10, 2005, 6 } });
			genre.insert(QStringLiteral("parts"), QJsonArray{ QJsonObject{ { QStringLiteral("from"), 0 }, { QStringLiteral("genre"), QStringLiteral("Disco") } },
			                                                  QJsonObject{ { QStringLiteral("from"), 10 }, { QStringLiteral("genre"), QStringLiteral("House") } } });
		}
		scans.insert(QStringLiteral("year"), { SNURRA_SCAN_FULL, SNURRA_YEAR_VERSION, QString(), year });
		scans.insert(QStringLiteral("genre"), { SNURRA_SCAN_FULL, SNURRA_GENRE_VERSION, QString(), genre });
		snurra_keep_scans(one, scans);
	}
	snurra_node nodes[3];
	snurra_tile *tiles[3] = {};
	for (int i = 0; i < 3; ++i) {
		snurra_tile_state state;
		state.source = i == 2 ? still : path;
		state.duration_us = 20000000;
		state.position_us = i == 0 ? 2000000 : 12000000;
		state.controls = true;
		state.sampled_at_us = snurra_clock_us();
		tiles[i] = nodes[i].add_tile(state);
		QTRY_VERIFY_WITH_TIMEOUT(tiles[i]->deck()->length() > 0 && tiles[i]->sound_parts().year > 0, 5000);
	}
	QCOMPARE(tiles[0]->year_here().year, 1975);
	QCOMPARE(tiles[0]->genre_here().genre, QStringLiteral("Disco"));
	QCOMPARE(tiles[1]->year_here().year, 2005);
	QCOMPARE(tiles[1]->genre_here().genre, QStringLiteral("House"));
	QCOMPARE(tiles[2]->year_here().year, 1990);
	QCOMPARE(tiles[2]->genre_here().genre, QStringLiteral("Funk"));
	QLabel *early = nodes[0].findChild<QLabel *>(QStringLiteral("snurra-beat")), *late = nodes[1].findChild<QLabel *>(QStringLiteral("snurra-beat")),
	       *whole = nodes[2].findChild<QLabel *>(QStringLiteral("snurra-beat"));
	QVERIFY(early && late && whole);
	QTRY_VERIFY2(early->toolTip().contains(QStringLiteral("Sounds like music of 1975 here")) && early->toolTip().contains(QStringLiteral("Sounds like Disco here")), qPrintable(early->toolTip()));
	QTRY_VERIFY2(late->toolTip().contains(QStringLiteral("Sounds like music of 2005 here")) && late->toolTip().contains(QStringLiteral("Sounds like House here")), qPrintable(late->toolTip()));
	QTRY_VERIFY2(whole->toolTip().contains(QStringLiteral("Sounds like music of 1990,")) && whole->toolTip().contains(QStringLiteral("Sounds like Funk (")), qPrintable(whole->toolTip()));
}

void embed_test::a_tile_says_the_key_of_the_part_it_plays() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("moving.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(20 * 48000));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.key = 0;
	grid.key_parts = { { 0, 0 }, { 10.0 * 48000, 4 } };
	/* Kept for the file, so the deck finds it there and no other. */
	snurra_cache_beats(path, -1, grid);
	snurra_node nodes[2];
	snurra_tile *tiles[2] = {};
	for (int i = 0; i < 2; ++i) {
		snurra_tile_state state;
		state.source = path;
		state.duration_us = 20000000;
		state.position_us = i == 0 ? 2000000 : 12000000;
		state.controls = true;
		state.sampled_at_us = snurra_clock_us();
		tiles[i] = nodes[i].add_tile(state);
		QTRY_VERIFY_WITH_TIMEOUT(tiles[i]->deck()->length() > 0 && tiles[i]->beats().valid(), 5000);
		QCOMPARE(int(tiles[i]->beats().key_parts.size()), 2);
	}
	QLabel *early = nodes[0].findChild<QLabel *>(QStringLiteral("snurra-beat")), *late = nodes[1].findChild<QLabel *>(QStringLiteral("snurra-beat"));
	QVERIFY(early && late);
	QTRY_COMPARE(tiles[1]->key_here(), 4);
	QCOMPARE(tiles[0]->key_here(), 0);
	QCOMPARE(early->text(), QStringLiteral("120.0 BPM 8B"));
	QTRY_COMPARE(late->text(), QStringLiteral("120.0 BPM 12B"));
	/* Matched to the other where each is: E is four semitones over C. */
	QVERIFY(tiles[0]->match_key_of(tiles[1]));
	QCOMPARE(tiles[0]->key_heard(), 4);
}

/*
 * A tile's beat and key as heard (a DJ deck's head): 120 BPM in A minor,
 * at +6 % without key lock 127.2 BPM and a semitone up, Bb minor (3A);
 * with key lock the key stays 8A, and moves only by the key knob.
 */
void embed_test::a_tile_says_its_beat_and_key_as_heard() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_tile *tile = node.add_tile(state);
	QLabel *said = node.findChild<QLabel *>(QStringLiteral("snurra-beat"));
	QVERIFY(said);
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.key = 21;
	tile->set_beats(grid);
	QCOMPARE(said->text(), QStringLiteral("120.0 BPM 8A"));
	QCOMPARE(tile->deck()->trim(), 1.0f);   /* no loudness known: untouched */
	/* A tune mastered at -8 LUFS is cut 6 dB to -14 -- on by default, the
	 * key absent; with the match set off (as the test main sets it for the
	 * rest), left as it is. */
	{
		snurra_beat_grid loud = grid;
		loud.loudness_known = true;
		loud.loudness = -8;
		loud.peak = 1;
		QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
		const QVariant was = settings.value(QStringLiteral("loudness/match"));
		settings.remove(QStringLiteral("loudness/match"));
		tile->set_beats(loud);
		QVERIFY(std::abs(20 * std::log10(tile->deck()->trim()) + 6) < 0.01);
		settings.setValue(QStringLiteral("loudness/match"), false);
		tile->set_beats(loud);
		QCOMPARE(tile->deck()->trim(), 1.0f);
		if (was.isValid()) settings.setValue(QStringLiteral("loudness/match"), was);
		tile->set_beats(grid);
	}
	/* Without key lock -- on by default since 2026-11-25 -- the tempo
	 * carries the key. */
	tile->set_key_lock(false);
	tile->set_tempo(1.06f);
	QCOMPARE(said->text(), QStringLiteral("127.2 BPM 3A"));
	QCOMPARE(said->toolTip(), QStringLiteral("Key 3A Bbm as heard"));
	tile->set_key_lock(true);
	QCOMPARE(said->text(), QStringLiteral("127.2 BPM 8A"));

	/* The key knob: two semitones up is B minor, kept by a handover, put
	 * back by a double-click. */
	QDial *knob = node.findChild<QDial *>(QStringLiteral("snurra-key-shift"));
	QVERIFY(knob);
	knob->setValue(2);
	QCOMPARE(tile->state().key_shift, 2);
	QCOMPARE(said->text(), QStringLiteral("127.2 BPM 10A"));
	QByteArray bytes;
	QDataStream out(&bytes, QIODevice::WriteOnly);
	out << tile->state();
	snurra_tile_state back;
	QDataStream in(bytes);
	in >> back;
	QCOMPARE(back.key_shift, 2);
	QCOMPARE(back.eq.part_db(0), 0.0f);
	QTest::mouseDClick(knob, Qt::LeftButton);
	QCOMPARE(tile->state().key_shift, 0);
	QCOMPARE(said->text(), QStringLiteral("127.2 BPM 8A"));

	/* Turned as a mixer's knob on a screen: held, then up or down, a step
	 * every half line -- wherever the press began. A press at its left
	 * edge, where a dial's angle would read most of the way down, moves
	 * nothing; three steps up is 3, five down from there -2; after the
	 * release a move turns nothing. */
	const int step = std::max(4, knob->fontMetrics().height() / 2);
	const QPoint left(1, knob->height() / 2);
	QTest::mousePress(knob, Qt::LeftButton, Qt::NoModifier, left);
	QCOMPARE(tile->state().key_shift, 0);
	auto move_to = [knob](QPoint at) {
		QMouseEvent moved(QEvent::MouseMove, at, knob->mapToGlobal(at), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(knob, &moved);
	};
	move_to(left - QPoint(0, 3 * step + 1));
	QCOMPARE(tile->state().key_shift, 3);
	move_to(left + QPoint(0, 2 * step + 1));
	QCOMPARE(tile->state().key_shift, -2);
	QTest::mouseRelease(knob, Qt::LeftButton, Qt::NoModifier, left + QPoint(0, 2 * step + 1));
	move_to(left - QPoint(0, 10 * step));
	QCOMPARE(tile->state().key_shift, -2);
	/* And it stops at its ends. */
	QTest::mousePress(knob, Qt::LeftButton, Qt::NoModifier, left);
	move_to(left - QPoint(0, 100 * step));
	QCOMPARE(tile->state().key_shift, 12);
	QTest::mouseRelease(knob, Qt::LeftButton, Qt::NoModifier, left - QPoint(0, 100 * step));
	QTest::mouseDClick(knob, Qt::LeftButton);
	QCOMPARE(tile->state().key_shift, 0);
}

/*
 * A beat loop (a DJ's): on a deck playing at 240 BPM, 4 bars are 4 s.
 * Looped from the beat just played, it never passes the loop's end, goes
 * round at least twice in 10 s, and stands where an unbroken count round
 * the loop says -- each way back seamless, as the jumps are. Off, it
 * plays on past the end. In a window it is not offered.
 */
void embed_test::a_beat_loop_plays_its_bars_again_seamlessly() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 40, [](int) { return 1000; }));
	file.close();
	/* Its grid kept before it is loaded, so the analysis hands back this one
	 * (a grid set after waiting it out was undone when it finished later). */
	snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 12000, 0, 10, 48000 });
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(deck->beats().period, 12000.0, 10000);
	deck->set_playing(true);
	QTest::qWait(1500);
	const int rate = deck->deck()->rate();
	const qint64 in_us = snurra_clock_us();
	const int64_t in = deck->deck()->position_at(in_us);
	deck->set_loop(true);
	QVERIFY(deck->looping());
	const int64_t from = in / 12000 * 12000;
	QCOMPARE(deck->loop_from(), from);
	QCOMPARE(deck->loop_to(), from + 192000);
	int64_t lowest = INT64_MAX, highest = 0;
	int rounds = 0;
	qint64 counted_at = -2000;
	int64_t last = in;
	QElapsedTimer looped;
	looped.start();
	while (looped.elapsed() < 10000) {
		QTest::qWait(20);
		const int64_t at = deck->frame_now();
		lowest = std::min(lowest, at);
		highest = std::max(highest, at);
		/* Once a pass: a seek asked shows its target until the deck takes
		 * it, then the old place until it is heard (deck.h), so the way
		 * back can read twice in a moment. */
		if (at < last - 96000 && looped.elapsed() - counted_at > 1000) {
			++rounds;
			counted_at = looped.elapsed();
		}
		last = at;
	}
	const qint64 out_us = snurra_clock_us();
	const int64_t at = deck->deck()->position_at(out_us);
	const int64_t counted = from + (in - from + snurra_us_to_frames(out_us - in_us, rate)) % 192000;
	const double off_ms = double(at - counted) * 1000 / rate;
	qInfo("looped %d times, between %lld and %lld of [%lld, %lld); %.1f ms off the count", rounds, (long long)lowest,
	      (long long)highest, (long long)from, (long long)(from + 192000), off_ms);
	QVERIFY(rounds >= 2 && rounds <= 3);
	QVERIFY2(highest < from + 192000 + 480, qPrintable(QString::number(highest - from - 192000)));
	QVERIFY(lowest >= from);
	QVERIFY2(std::abs(off_ms) < 5, qPrintable(QStringLiteral("%1 ms off").arg(off_ms)));
	deck->set_loop(false);
	QTRY_VERIFY_WITH_TIMEOUT(deck->frame_now() > from + 192000 + 4800, 6000);

	/* Its size: 4 beats, halved, doubled twice, said on the button; a loop
	 * halved behind where it plays is played inside it. */
	QToolButton *button = deck->findChild<QToolButton *>(QStringLiteral("snurra-loop"));
	QVERIFY(button);
	QCOMPARE(button->text(), QStringLiteral("loop 16"));
	deck->set_loop_size(2);
	deck->set_loop(true);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(48000));
	deck->change_loop(-1);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(24000));
	QCOMPARE(button->text(), QStringLiteral("loop 2"));
	QTest::qWait(1500);
	QVERIFY2(deck->frame_now() < deck->loop_to() + 480, qPrintable(QString::number(deck->frame_now() - deck->loop_to())));
	deck->change_loop(1);
	deck->change_loop(1);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(96000));
	QCOMPARE(deck->loop_size(), 3);
	QCOMPARE(button->text(), QStringLiteral("loop 8"));
	for (int i = 0; i < 12; ++i) deck->change_loop(-1);
	QCOMPARE(deck->loop_size(), snurra_tile::LOOP_SMALLEST);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(12000 / 32));
	QCOMPARE(button->text(), QStringLiteral("loop 1/32"));
	QCOMPARE(deck->deck()->kept_loop_to(), deck->loop_to());   /* the deck keeps it */
	deck->set_loop(false);
	/* By hand: the in on the nearest beat, the out a whole number of
	 * beats on. */
	deck->loop_in();
	const int64_t in_beat = deck->loop_in_frame();
	QCOMPARE(in_beat % 12000, int64_t(0));
	QCOMPARE(button->text(), QStringLiteral("loop in"));
	QTest::qWait(600);
	deck->loop_out();
	QVERIFY(deck->looping());
	QCOMPARE(deck->loop_from(), in_beat);
	QVERIFY((deck->loop_to() - in_beat) % 12000 == 0 && deck->loop_to() > in_beat);
	deck->set_loop(false);
	/* The smallest, 1/32 of a beat at 120 BPM, 15.6 ms, held by the deck
	 * itself (a quarter beat got away from the tick's seeks, tile.h),
	 * before and after a jump -- after which the deck's history holds it
	 * only from where the jump landed, and the tile brings it back once. */
	deck->set_beats(snurra_beat_grid{ 24000, 0, 10, 48000 });
	deck->set_loop_size(snurra_tile::LOOP_SMALLEST);
	deck->set_loop(true);
	QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(750));
	QCOMPARE(button->text(), QStringLiteral("loop 1/32"));
	QCOMPARE(deck->deck()->kept_loop_to(), deck->loop_to());
	for (int pass = 0; pass < 2; ++pass) {
		int64_t past = INT64_MIN;
		QElapsedTimer held;
		held.start();
		while (held.elapsed() < 2000) {
			QTest::qWait(5);
			if (held.elapsed() > 400) past = std::max(past, deck->frame_now() - deck->loop_to());
		}
		QVERIFY2(past < 480, qPrintable(QStringLiteral("pass %1: %2 frames past its end").arg(pass).arg(past)));
		if (pass == 0) {
			/* A jump takes the loop along, 16 beats on. */
			const int64_t was = deck->loop_from();
			deck->jump(1, false);
			QCOMPARE(deck->deck()->kept_loop_to(), deck->loop_to());   /* still the deck's: not taken for a seek out */
			QVERIFY(std::abs(deck->loop_from() - was - 16 * 24000) <= 1);
			QCOMPARE(deck->loop_to() - deck->loop_from(), int64_t(750));
		}
	}
	/* Sought out of by hand, it plays on there, the loop still on. */
	const int64_t left_end = deck->loop_to();
	deck->seek_by(10000000);
	QTest::qWait(800);
	QVERIFY(deck->looping());
	QCOMPARE(deck->deck()->kept_loop_to(), int64_t(0));   /* let be */
	QVERIFY2(deck->frame_now() > left_end + 8 * 48000, qPrintable(QString::number(deck->frame_now() - left_end)));
	deck->set_loop(false);
	/* The jump's size: a bar, said on its face, four bars large; and so
	 * many beats whatever the size. */
	deck->set_playing(false);
	QCOMPARE(deck->jump_step(false), QStringLiteral("4 bars"));
	deck->set_jump_size(2);
	QCOMPARE(deck->jump_step(false), QStringLiteral("1 bar"));
	QCOMPARE(deck->jump_step(true), QStringLiteral("4 bars"));
	QCOMPARE(deck->findChild<QToolButton *>(QStringLiteral("snurra-forward"))->text(), QStringLiteral("1 bar"));
	int64_t before = deck->frame_now();
	deck->jump(1, false);
	QTRY_VERIFY(std::abs(deck->frame_now() - before - 4 * 24000) <= 1);
	before = deck->frame_now();
	deck->jump_beats(-1, 0);
	QTRY_VERIFY(std::abs(deck->frame_now() - before + 24000) <= 1);
	deck->set_jump_size(99);
	QCOMPARE(deck->jump_size(), snurra_tile::JUMP_LARGEST);
	QCOMPARE(deck->jump_step(false), QStringLiteral("16 bars"));
	/* The grid moved by hand (paused, so where it is holds still): a
	 * beat here, 10 ms later, twice the BPM about the beat nearest; kept
	 * for the file, as a deck made later reads it. */
	const int64_t here = deck->frame_now();
	deck->beat_here();
	QCOMPARE(deck->beats().first, double(here % 24000));
	deck->move_beats(10);
	QCOMPARE(deck->beats().first, double((here + 480) % 24000));
	deck->scale_beats(2);
	QCOMPARE(deck->beats().period, 12000.0);
	QCOMPARE(deck->beats().first, double((here + 480) % 12000));
	snurra_beat_grid kept;
	QVERIFY(snurra_cached_beats(file.fileName(), -1, 48000, kept));
	QCOMPARE(kept.period, 12000.0);
	QCOMPARE(kept.first, double((here + 480) % 12000));
	deck->scale_beats(0.5);
	QCOMPARE(deck->beats().period, 24000.0);

	snurra_node node;
	snurra_tile *windowed = node.add_tile(placed(QStringLiteral("a"), 0, 0));
	windowed->set_loop(true);
	QVERIFY(!windowed->looping());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The KP3's sampler, on a drum pad: a deck's last beat, by its grid of a
 * beat every 24000 frames, sampled into the kick -- a beat long, from a
 * beat's start (the tune steps up every 2400 frames, ten to a beat, from
 * none on the beat), kept as a file of the program's own. The deck's
 * effects panel offers it in its sounds menu.
 */
void embed_test::a_drum_pad_samples_the_last_beat_a_deck_played() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("steps.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 30, [](int i) { return ((i % 24000) / 2400) * 3000; }));
	file.close();
	/* Its grid kept before it is loaded, so the analysis hands back this one
	 * (a grid set after waiting it out was undone when it finished later). */
	snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(tile->beats().period, 24000.0, 10000);
	tile->set_playing(true);
	QTest::qWait(2000);
	snurra_fx_panel *panel = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_fx_panel *>();
	QVERIFY(panel && panel->sample);
	snurra_drum_sounds &all = snurra_drum_sounds::all();
	const QString before = all.path(snurra_fx::kick);
	panel->sample(snurra_fx::kick, 1);
	QTRY_VERIFY_WITH_TIMEOUT(all.path(snurra_fx::kick) != before && all.sound(snurra_fx::kick), 3000);
	QVERIFY(all.path(snurra_fx::kick).startsWith(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)));
	const std::shared_ptr<const snurra_sample> got = all.sound(snurra_fx::kick);
	QCOMPARE(got->rate, 48000);
	QCOMPARE(int(got->frames.size()), 24000 * 2);
	/* Every frame the beat's own, from its first. */
	for (int frame = 0; frame < 24000; ++frame) {
		const float due = float((frame / 2400) * 3000) / 32768.0f;
		const float heard = got->frames[size_t(2 * frame)];
		if (std::abs(heard - due) > 1e-3f) QFAIL(qPrintable(QStringLiteral("frame %1: %2, not %3").arg(frame).arg(double(heard)).arg(double(due))));
	}
	tile->set_playing(false);
	all.choose(snurra_fx::kick, QString());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The touch pad from a controller: a knob learned on the pad's upper half
 * is its "up", a button learned on it its touch; "across" bound by hand.
 * A way moved touches the pad there, the effect on, and lets go a moment
 * after the last move; with the touch held it stays until let go.
 */
/*
 * A deck's stems (project.md sec 3e): a track separated before -- its
 * stems kept in the cache, separate.h -- loaded on a deck opens them
 * beside it, a button each named as the file names them; a button and a
 * learned controller pad turn one off and on, the deck following, and a
 * track with none shows no row.
 */
/*
 * Separate on load (the holder, 2026-12-12: "auto-separate on load as an
 * option"): off, a track loaded is not separated; on, it is, in the
 * background -- no progress window -- and the deck has its stems when
 * Demucs is done. A stand-in Demucs, as above.
 */
void embed_test::a_track_is_separated_on_its_load_when_asked() {
#ifdef CONFIG_SNURRA_STEMS
#ifdef CONFIG_SNURRA_DJ
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString left_alone = dir.filePath(QStringLiteral("left.flac"));
	const QString separated = dir.filePath(QStringLiteral("loaded.flac"));
	for (const QString &file : { left_alone, separated }) QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=20", "-c:a", "flac", file }));
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("made")));
	for (const char *name : { "drums", "bass", "other", "vocals" })
		QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=20", "-c:a", "flac", dir.filePath(QStringLiteral("made/%1.flac").arg(QLatin1String(name))) }));
	const QString demucs = dir.filePath(QStringLiteral("demucs"));
	{
		QFile script(demucs);
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write(QStringLiteral("#!/bin/sh\n"
		                            "out=\n"
		                            "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; esac; shift; done\n"
		                            "[ -n \"$out\" ] || exit 3\n"
		                            "mkdir -p \"$out/htdemucs\" && cp '%1'/*.flac \"$out/htdemucs/\"\n")
		                     .arg(dir.filePath(QStringLiteral("made")))
		                     .toUtf8());
		script.close();
		QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	}
	qputenv("SNURRA_DEMUCS", demucs.toUtf8());
	auto unset = qScopeGuard([] {
		qunsetenv("SNURRA_DEMUCS");
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("stems/separate_on_load"));
	});

	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(!dj.separate_on_load());
	snurra_media media;
	media.path = left_alone;
	QVERIFY(dj.load(0, media));
	QTest::qWait(1500);
	QVERIFY2(snurra_separation::kept(left_alone).isEmpty(), "separated on its load with the option off");

	/* Chosen from the browser's right-click, where it is kept. */
	dj.set_separate_on_load(true);
	QVERIFY(dj.separate_on_load());
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("stems/separate_on_load")).toBool(), true);
	media.path = separated;
	QVERIFY(dj.load(1, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QVERIFY2(!dj.findChild<QProgressDialog *>(QStringLiteral("snurra-separate-progress")), "a progress window for a load");
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_separation::kept(separated).isEmpty(), 20000);
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_count(), 4, 5000);
	QVERIFY(!dj.findChild<QProgressDialog *>(QStringLiteral("snurra-separate-progress")));
	/* Off again: the setting gone, not written false. */
	dj.set_separate_on_load(false);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("stems/separate_on_load")));
	QFile::remove(snurra_separation::kept(separated));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Separated while it plays (sec 3e): the deck goes on where it is, and
 * has its stems -- the row shown, a stem turned off -- once Demucs is
 * done, with no load again. A stand-in Demucs in its layout, as
 * video_test's.
 */
void embed_test::a_deck_playing_a_track_has_its_stems_once_it_is_separated() {
#ifdef CONFIG_SNURRA_STEMS
#ifdef CONFIG_SNURRA_DJ
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString plain = dir.filePath(QStringLiteral("playing.flac"));
	QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=20", "-c:a", "flac", plain }));
	QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("made"))));
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (const QString &name : names)
		QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=20", "-c:a", "flac", dir.filePath(QStringLiteral("made/%1.flac").arg(name)) }));
	const QString demucs = dir.filePath(QStringLiteral("demucs"));
	{
		QFile script(demucs);
		QVERIFY(script.open(QIODevice::WriteOnly));
		script.write(QStringLiteral("#!/bin/sh\n"
		                            "out=\n"
		                            "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; esac; shift; done\n"
		                            "[ -n \"$out\" ] || exit 3\n"
		                            "mkdir -p \"$out/htdemucs\" && cp '%1'/*.flac \"$out/htdemucs/\"\n")
		                     .arg(dir.filePath(QStringLiteral("made")))
		                     .toUtf8());
		script.close();
		QVERIFY(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
	}
	qputenv("SNURRA_DEMUCS", demucs.toUtf8());
	auto unset = qScopeGuard([] { qunsetenv("SNURRA_DEMUCS"); });
	QVERIFY(snurra_separation::kept(plain).isEmpty());

	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = plain;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->opened(), 5000);
	QCOMPARE(tile->deck()->stem_count(), 0);
	/* Where the stems will be, a button that makes them (the holder,
	 * 2026-12-14: "Still no idea how to control stems"). */
	QWidget *row = tile->findChild<QWidget *>(QStringLiteral("snurra-stems"));
	QToolButton *make = tile->findChild<QToolButton *>(QStringLiteral("snurra-make-stems"));
	QVERIFY(row && make);
	QTRY_VERIFY_WITH_TIMEOUT(make->isVisible(), 2000);
	QVERIFY(!row->isVisible());
	QCOMPARE(make->accessibleName(), QStringLiteral("Make stems"));
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->position_at(snurra_clock_us()) > 0, 5000);

	make->click();
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_separation::kept(plain).isEmpty(), 20000);
	/* The same deck, not a new one: it plays on from where it was. */
	QCOMPARE(dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>(), tile);
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_count(), 4, 5000);
	QVERIFY(tile->playing());
	QTRY_VERIFY_WITH_TIMEOUT(row->isVisible() && !make->isVisible(), 2000);
	QToolButton *drums = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-1"));
	QVERIFY(drums && drums->isChecked() && drums->isVisible());
	drums->click();
	QCOMPARE(tile->deck()->stem_level(0), 0.0f);
	QFile::remove(snurra_separation::kept(plain));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * A deck's waveform opened into its four stems (deck_waves.h): a row a
 * stem under its own, each stem's peaks read, its name, and its controls
 * working the deck -- heard or not, sent to the effects or not. Shut, no
 * more is read.
 */
void embed_test::a_decks_waveform_opens_into_its_stems() {
#if defined(CONFIG_SNURRA_STEMS) && defined(CONFIG_SNURRA_DJ)
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString plain = dir.filePath(QStringLiteral("plain.flac"));
	QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=6", "-c:a", "flac", plain }));
	const QString kept = snurra_separation::kept_file(plain);
	QVERIFY(QDir().mkpath(QFileInfo(kept).path()));
	QStringList args{ "-i", plain };
	for (int k = 0; k < 4; ++k) args << "-f" << "lavfi" << "-i" << QStringLiteral("sine=f=%1:d=6").arg(220 * (k + 1));
	for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
	args << "-c:a" << "flac" << "-f" << "matroska" << kept;
	QVERIFY(encode(args));
	auto gone = qScopeGuard([kept] { QFile::remove(kept); });
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = plain;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->stem_count() == 4, 10000);
	auto *waves = dj.findChild<snurra_deck_waves *>();
	QVERIFY(waves && waves->isVisible());
	QVERIFY(waves->stem_row(0, 0).isEmpty());
	const int was = waves->maximumHeight();
	waves->set_stems_open(0, true);
	QVERIFY(waves->maximumHeight() > was);
	QTRY_VERIFY_WITH_TIMEOUT(waves->stem_peaks_read(0, 3) > 300, 10000);   /* 6 s, 100 a second */
	/* Its stems looked for once, not on each of the lanes' frames: that
	 * goes to the music's filesystem, where a mount stalled would stall
	 * the waveforms. Past kept()'s own while, which alone would not do. */
	const int looked = snurra_separation::looked();
	QTest::qWait(snurra_separation::KEPT_CHECKED_MS + 1000);
	QCOMPARE(snurra_separation::looked(), looked);
	for (int s = 0; s < 4; ++s) QVERIFY(!waves->stem_row(0, s).isEmpty());
	QVERIFY(waves->stem_row(0, 3).bottom() <= waves->stem_row(1, 0).top() || waves->stem_row(1, 0).isEmpty());
	/* Its controls: the bass off, the vocals sent. */
	QTRY_VERIFY(waves->stem_control(0, 1, 0).height() > 4);
	QTest::mouseClick(waves, Qt::LeftButton, {}, waves->stem_control(0, 1, 0).center().toPoint());
	QCOMPARE(tile->deck()->stem_level(1), 0.0f);
	QTest::mouseClick(waves, Qt::LeftButton, {}, waves->stem_control(0, 1, 0).center().toPoint());
	QCOMPARE(tile->deck()->stem_level(1), 1.0f);
	QTest::mouseClick(waves, Qt::LeftButton, {}, waves->stem_control(0, 3, 1).center().toPoint());
	QVERIFY(tile->deck()->stem_fx(3));
	/* Shut: nothing of them left, nor read. */
	waves->set_stems_open(0, false);
	QCOMPARE(waves->stem_peaks_read(0, 0), 0);
	QTest::qWait(300);
	QCOMPARE(waves->stem_peaks_read(0, 0), 0);
	QCOMPARE(waves->maximumHeight(), was);
#else
	QSKIP("built without stems or the decks view");
#endif
}

/*
 * A lane's readers queue their values to it (deck_waves.h): those of the
 * track before, still on their way as a new one is loaded, are dropped,
 * not written over the new track's -- nor do they stretch its lane to the
 * old track's length. Its stems' the same, with the lane open.
 */
void embed_test::a_lane_drops_the_peaks_of_the_track_before() {
	snurra_deck_waves waves;
	waves.set_deck_count(2);
	snurra_peak loud;
	loud.all = 0.9f;
	const int before = waves.peaks_of(0);
	waves.set_peaks(0, 0, std::vector<snurra_peak>(100, loud), before);
	QCOMPARE(waves.columns(0), 100);
	waves.clear_peaks(0);   /* a new track loaded */
	const int now = waves.peaks_of(0);
	QVERIFY(now != before);
	waves.set_peaks(0, 0, std::vector<snurra_peak>(50, loud), now);
	waves.set_peaks(0, 0, std::vector<snurra_peak>(300, loud), before);   /* the old reader's, late */
	QCOMPARE(waves.columns(0), 50);
	/* Unsaid, taken as it comes. */
	waves.set_peaks(1, 0, std::vector<snurra_peak>(20, loud));
	QCOMPARE(waves.columns(1), 20);
	waves.set_stems_open(0, true);
	const int stems_before = waves.stem_peaks_of(0);
	waves.set_stem_peaks(0, 1, 0, std::vector<snurra_peak>(80, loud), stems_before);
	QCOMPARE(waves.stem_peaks_read(0, 1), 80);
	waves.clear_stem_peaks(0);   /* the new track's stems */
	QVERIFY(waves.stems_open(0));
	waves.set_stem_peaks(0, 1, 0, std::vector<snurra_peak>(400, loud), stems_before);
	QCOMPARE(waves.stem_peaks_read(0, 1), 0);
	waves.set_stem_peaks(0, 1, 0, std::vector<snurra_peak>(40, loud), waves.stem_peaks_of(0));
	QCOMPARE(waves.stem_peaks_read(0, 1), 40);
}

void embed_test::a_deck_shows_its_tracks_stems_and_a_controller_turns_one_off() {
#ifdef CONFIG_SNURRA_STEMS
#ifdef CONFIG_SNURRA_DJ
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString plain = dir.filePath(QStringLiteral("plain.flac"));
	QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=3", "-c:a", "flac", plain }));
	/* Kept where a separation of it would be. */
	const QString kept = snurra_separation::kept_file(plain);
	QVERIFY(QDir().mkpath(QFileInfo(kept).path()));
	QStringList args{ "-i", plain };
	for (int k = 0; k < 4; ++k) args << "-f" << "lavfi" << "-i" << "sine=f=440:d=3";
	for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
	args << "-c:a" << "flac" << "-f" << "matroska" << kept;
	QVERIFY(encode(args));
	QCOMPARE(snurra_separation::kept(plain), kept);

	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/note70"), QStringLiteral("ch_1_stem_2"), snurra_control_kind::button);
		bindings.bind(QStringLiteral("pads/ch1/note71"), QStringLiteral("ch_1_stem_3_fx"), snurra_control_kind::button);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = plain;
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_count(), 4, 5000);
	QWidget *row = tile->findChild<QWidget *>(QStringLiteral("snurra-stems"));
	QVERIFY(row);
	/* The stems' own buttons, and no "Make stems" beside them. */
	QTRY_VERIFY_WITH_TIMEOUT(row->isVisible() && row->findChild<QToolButton *>(QStringLiteral("snurra-stem-1"))->isVisible(), 2000);
	QVERIFY(!tile->findChild<QToolButton *>(QStringLiteral("snurra-make-stems"))->isVisible());
	const QStringList shown{ "Drums", "Bass", "Other", "Vocals" };
	for (int k = 0; k < 4; ++k) {
		QToolButton *one = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-%1").arg(k + 1));
		QVERIFY(one && one->isVisible() && one->isChecked());
		QCOMPARE(one->text(), shown[k]);
		QCOMPARE(one->property("snurra_control").toString(), QStringLiteral("ch_1_stem_%1").arg(k + 1));
	}
	QToolButton *drums = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-1"));
	drums->click();
	QCOMPARE(tile->deck()->stem_level(0), 0.0f);
	/* Kept with the track wherever it goes (tile_state.h): its state
	 * says the drums are off, across the wire's encoding, and a deck
	 * made from it has them off once its stems come. */
	{
		snurra_tile_state handed = tile->state();
		QCOMPARE(handed.stem_levels, (QList<float>{ 0.0f, 1.0f, 1.0f, 1.0f }));
		QByteArray bytes;
		{
			QDataStream out(&bytes, QIODevice::WriteOnly);
			out << handed;
		}
		snurra_tile_state taken;
		QDataStream in(bytes);
		in >> taken;
		QCOMPARE(in.status(), QDataStream::Ok);
		QCOMPARE(taken.stem_levels, handed.stem_levels);
		snurra_engine engine(QStringLiteral("null"), nullptr);
		snurra_deck *again = engine.add(snurra_tile::start_for(taken, engine.rate()));
		QVERIFY(again);
		auto *other = new snurra_tile(taken, again);
		QTRY_VERIFY_WITH_TIMEOUT(again->stem_count() == 4 && again->stem_level(0) == 0.0f, 5000);
		QCOMPARE(again->stem_level(1), 1.0f);
		engine.retire(again);
		delete other;
	}
	drums->click();
	QCOMPARE(tile->deck()->stem_level(0), 1.0f);
	QVERIFY(tile->state().stem_levels.isEmpty());   /* all up: nothing said */

	QToolButton *bass = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-2"));
	auto press = [&] {
		for (auto kind : { snurra_midi_event::note_on, snurra_midi_event::note_off }) {
			snurra_midi_event made;
			made.port = QStringLiteral("pads");
			made.kind = kind;
			made.number = 70;
			made.value = kind == snurra_midi_event::note_on ? 127 : 0;
			made.at_us = snurra_clock_us();
			controller->take(made);
		}
	};
	press();
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_level(1), 0.0f, 2000);
	QVERIFY(!bass->isChecked());
	press();
	QTRY_COMPARE_WITH_TIMEOUT(tile->deck()->stem_level(1), 1.0f, 2000);
	QVERIFY(bass->isChecked());

	/* Each stem's "fx": it alone through the deck's effects, by a click
	 * or a controller's button learned as stem_N_fx. */
	for (int k = 0; k < 4; ++k) {
		QToolButton *fx = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-fx-%1").arg(k + 1));
		QVERIFY(fx && fx->isVisible() && !fx->isChecked());
		QCOMPARE(fx->property("snurra_control").toString(), QStringLiteral("ch_1_stem_%1_fx").arg(k + 1));
	}
	QToolButton *vocals_fx = row->findChild<QToolButton *>(QStringLiteral("snurra-stem-fx-4"));
	vocals_fx->click();
	QVERIFY(tile->deck()->stem_fx(3));
	QCOMPARE(tile->deck()->stem_level(3), 1.0f);   /* still heard */
	vocals_fx->click();
	QVERIFY(!tile->deck()->stem_fx(3));
	for (auto kind : { snurra_midi_event::note_on, snurra_midi_event::note_off }) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = 71;
		made.value = kind == snurra_midi_event::note_on ? 127 : 0;
		made.at_us = snurra_clock_us();
		controller->take(made);
	}
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->stem_fx(2), 2000);
	QVERIFY(row->findChild<QToolButton *>(QStringLiteral("snurra-stem-fx-3"))->isChecked());

	/* A track with none: no row. */
	snurra_media other;
	other.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, other));
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   /* the last tile */
	snurra_tile *now = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(now && now->state().source == QLatin1String("tone:440"));
	QTRY_VERIFY_WITH_TIMEOUT(now->deck()->opened(), 5000);
	QTest::qWait(100);
	QCOMPARE(now->deck()->stem_count(), 0);
	QWidget *none = now->findChild<QWidget *>(QStringLiteral("snurra-stems"));
	QVERIFY(none && !none->isVisible());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * Harmonic mixing, as rekordbox's and Mixxx's browsers mark it: with deck
 * A playing an 8A tune at 120, the browser tints the keys that mix (8A,
 * its relative 8B, 9A a step round) and the tempos within 6 % or at half
 * or double (121, 60), and not 9B, 11A or 135. Its key pitched up two
 * semitones without key lock, the marks follow the key heard (10A).
 * Stopped, nothing is marked.
 */
void embed_test::the_browser_marks_what_mixes_with_the_deck_heard() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QVERIFY(dir.isValid());
	struct tune {
		const char *name;
		int key;
		double bpm;
	};
	/* 8A Am 21, 8B C 0, 9A Em 16, 9B G 7, 11A F#m 18, 10A Bm 23. */
	const tune tunes[] = { { "deck", 21, 120 }, { "same", 21, 121 }, { "relative", 0, 60 }, { "step", 16, 135 },
		               { "across", 7, 240 }, { "far", 18, 100 }, { "higher", 23, 128 } };
	for (const tune &one : tunes) {
		const QString path = dir.filePath(QString::fromLatin1(one.name) + QStringLiteral(".wav"));
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav(48000 * 8));
		file.close();
		snurra_beat_grid grid;
		grid.rate = 48000;
		grid.period = 48000 * 60.0 / one.bpm;
		grid.key = one.key;
		snurra_cache_beats(QFileInfo(path).absoluteFilePath(), -1, grid);
	}
	snurra_dj dj;
	dj.set_browser_folder(dir.path());
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 7, 5000);
	auto row = [&](const char *name) {
		for (int i = 0; i < browser->shown().size(); ++i)
			if (QFileInfo(browser->shown().at(i)).completeBaseName() == QLatin1String(name)) return i;
		return -1;
	};
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("deck.wav"));
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->beats().valid(), 5000);
	/* Stopped: nothing marked. */
	QTest::qWait(600);
	QVERIFY(!browser->key_matches(row("same")) && !browser->bpm_matches(row("same")));
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(browser->key_matches(row("same")), 3000);
	auto marks = [&](const char *name) {
		return QStringLiteral("%1%2").arg(browser->key_matches(row(name)) ? 'k' : '-').arg(browser->bpm_matches(row(name)) ? 'b' : '-');
	};
	QCOMPARE(marks("same"), QStringLiteral("kb"));
	QCOMPARE(marks("relative"), QStringLiteral("kb"));
	QCOMPARE(marks("step"), QStringLiteral("k-"));
	QCOMPARE(marks("across"), QStringLiteral("-b"));
	QCOMPARE(marks("far"), QStringLiteral("--"));
	QCOMPARE(marks("higher"), QStringLiteral("--"));
	QAbstractItemModel *model = browser->findChild<QTreeView *>()->model();
	QVERIFY(model->index(row("same"), 3).data(Qt::BackgroundRole).value<QColor>().isValid());
	QVERIFY(!model->index(row("far"), 3).data(Qt::BackgroundRole).isValid());
	QVERIFY2(model->index(row("same"), 3).data(Qt::ToolTipRole).toString().contains(QLatin1String("deck A")),
	         qPrintable(model->index(row("same"), 3).data(Qt::ToolTipRole).toString()));
	/* Two semitones up, as the tempo moves it without key lock: 10A heard. */
	tile->set_key_lock(false);
	tile->set_tempo(std::pow(2.0, 2.0 / 12));
	QTRY_VERIFY_WITH_TIMEOUT(browser->key_matches(row("higher")), 3000);
	QCOMPARE(marks("same").at(0), QLatin1Char('-'));
	tile->request_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(!browser->key_matches(row("higher")), 3000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Instant doubles (rekordbox's, Serato's): a track deck A plays, loaded
 * on deck B, starts where A is -- within a few milliseconds, as the
 * clock reads both -- at A's tempo, playing; loaded again with A
 * stopped, it waits where A waits. Another track starts at its start.
 */
void embed_test::a_track_loaded_twice_is_an_instant_double() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("twice.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(20 * 48000, [](int i) { return (i / 60) % 2 ? 8000 : -8000; }));
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	a->set_tempo(1.05f);
	a->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->position_at(snurra_clock_us()) > 48000, 5000);
	QVERIFY(dj.load(1, media));
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(b);
	QVERIFY(b->playing());
	QCOMPARE(b->state().tempo, 1.05f);
	QTest::qWait(500);
	const qint64 now = snurra_clock_us();
	const int64_t apart = std::abs(a->deck()->position_at(now) - b->deck()->position_at(now));
	QVERIFY2(apart < 48000 / 50, qPrintable(QStringLiteral("%1 frames apart").arg(apart)));
	QVERIFY(b->deck()->position_at(now) > 48000);

	/* A stopped: the double waits where A waits. */
	a->request_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(!a->playing(), 2000);
	QTest::qWait(100);
	QVERIFY(dj.load(1, media));
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(b && !b->playing());
	QTest::qWait(200);
	const qint64 later = snurra_clock_us();
	QVERIFY(std::abs(a->deck()->position_at(later) - b->deck()->position_at(later)) < 48000 / 50);

	/* Another track: from its start. */
	snurra_media other;
	other.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(1, other));
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(b && !b->playing());
	QCOMPARE(b->state().position_us, 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The browser's preview (rekordbox's, Serato's): with headphones -- a
 * listener on a capture the test reads -- a tune silent for its first
 * three seconds and 880 Hz after is heard at once, from a third in,
 * without a deck; previewed again, it stops; a controller's "preview"
 * starts the chosen tune; loading it on a deck stops it. Without
 * headphones it is refused, never sent to the room.
 */
/*
 * The bass follower under a deck (project.md sec 3g): a tune of chords
 * alone -- Am, F, C, G, a bar each at 120 BPM, nothing below 196 Hz --
 * its grid known. The follower on, four notes a bar on the beats, roots
 * only: in the main output, past its first bars, every half beat with a
 * bass in it has that bass on the root of the chord heard with it. Turned
 * off, the low end goes quiet.
 */
/*
 * The screen (screen.h): a deck playing a track with an LRC beside it,
 * the screen shown by SCREEN follows it -- the first line, its three
 * words lit as they are sung, then the second line. The choice of what is
 * behind is kept as a word, the default as nothing. With the lyrics not
 * read, or the deck's time not followed, it fails.
 */
void embed_test::the_screen_shows_the_line_sung_by_the_deck_heard_most() {
#ifdef CONFIG_SNURRA_LYRICS
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("song.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 12, [](int i) { return int(8000 * std::sin(2 * M_PI * 110 * i / 48000.0)); }));
		QFile lyrics(dir.filePath(QStringLiteral("song.lrc")));
		QVERIFY(lyrics.open(QIODevice::WriteOnly));
		lyrics.write("[ti:A test]\n[00:00.00]<00:00.00>one <00:00.80>two <00:01.60>three <00:02.40>\n[00:03.50]second line\n");
	}
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("screen")); });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 10000);
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-screen-toggle"));
	QVERIFY(button);
	snurra_screen *screen = dj.dance_screen();
	QVERIFY(screen && !screen->isVisible());
	button->click();
	QTRY_VERIFY(screen->isVisible());
	QVERIFY(screen->line_shown().isEmpty());
	deck->set_playing(true);
	QTRY_COMPARE_WITH_TIMEOUT(screen->following(), path, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(screen->line_shown(), QStringLiteral("one two three"), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(screen->words_lit(), 3, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(screen->line_shown(), QStringLiteral("second line"), 8000);
	/* Drawn over each background without fault. */
	for (snurra_screen::behind_t behind : { snurra_screen::moving, snurra_screen::black, snurra_screen::video_else_moving }) {
		screen->set_behind(behind);
		QVERIFY(!screen->grab().isNull());
	}
	screen->set_behind(snurra_screen::black);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("screen/behind")).toString(), QStringLiteral("black"));
	screen->set_behind(snurra_screen::video_else_moving);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("screen/behind")));
	screen->set_words_shown(false);
	screen->look();
	QVERIFY(screen->line_shown().isEmpty());
	screen->set_words_shown(true);
	/* Closed by its own window: the button off. */
	screen->close();
	QTRY_VERIFY(!button->isChecked());
#else
	QSKIP("built without the lyrics (CONFIG_SNURRA_LYRICS)");
#endif
}

/*
 * The screen is the decks' one picture (the holder, 2026-12-22): two
 * decks playing, a red film on the crossfader's left and a blue one on
 * its right, the crossfader in the middle -- the screen shows both, mixed
 * by how loud each is heard; to one side, that side's film alone.
 */
void embed_test::the_screen_mixes_the_films_as_they_are_heard() {
#ifdef CONFIG_SNURRA_LYRICS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	QStringList films;
	for (const char *colour : { "red", "blue" }) {
		const QString path = dir.filePath(QStringLiteral("%1.mkv").arg(QLatin1String(colour)));
		QProcess encode;
		encode.start(ffmpeg, { "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
		                       QStringLiteral("color=c=%1:s=320x240:r=25:d=20").arg(QLatin1String(colour)), "-f", "lavfi", "-i", "sine=f=220:d=20",
		                       "-c:v", "mpeg4", "-q:v", "3", "-c:a", "flac", path });
		QVERIFY(encode.waitForFinished(60000) && encode.exitCode() == 0);
		films << path;
	}
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("screen")); });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	std::vector<snurra_tile *> decks;
	for (int i = 0; i < 2; ++i) {
		snurra_media media;
		media.path = films[i];
		QVERIFY(dj.load(i, media));
		snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))))->findChild<snurra_tile *>();
		QVERIFY(deck);
		QTRY_VERIFY_WITH_TIMEOUT(deck->has_video() && deck->deck()->length() > 0, 10000);
		decks.push_back(deck);
	}
	snurra_screen *screen = dj.dance_screen();
	dj.findChild<QToolButton *>(QStringLiteral("snurra-screen-toggle"))->click();
	QTRY_VERIFY(screen->isVisible());
	dj.set_crossfader(0);
	for (snurra_tile *deck : decks) deck->set_playing(true);
	auto middle = [screen] {
		const QImage shown = screen->grab().toImage();
		return shown.pixelColor(shown.width() / 2, shown.height() / 2);
	};
	QTRY_COMPARE_WITH_TIMEOUT(screen->films_mixed(), 2, 8000);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().red() > 60 && middle().blue() > 60, qPrintable(middle().name()), 4000);
	dj.set_crossfader(-1);
	QTRY_COMPARE_WITH_TIMEOUT(screen->films_mixed(), 1, 4000);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().red() > 180 && middle().blue() < 60, qPrintable(middle().name()), 4000);
	dj.set_crossfader(1);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().blue() > 180 && middle().red() < 60, qPrintable(middle().name()), 4000);
	for (snurra_tile *deck : decks) deck->set_playing(false);
#else
	QSKIP("built without the lyrics (CONFIG_SNURRA_LYRICS)");
#endif
}

/*
 * Four decks each playing a film, each picture open, and the screen
 * showing the one heard most (the holder, 2026-12-22: "mixing video from
 * up to 4 channels onto 1 output channel and they all need to play back
 * relatively smoothly"). Each view's frames are counted as shown: most of
 * a 25-a-second film's must come. $SNURRA_FOUR_DECKS_SIZE makes the films
 * larger, to measure (3840x2160); small, the suite's.
 */
void embed_test::four_decks_films_keep_their_pace() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	const QString size = qEnvironmentVariableIsSet("SNURRA_FOUR_DECKS_SIZE") ? qEnvironmentVariable("SNURRA_FOUR_DECKS_SIZE") : QStringLiteral("640x360");
	const int seconds = qEnvironmentVariableIntValue("SNURRA_FOUR_DECKS_SECONDS") > 0 ? qEnvironmentVariableIntValue("SNURRA_FOUR_DECKS_SECONDS") : 4;
	QTemporaryDir dir;
	QStringList films;
	for (int i = 0; i < 4; ++i) {
		const QString path = dir.filePath(QStringLiteral("film%1.mp4").arg(i));
		QProcess encode;
		encode.start(ffmpeg, { QStringLiteral("-nostdin"), QStringLiteral("-loglevel"), QStringLiteral("error"), QStringLiteral("-y"), QStringLiteral("-f"),
		                       QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("testsrc2=s=%1:r=25:d=%2").arg(size).arg(seconds + 4),
		                       QStringLiteral("-f"), QStringLiteral("lavfi"), QStringLiteral("-i"), QStringLiteral("sine=f=%1:d=%2").arg(220 + 110 * i).arg(seconds + 4),
		                       QStringLiteral("-c:v"), QStringLiteral("libx264"), QStringLiteral("-preset"), QStringLiteral("ultrafast"), QStringLiteral("-pix_fmt"),
		                       QStringLiteral("yuv420p"), QStringLiteral("-c:a"), QStringLiteral("aac"), path });
		QVERIFY(encode.waitForFinished(300000) && encode.exitCode() == 0);
		films << path;
	}
	snurra_dj dj;
	dj.set_deck_count(4);
	dj.resize(1600, 1000);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	std::vector<snurra_tile *> decks;
	for (int i = 0; i < 4; ++i) {
		snurra_media media;
		media.path = films[i];
		QVERIFY(dj.load(i, media));
		QWidget *holder = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-%1").arg(QChar(QLatin1Char(char('a' + i)))));
		QVERIFY(holder);
		snurra_tile *deck = holder->findChild<snurra_tile *>();
		QVERIFY(deck);
		decks.push_back(deck);
	}
	for (snurra_tile *deck : decks) QTRY_VERIFY_WITH_TIMEOUT(deck->has_video() && deck->deck()->length() > 0, 20000);
	for (snurra_tile *deck : decks) {
		deck->set_video_open(true);
		deck->set_playing(true);
	}
	snurra_screen *screen = dj.dance_screen();
	dj.findChild<QToolButton *>(QStringLiteral("snurra-screen-toggle"))->click();
	QTRY_VERIFY(screen->isVisible());
	auto view_of = [](snurra_tile *deck) {
		for (QWidget *w : deck->findChildren<QWidget *>())
			if (w->accessibleName() == QLatin1String("Video")) return w;
		return static_cast<QWidget *>(nullptr);
	};
	QTest::qWait(1000);   /* begun: the first frames and any seek behind */
	std::vector<std::set<qint64>> shown(4);
	std::set<qint64> on_screen;
	/* The whole process's processor time over the count, as a measure. */
	auto used_s = [] {
		timespec at{};
		clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &at);
		return double(at.tv_sec) + double(at.tv_nsec) / 1e9;
	};
	const double began_s = used_s();
	QElapsedTimer clock;
	clock.start();
	while (clock.elapsed() < seconds * 1000) {
		for (int i = 0; i < 4; ++i)
			if (QWidget *view = view_of(decks[size_t(i)])) shown[size_t(i)].insert(view->property("pts").toLongLong());
		const snurra_video_frame frame = screen->film_frame();
		if (frame.valid()) on_screen.insert(frame.pts_us);
		QTest::qWait(8);
	}
	/* Each deck's picture is the film, wherever it is drawn: not black. */
	for (int i = 0; i < 4; ++i) {
		QWidget *view = view_of(decks[size_t(i)]);
		QVERIFY(view);
		const QImage shown = view->grab().toImage();
		const QColor middle = shown.pixelColor(shown.width() / 2, shown.height() / 3);
		QVERIFY2(middle.red() + middle.green() + middle.blue() > 60,
		         qPrintable(QStringLiteral("deck %1's picture is %2%3").arg(i).arg(middle.name(), view->property("card").toBool() ? QStringLiteral(", on the card") : QString())));
	}
	const double wanted = 25.0 * double(clock.elapsed()) / 1000.0;
	QString said;
	bool smooth = true;
	for (int i = 0; i < 4; ++i) {
		said += QStringLiteral("deck %1: %2 of %3 frames; ").arg(i).arg(shown[size_t(i)].size()).arg(wanted, 0, 'f', 0);
		smooth = smooth && double(shown[size_t(i)].size()) > wanted * 0.8;
	}
	qInfo("%s the screen %zu; at %s, %.2f processors", qPrintable(said), on_screen.size(), qPrintable(size),
	      (used_s() - began_s) / (double(clock.elapsed()) / 1000.0));
	QVERIFY2(smooth, qPrintable(said));
	for (snurra_tile *deck : decks) deck->set_playing(false);
}

/*
 * A film on a deck, its picture folded away as the decks do: the screen
 * shows it all the same, in colour, moving as the deck plays, and not
 * where black is chosen. The film's halves are red and blue, so the
 * picture is known to be the deck's and of its time.
 */
void embed_test::the_screen_shows_the_film_of_the_deck_heard_most() {
#ifdef CONFIG_SNURRA_LYRICS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("film.mkv"));
	QProcess encode;
	encode.start(ffmpeg, { "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "color=c=red:s=320x240:r=25:d=3", "-f", "lavfi",
	                       "-i", "color=c=blue:s=320x240:r=25:d=20", "-f", "lavfi", "-i", "sine=f=220:d=23", "-filter_complex",
	                       "[0:v][1:v]concat=n=2:v=1[v]", "-map", "[v]", "-map", "2:a", "-c:v", "mpeg4", "-q:v", "3", "-c:a", "flac", path });
	QVERIFY(encode.waitForFinished(60000) && encode.exitCode() == 0);
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("screen")); });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->has_video() && deck->deck()->length() > 0, 10000);
	QVERIFY2(!deck->video_open(), "the deck's own picture is open");
	snurra_screen *screen = dj.dance_screen();
	dj.findChild<QToolButton *>(QStringLiteral("snurra-screen-toggle"))->click();
	QTRY_VERIFY(screen->isVisible());
	deck->set_playing(true);
	auto middle = [screen] {
		const QImage shown = screen->grab().toImage();
		return shown.pixelColor(shown.width() / 2, shown.height() / 2);
	};
	/* On the graphics card, where there is one, from the frame's planes. */
	auto film_size = [screen] {
		const snurra_video_frame frame = screen->film_frame();
		return frame.planes ? frame.planes->shown : screen->film().size();
	};
	QTRY_COMPARE_WITH_TIMEOUT(film_size(), QSize(320, 240), 8000);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().red() > 180 && middle().blue() < 80, qPrintable(middle().name()), 2500);
	QTRY_VERIFY2_WITH_TIMEOUT(middle().blue() > 180 && middle().red() < 80, qPrintable(middle().name()), 8000);
	screen->set_behind(snurra_screen::black);
	screen->look();
	QVERIFY(screen->film().isNull() && !screen->film_frame().planes);
#else
	QSKIP("built without the lyrics (CONFIG_SNURRA_LYRICS)");
#endif
}

/*
 * Lyrics made (lyrics_maker.h) for a track with no stems: a stand-in
 * Demucs separates it, ffmpeg takes the vocals -- the fourth stem -- out,
 * and a stand-in Whisper, given them, writes what the real one does. The
 * LRC kept in the cache has the line, timed, and the screen follows it.
 */
void embed_test::lyrics_are_made_from_the_vocals_whisper_hears() {
#ifdef CONFIG_SNURRA_LYRICS
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir, cache;
	const QByteArray was = qgetenv("SNURRA_CACHE");
	qputenv("SNURRA_CACHE", cache.path().toUtf8());
	auto encode = [&](const QStringList &args) {
		QProcess one;
		one.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return one.waitForFinished(30000) && one.exitCode() == 0;
	};
	const QString track = dir.filePath(QStringLiteral("sung.flac"));
	QVERIFY(encode({ "-f", "lavfi", "-i", "sine=f=440:d=6", "-c:a", "flac", track }));
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("made")));
	/* The vocals alone a different length, so the one taken out is known. */
	for (const char *name : { "drums", "bass", "other", "vocals" })
		QVERIFY(encode({ "-f", "lavfi", "-i", QStringLiteral("sine=f=440:d=%1").arg(qstrcmp(name, "vocals") == 0 ? 3 : 6), "-c:a", "flac",
		                 dir.filePath(QStringLiteral("made/%1.flac").arg(QLatin1String(name))) }));
	auto script = [&](const QString &name, const QString &body) {
		const QString at = dir.filePath(name);
		QFile file(at);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(body.toUtf8());
		file.close();
		file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
		return at;
	};
	/* Demucs finding the graphics card full until asked for the processor:
	 * it is asked again there. */
	const QString demucs = script(QStringLiteral("demucs"), QStringLiteral("#!/bin/sh\n"
	                                                                       "out=; device=\n"
	                                                                       "while [ $# -gt 0 ]; do case \"$1\" in -o) out=$2; shift ;; -d) device=$2; shift ;; esac; shift; done\n"
	                                                                       "[ \"$device\" = cpu ] || { echo 'torch.OutOfMemoryError: CUDA out of memory.'; exit 1; }\n"
	                                                                       "[ -n \"$out\" ] || exit 3\n"
	                                                                       "mkdir -p \"$out/htdemucs\" && cp '%1'/*.flac \"$out/htdemucs/\"\n")
	                                                                .arg(dir.filePath(QStringLiteral("made"))));
	/* Whisper: what it is given must be the vocals, three seconds. */
	const QString whisper = script(QStringLiteral("whisper"), QStringLiteral("#!/bin/sh\n"
	                                                                         "in=$1; out=\n"
	                                                                         "while [ $# -gt 0 ]; do case \"$1\" in --output_dir) out=$2; shift ;; esac; shift; done\n"
	                                                                         "len=$('%1' -v error -show_entries format=duration -of csv=p=0 \"$in\" | cut -d. -f1)\n"
	                                                                         "[ \"$len\" = 2 ] || [ \"$len\" = 3 ] || { echo \"given $len seconds\"; exit 4; }\n"
	                                                                         "printf ' 50%%|#####     | 1/2\\r'\n"
	                                                                         "cat > \"$out/vocals.json\" <<'JSON'\n"
	                                                                         "{\"language\": \"en\", \"segments\": [{\"start\": 0.5, \"end\": 2.0, \"text\": \" Hello there\","
	                                                                         " \"no_speech_prob\": 0.01, \"avg_logprob\": -0.2, \"compression_ratio\": 1.0,"
	                                                                         " \"words\": [{\"word\": \" Hello\", \"start\": 0.5, \"end\": 1.0}, {\"word\": \" there\", \"start\": 1.0, \"end\": 2.0}]}]}\n"
	                                                                         "JSON\n")
	                                                                  .arg(QStandardPaths::findExecutable(QStringLiteral("ffprobe"))));
	QVERIFY(!demucs.isEmpty() && !whisper.isEmpty());
	qputenv("SNURRA_DEMUCS", demucs.toUtf8());
	qputenv("SNURRA_WHISPER", whisper.toUtf8());
	auto unset = qScopeGuard([was] {
		qunsetenv("SNURRA_DEMUCS");
		qunsetenv("SNURRA_WHISPER");
		qputenv("SNURRA_CACHE", was);
	});
	QCOMPARE(snurra_lyrics_maker::program(), whisper);
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QSignalSpy made(dj.dance_screen(), &snurra_screen::lyrics_made);
	dj.dance_screen()->make_lyrics({ track });
	QTRY_VERIFY_WITH_TIMEOUT(dj.findChild<QProgressDialog *>(QStringLiteral("snurra-lyrics-progress")) || !made.isEmpty(), 5000);
	QTRY_COMPARE_WITH_TIMEOUT(made.size(), 1, 60000);
	const QString kept = made.first().at(1).toString();
	QCOMPARE(kept, snurra_lyrics_kept_file(track));
	QCOMPARE(snurra_lyrics_file(track), kept);
	const snurra_lyrics lyrics = snurra_read_lyrics(kept);
	QCOMPARE(int(lyrics.lines.size()), 1);
	QCOMPARE(lyrics.lines[0].text, QStringLiteral("Hello there"));
	QCOMPARE(lyrics.lines[0].words[1].start_us, int64_t(1000000));
	QVERIFY(!snurra_separation::kept(track).isEmpty());
	QTRY_VERIFY(!dj.findChild<QProgressDialog *>(QStringLiteral("snurra-lyrics-progress")));
	/* Stems of another version are not given; lyrics written now say
	 * their version. */
	{
		const QString stems = snurra_separation::kept(track);
		QFile version(stems + QStringLiteral(".version"));
		QVERIFY(version.open(QIODevice::ReadOnly));
		QCOMPARE(version.readAll().trimmed(), QByteArray("1"));
		version.close();
		QVERIFY(version.open(QIODevice::WriteOnly));
		version.write("999\n");
		version.close();
		/* Once kept()'s answer, held two seconds, is asked again
		 * (KEPT_CHECKED_MS): a version changes between builds, not
		 * under a running one. */
		QTRY_VERIFY_WITH_TIMEOUT(snurra_separation::kept(track).isEmpty(), 5000);
		QVERIFY(version.open(QIODevice::WriteOnly));
		version.write("1\n");
	}
	{
		QFile lrc(kept);
		QVERIFY(lrc.open(QIODevice::ReadOnly));
		QCOMPARE(lrc.readLine().trimmed(), QByteArray("[re:snurra lyrics 2]"));
	}
	/* The catchiness meter's voice, heard in the stems made: the vocals
	 * three seconds of the same tone where the others are six, so 3 of
	 * 21 parts of the energy. */
	QTRY_VERIFY_WITH_TIMEOUT(snurra_cached_voice(track) >= 0, 10000);
	QVERIFY2(std::abs(snurra_cached_voice(track) - 3.0 / 21) < 0.02, qPrintable(QString::number(snurra_cached_voice(track))));
	snurra_beat_grid read{ 24000, 0, 12, 48000 };
	read.repeat = 0.5f;
	read.hook = 0.5f;
	QVERIFY(snurra_catchiness(read, -1, nullptr, 0.4) > snurra_catchiness(read, -1, nullptr, 0.05));
	/* Whisper given the wrong sound: said, and nothing kept. */
	QFile::remove(kept);
	qputenv("SNURRA_WHISPER", script(QStringLiteral("whisper2"), QStringLiteral("#!/bin/sh\necho 'given 9 seconds'\nexit 4\n")).toUtf8());
	snurra_lyrics_maker maker;
	QSignalSpy failed(&maker, &snurra_lyrics_maker::failed);
	QVERIFY(maker.start(track));
	QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 30000);
	QVERIFY2(failed.first().at(0).toString().contains(QLatin1String("given 9 seconds")), qPrintable(failed.first().at(0).toString()));
	QVERIFY(snurra_lyrics_file(track).isEmpty());
	/* The graphics card full: heard again on the processor. */
	qputenv("SNURRA_WHISPER", script(QStringLiteral("whisper3"), QStringLiteral("#!/bin/sh\n"
	                                                                          "out=; cpu=\n"
	                                                                          "while [ $# -gt 0 ]; do case \"$1\" in --output_dir) out=$2; shift ;; --device) cpu=$2; shift ;; esac; shift; done\n"
	                                                                          "[ \"$cpu\" = cpu ] || { echo 'torch.OutOfMemoryError: CUDA out of memory.'; exit 1; }\n"
	                                                                          "echo '{\"language\": \"en\", \"segments\": [{\"start\": 1, \"end\": 2, \"text\": \" On the processor\", \"words\": []}]}' > \"$out/vocals.json\"\n"))
	                                  .toUtf8());
	QSignalSpy done(&maker, &snurra_lyrics_maker::finished);
	QVERIFY(maker.start(track));
	QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 30000);
	QCOMPARE(snurra_read_lyrics(snurra_lyrics_file(track)).lines[0].text, QStringLiteral("On the processor"));
#else
	QSKIP("built without the lyrics (CONFIG_SNURRA_LYRICS)");
#endif
}

void embed_test::the_bass_follower_plays_the_chords_roots_under_a_deck() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, [&chords](int i) {
			const int *chord = chords[(i / 96000) % 4];
			double v = 0;
			for (int n = 0; n < 3; ++n) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[n] - 69) / 12.0) * i / 48000.0);
			return int(3000 * v);
		}));
	}
	snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	grid.key = 9 + 12;
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	dj.show();
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_bass_follower *bass = dj.followers()->follower_as<snurra_bass_follower>("bass");
	QVERIFY(bass);
	snurra_bass_params asked;
	asked.follow = 1;
	asked.density = 0.2f;
	asked.push = 0;
	asked.motion = 0;
	asked.length = 0.8f;
	asked.sub = 0;
	asked.level = 1;
	bass->set_params(asked);
	bass->set_on(true);
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(bass->bar_now() >= 5, 16000);
	QTest::qWait(500);
	/* The main output so far, its left channel. */
	auto captured = [&captures] {
		QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
		std::vector<float> left;
		if (!file.open(QIODevice::ReadOnly)) return left;
		const QByteArray all = file.readAll();
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		return left;
	};
	auto power_at = [](const std::vector<float> &x, size_t from, size_t n, double hz) {
		const double c = 2 * std::cos(2 * M_PI * hz / 48000);
		double s1 = 0, s2 = 0;
		for (size_t i = from; i < from + n; ++i) {
			const double v = x[i] + c * s1 - s2;
			s2 = s1;
			s1 = v;
		}
		return s1 * s1 + s2 * s2 - c * s1 * s2;
	};
	const std::vector<float> heard = captured();
	const size_t window = 12000;   /* half a beat */
	QVERIFY2(heard.size() > 4 * 96000, qPrintable(QString::number(heard.size())));
	int windows = 0, agreed = 0;
	QStringList said;
	/* The last three bars heard, a half beat at a time. */
	for (size_t from = heard.size() - 3 * 96000; from + window <= heard.size(); from += window) {
		/* The bass: the strongest of the notes E1 to B2, if any is there. */
		int bass_note = -1;
		double most = 0;
		for (int note = 28; note <= 47; ++note) {
			const double p = power_at(heard, from, window, 440 * std::pow(2.0, (note - 69) / 12.0));
			if (p > most) {
				most = p;
				bass_note = note;
			}
		}
		/* The chord: which of the four's roots, by their notes' power. */
		int chord = -1;
		double best = 0;
		for (int c = 0; c < 4; ++c) {
			double p = 0;
			for (int n = 0; n < 3; ++n) p += power_at(heard, from, window, 440 * std::pow(2.0, (chords[c][n] - 69) / 12.0));
			if (p > best) {
				best = p;
				chord = c;
			}
		}
		if (most < 1e3) continue;   /* no bass in this half beat */
		++windows;
		const bool agree = bass_note % 12 == chords[chord][0] % 12;
		agreed += agree;
		said << QStringLiteral("%1/%2").arg(bass_note % 12).arg(chords[chord][0] % 12);
	}
	qInfo("bass under the chords: %d of %d half beats on the root (%s)", agreed, windows, qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(windows >= 8, qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(agreed >= windows * 8 / 10, qPrintable(said.join(QLatin1Char(' '))));
	/* Off: the low end quiet within a beat. */
	bass->set_on(false);
	QTest::qWait(700);
	const std::vector<float> after = captured();
	double low = 0;
	for (int note = 28; note <= 47; ++note) low = std::max(low, power_at(after, after.size() - window, window, 440 * std::pow(2.0, (note - 69) / 12.0)));
	QVERIFY2(low < 1e3, qPrintable(QString::number(low)));
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Its panel: the BASS button shows it; its switch turns the follower on
 * with the knobs' parameters; a controller's knob learned as bass_density
 * turns that knob, and the follower hears it; bass_on, pressed, turns it
 * off. A knob turned is kept and comes back with the next decks; put back
 * at its default, nothing is kept.
 */
void embed_test::the_bass_followers_panel_and_controller_set_it() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("bass"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] {
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("bass"));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	});
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc20"), QStringLiteral("bass_density"), snurra_control_kind::absolute);
		bindings.bind(QStringLiteral("pads/ch1/note81"), QStringLiteral("bass_on"), snurra_control_kind::button);
		bindings.save();
	}
	{
		snurra_dj dj;
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
		QVERIFY(button);
		QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
		QVERIFY(window && !window->isVisible());
		button->click();
		QTRY_VERIFY(window->isVisible());
		snurra_bass_panel *panel = window->findChild<snurra_bass_panel *>();
		QVERIFY(panel);
		/* Every knob's word whole (TENSION and MEMORY were cut when the
		 * cells were sized by the first, FOLLOW). */
		for (QLabel *word : panel->findChildren<QLabel *>())
			QVERIFY2(word->width() >= word->fontMetrics().horizontalAdvance(word->text()), qPrintable(QStringLiteral("%1 %2 wide").arg(word->text()).arg(word->width())));
		QToolButton *on = panel->findChild<QToolButton *>(QStringLiteral("snurra-bass-on"));
		on->click();
		snurra_bass_follower *bass = dj.followers()->follower_as<snurra_bass_follower>("bass");
		QVERIFY(bass && bass->on());
		QCOMPARE(bass->params().density, snurra_bass_params().density);
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("bass/density")));
		/* A controller's knob, three quarters up. */
		QVERIFY(dj.take_controllers());
		snurra_controller *controller = dj.findChild<snurra_controller *>();
		QVERIFY(controller);
		snurra_midi_event turn;
		turn.port = QStringLiteral("pads");
		turn.kind = snurra_midi_event::cc;
		turn.number = 20;
		turn.value = 95;
		turn.at_us = snurra_clock_us();
		controller->take(turn);
		QDial *density = panel->findChild<QDial *>(QStringLiteral("snurra-bass-density"));
		QVERIFY(density);
		QTRY_COMPARE(density->value(), 75);
		QTRY_COMPARE(bass->params().density, 0.75f);
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass/density")).toInt(), 75);
		/* The knob is learnable where it stands. */
		QCOMPARE(density->property("snurra_control").toString(), QStringLiteral("bass_density"));
		snurra_midi_event press;
		press.port = QStringLiteral("pads");
		press.kind = snurra_midi_event::note_on;
		press.number = 81;
		press.value = 127;
		press.at_us = snurra_clock_us();
		controller->take(press);
		QTRY_VERIFY(!bass->on());
		/* The knobs in their two groups, and the instrument's list beside
		 * "one": 808 chosen reaches the follower and is kept
		 * by its word. */
		QWidget *plays = panel->findChild<QWidget *>(QStringLiteral("snurra-bass-plays"));
		QWidget *sounds = panel->findChild<QWidget *>(QStringLiteral("snurra-bass-sounds"));
		QVERIFY(plays && sounds);
		QVERIFY(density->parentWidget()->parentWidget() == plays);
		QVERIFY(panel->findChild<QDial *>(QStringLiteral("snurra-bass-tone"))->parentWidget()->parentWidget() == sounds);
		QComboBox *voice = panel->findChild<QComboBox *>(QStringLiteral("snurra-bass-voice"));
		QVERIFY(voice && voice->count() == SNURRA_BASS_INSTRUMENTS);
		/* "?" on the decks' row: then a knob asked what it is says its
		 * tooltip, in a what's-this window. Without the filter answering
		 * for it, a knob has nothing to say and none opens. */
		QToolButton *help = dj.findChild<QToolButton *>(QStringLiteral("snurra-help"));
		QVERIFY(help);
		help->click();
		QVERIFY(QWhatsThis::inWhatsThisMode());
		QWhatsThis::leaveWhatsThisMode();
		{
			QHelpEvent asked(QEvent::WhatsThis, QPoint(5, 5), density->mapToGlobal(QPoint(5, 5)));
			QApplication::sendEvent(density, &asked);
			QVERIFY(asked.isAccepted());
			QWidget *said = nullptr;
			for (QWidget *one : QApplication::topLevelWidgets())
				if (one->inherits("QWhatsThat") && one->isVisible()) said = one;
			QVERIFY(said);
			said->close();
		}
		QCOMPARE(voice->property("snurra_control").toString(), QStringLiteral("bass_voice"));
		/* A style: its knobs and instrument set, each kept as a choice --
		 * and put back after, for what this test reads on. */
		QHash<QDial *, int> was;
		for (QDial *one : panel->findChildren<QDial *>()) was.insert(one, one->value());
		QToolButton *style = panel->findChild<QToolButton *>(QStringLiteral("snurra-bass-style"));
		QVERIFY(style && style->menu());
		QAction *disco = nullptr;
		for (QAction *one : style->menu()->actions())
			if (one->text() == QLatin1String("disco")) disco = one;
		QVERIFY(disco);
		disco->trigger();
		QCOMPARE(panel->findChild<QDial *>(QStringLiteral("snurra-bass-octaves"))->value(), 100);
		QCOMPARE(voice->currentIndex(), int(SNURRA_BASS_FINGER));
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass/octaves")).toInt(), 100);
		QCOMPARE(panel->params().octaves, 1.0f);
		for (auto it = was.begin(); it != was.end(); ++it) it.key()->setValue(it.value());
		voice->setCurrentIndex(SNURRA_BASS_808);
		on->click();
		QTRY_COMPARE(bass->params().voice, int(SNURRA_BASS_808));
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass/voice")).toString(), QStringLiteral("808"));
		on->click();
	}
	{
		snurra_dj again;
		QComboBox *voice = again.findChild<QComboBox *>(QStringLiteral("snurra-bass-voice"));
		QVERIFY(voice && voice->currentIndex() == SNURRA_BASS_808);
		voice->setCurrentIndex(0);
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("bass/voice")));
		QDial *density = again.findChild<QDial *>(QStringLiteral("snurra-bass-density"));
		QVERIFY(density);
		QCOMPARE(density->value(), 75);
		density->setValue(int(std::lround(snurra_bass_params().density * 100)));
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("bass/density")));
	}
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The followers' rack (follower_rack.h): one of each at first; more of a
 * kind with knobs, settings and a controller's names of their own, each
 * playing a line of its own; seven on at once, where the engine held
 * four; one taken out leaves the engine once it has died away, and the
 * rack is as it was left in the next decks.
 */
void embed_test::the_rack_holds_as_many_followers_as_are_added() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass", "bass2", "bass3", "drum2" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	/* One chord a bar, so that two lines differ by their own drawing. */
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [&chords](int i) {
			const int *chord = chords[(i / 96000) % 4];
			double v = 0;
			for (int n = 0; n < 3; ++n) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[n] - 69) / 12.0) * i / 48000.0);
			return int(3000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	const std::shared_ptr<snurra_engine> engine = snurra_shared_engine();
	QTRY_COMPARE_WITH_TIMEOUT(engine->generators(), 0, 8000);   /* an earlier test's, dying away */
	const QStringList each{ "bass", "drum", "chord", "guitar", "organ", "voice" };
	{
		snurra_dj dj;
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		snurra_media media;
		media.path = path;
		QVERIFY(dj.load(0, media));
		snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
		QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
		snurra_follower_rack *rack = dj.followers();
		QCOMPARE(rack->devices(), each);
		QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("followers/devices")));
		/* By the menu as a person does. */
		for (const char *kind : { "bass", "drum" }) {
			QAction *add = rack->findChild<QAction *>(QStringLiteral("snurra-add-%1").arg(QLatin1String(kind)));
			QVERIFY(add);
			add->trigger();
		}
		QCOMPARE(rack->devices(), each + QStringList({ "bass2", "drum2" }));
		QVERIFY(rack->add(QStringLiteral("flute")).isEmpty());
		/* Its knobs its own, and a controller's by its own names. */
		snurra_bass_panel *second = qobject_cast<snurra_bass_panel *>(rack->panel(QStringLiteral("bass2")));
		snurra_bass_panel *first = qobject_cast<snurra_bass_panel *>(rack->panel(QStringLiteral("bass")));
		QVERIFY(first && second);
		const int was = first->value("density");
		QVERIFY(rack->take(QStringLiteral("bass2_density"), 1.0, 0, false, false));
		QCOMPARE(second->value("density"), 100);
		QCOMPARE(first->value("density"), was);
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass2/density")).toInt(), 100);
		QVERIFY(!rack->take(QStringLiteral("bass7_density"), 1.0, 0, false, false));
		/* Every one of them on, and sounding: set alike, the basses draw
		 * lines of their own. */
		for (snurra_bass_panel *one : { first, second }) {
			one->findChild<QDial *>(QStringLiteral("snurra-%1-density").arg(one->word()))->setValue(50);
			one->findChild<QDial *>(QStringLiteral("snurra-%1-motion").arg(one->word()))->setValue(80);
		}
		for (const QString &word : rack->devices()) {
			rack->panel(word)->set_on(true);
			snurra_follower *follower = rack->follower(word);
			QVERIFY2(follower && follower->on() && rack->panel(word)->on(), qPrintable(word));
		}
		QCOMPARE(engine->generators(), 8);
		snurra_bass_follower *one = rack->follower_as<snurra_bass_follower>("bass"), *two = rack->follower_as<snurra_bass_follower>("bass2");
		QVERIFY(one && two && one != two);
		/* On with nothing playing: the rack says what they wait for, and
		 * no more once something does; and so with its fader away. */
		QLabel *waiting = rack->findChild<QLabel *>(QStringLiteral("snurra-followers-waiting"));
		QVERIFY(waiting);
		QTRY_VERIFY(!waiting->isHidden() && waiting->text().contains(QLatin1String("nothing is playing")));
		deck->set_playing(true);
		QTRY_VERIFY_WITH_TIMEOUT(waiting->isHidden(), 3000);
		dj.set_crossfader(1);
		QTRY_VERIFY_WITH_TIMEOUT(!waiting->isHidden() && waiting->text().contains(QLatin1String("crossfader")), 3000);
		dj.set_crossfader(0);
		QTRY_VERIFY_WITH_TIMEOUT(waiting->isHidden(), 3000);
		QTRY_VERIFY_WITH_TIMEOUT(one->bar_now() >= 2 && two->bar_now() >= 2, 12000);
		int bars = 0, unlike = 0;
		for (int64_t bar = one->bar_now(); bar <= one->bar_now() + 1; ++bar) {
			snurra_bass_bar a, b;
			QTRY_VERIFY_WITH_TIMEOUT(one->notes_of(bar, a) && two->notes_of(bar, b), 3000);
			bool same = true;
			for (int s = 0; s < 16; ++s) same = same && a[size_t(s)].on == b[size_t(s)].on && (!a[size_t(s)].on || a[size_t(s)].pitch == b[size_t(s)].pitch);
			++bars;
			unlike += !same;
		}
		QVERIFY2(unlike == bars, qPrintable(QStringLiteral("%1 of %2 bars unlike").arg(unlike).arg(bars)));
		/* On ten bars and back nine, as a hand jumps: each plays on. */
		for (const int by : { 10, -9 }) {
			const int64_t from = two->bar_now();
			deck->seek_by(qint64(by) * 2000000);
			QTRY_VERIFY2_WITH_TIMEOUT(std::abs(two->bar_now() - (from + by)) <= 1, qPrintable(QStringLiteral("from %1 by %2 to %3").arg(from).arg(by).arg(two->bar_now())), 3000);
			for (snurra_bass_follower *bass : { one, two }) {
				snurra_bass_bar now;
				QTRY_VERIFY2_WITH_TIMEOUT(bass->notes_of(bass->bar_now(), now), qPrintable(QStringLiteral("silent after %1 bars").arg(by)), 1000);
			}
		}
		/* Moved, which stops none of them; and one taken out, by its
		 * button, the other playing on. */
		QVERIFY(rack->move(QStringLiteral("bass2"), -5));
		QCOMPARE(rack->devices(), QStringList({ "bass", "bass2", "drum", "chord", "guitar", "organ", "voice", "drum2" }));
		QVERIFY(!rack->move(QStringLiteral("bass"), -1));
		QVERIFY(one->on() && two->on());
		rack->findChild<QToolButton *>(QStringLiteral("snurra-bass-remove"))->click();
		QTRY_VERIFY(!rack->devices().contains(QStringLiteral("bass")));
		QCOMPARE(rack->follower_as<snurra_bass_follower>("bass2"), two);
		QVERIFY(two->on());
		QCOMPARE(engine->generators(), 8);   /* dying away */
		QTRY_COMPARE_WITH_TIMEOUT(engine->generators(), 7, 8000);
		/* The lowest number free: the first again, its knobs as they were. */
		QCOMPARE(rack->add(QStringLiteral("bass")), QStringLiteral("bass"));
		QCOMPARE(rack->panel(QStringLiteral("bass"))->value("density"), 50);
		QVERIFY(!rack->panel(QStringLiteral("bass"))->on());
		while (int(rack->devices().size()) < snurra_follower_rack::MOST) QVERIFY(!rack->add(QStringLiteral("drum")).isEmpty());
		QVERIFY(rack->add(QStringLiteral("drum")).isEmpty());
		QVERIFY(!rack->findChild<QToolButton *>(QStringLiteral("snurra-followers-add"))->isEnabled());
		for (int n = 3; rack->devices().contains(QStringLiteral("drum%1").arg(n)); ++n) QVERIFY(rack->remove(QStringLiteral("drum%1").arg(n)));
	}
	/* The decks gone, their followers leave the engine they shared. */
	QTRY_COMPARE_WITH_TIMEOUT(engine->generators(), 0, 8000);
	{
		snurra_dj again;
		QCOMPARE(again.followers()->devices(), QStringList({ "bass2", "drum", "chord", "guitar", "organ", "voice", "drum2", "bass" }));
		for (const QString &word : again.followers()->devices()) QVERIFY(again.followers()->remove(word));
	}
	{
		/* None is a choice too. */
		snurra_dj none;
		QCOMPARE(none.followers()->devices(), QStringList());
	}
	/* What the settings hold and cannot be: left out. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("followers/devices"), QStringLiteral("bass flute bass drum2 bass0"));
	{
		snurra_dj odd;
		QCOMPARE(odd.followers()->devices(), QStringList({ "bass", "drum2" }));
	}
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The rack wider than tall is a row, taller than wide a stack, each
 * device whole across the other way and none over another; folded, a
 * device is its head, and stays so.
 */
void embed_test::the_rack_is_a_row_or_a_stack_and_folds() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass", "drum" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("followers/devices"), QStringLiteral("bass drum bass2"));
	snurra_follower_rack rack(nullptr, nullptr);
	rack.show();
	QVERIFY(QTest::qWaitForWindowExposed(&rack));
	auto device = [&rack](const char *word) { return rack.findChild<QWidget *>(QStringLiteral("snurra-%1-device").arg(QLatin1String(word))); };
	QScrollArea *pane = rack.findChild<QScrollArea *>(QStringLiteral("snurra-follower-devices"));
	QVERIFY(pane && device("bass") && device("drum") && device("bass2"));
	for (const QSize &size : { QSize(1000, 380), QSize(860, 220), QSize(412, 700), QSize(317, 600) }) {
		rack.resize(size);
		QTest::qWait(60);
		QCOMPARE(rack.size(), size);
		const bool row = size.width() > size.height();
		const QString at = QStringLiteral(" at %1 x %2").arg(size.width()).arg(size.height());
		/* Laid out again: the devices' new sizes are set at once, their
		 * places a posted layout later, which under load came past the
		 * 60 ms and found drum over bass (2026-12-24, one run in six on a
		 * shared core after other tests). */
		auto in_order = [&] {
			QRect before;
			for (const char *word : { "bass", "drum", "bass2" }) {
				const QRect here = device(word)->geometry();
				if (before.isValid() && !(row ? here.left() > before.right() : here.top() > before.bottom())) return false;
				before = here;
			}
			return true;
		};
		QTRY_VERIFY2_WITH_TIMEOUT(in_order(), qPrintable(QStringLiteral("not one after another") + at), 3000);
		for (const char *word : { "bass", "drum", "bass2" }) {
			const QRect here = device(word)->geometry();
			/* Whole the way the rack does not scroll. */
			if (row) QVERIFY2(here.height() <= pane->viewport()->height(), qPrintable(QLatin1String(word) + at));
			else QVERIFY2(here.width() <= pane->viewport()->width(), qPrintable(QLatin1String(word) + at));
			/* In a stack every knob is there without a scroll of its own. */
			QScrollArea *knobs = device(word)->findChild<QScrollArea *>(QStringLiteral("snurra-%1-knobs").arg(QLatin1String(word)));
			QVERIFY(knobs);
			/* Once the pane has taken its new height: a turn or two of the
			 * event loop after the rack's. */
			if (!row || size.height() >= 380) QTRY_VERIFY2(knobs->verticalScrollBar()->maximum() == 0, qPrintable(QStringLiteral("%1: %2 hidden%3").arg(QLatin1String(word)).arg(knobs->verticalScrollBar()->maximum()).arg(at)));
			for (QToolButton *one : device(word)->findChildren<QToolButton *>())
				QVERIFY2(device(word)->rect().contains(QRect(one->mapTo(device(word), QPoint()), one->size())), qPrintable(one->objectName() + at));
		}
	}
	/* Folded: shorter in the stack, its knobs away, its switch there. */
	const int high = device("bass")->height();
	QToolButton *fold = rack.findChild<QToolButton *>(QStringLiteral("snurra-bass-fold"));
	fold->click();
	QTRY_VERIFY(device("bass")->height() < high / 3);
	QVERIFY(!rack.findChild<QDial *>(QStringLiteral("snurra-bass-density"))->isVisible());
	QVERIFY(rack.findChild<QToolButton *>(QStringLiteral("snurra-bass-on"))->isVisible());
	{
		snurra_follower_rack again(nullptr, nullptr);
		QVERIFY(again.panel(QStringLiteral("bass"))->folded() && !again.panel(QStringLiteral("drum"))->folded());
	}
	fold->click();
	QTRY_COMPARE(device("bass")->height(), high);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("bass/folded")));
	/* With no engine to play it, a follower does not say it is on. */
	rack.panel(QStringLiteral("bass"))->set_on(true);
	QVERIFY(!rack.panel(QStringLiteral("bass"))->on());
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * The overview (follower_overview.h): over the rack where there is the
 * height, a lane a device in the rack's order; a name pressed turns it on,
 * a lane pressed brings it into sight. Over a deck of Am F C G, each lane
 * that is on has what it will play, one off has none, and the chord over a
 * bar is the one the pad plays there.
 */
void embed_test::the_racks_overview_shows_every_follower_on_the_bars_to_come() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	QCOMPARE(snurra_chord_name(1u << 9 | 1u << 0 | 1u << 4), QStringLiteral("Am"));
	QCOMPARE(snurra_chord_name(1u << 5 | 1u << 9 | 1u << 0), QStringLiteral("F"));
	QCOMPARE(snurra_chord_name(1u << 7 | 1u << 11 | 1u << 2 | 1u << 5), QStringLiteral("G7"));
	QCOMPARE(snurra_chord_name(1u << 0 | 1u << 4 | 1u << 7 | 1u << 11), QStringLiteral("Cmaj7"));
	QCOMPARE(snurra_chord_name(0), QString());
	auto forget = [] {
		for (const char *group : { "followers", "bass", "drum", "chord", "guitar", "organ", "voice" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	{
		/* Laid out: over the devices where a device's least fits under it. */
		snurra_follower_rack rack(nullptr, nullptr);
		rack.resize(1000, 540);
		rack.show();
		QVERIFY(QTest::qWaitForWindowExposed(&rack));
		snurra_follower_overview *overview = rack.findChild<snurra_follower_overview *>(QStringLiteral("snurra-followers-overview"));
		QVERIFY(overview);
		QTRY_VERIFY(overview->isVisible());
		QScrollArea *pane = rack.findChild<QScrollArea *>(QStringLiteral("snurra-follower-devices"));
		QVERIFY(overview->geometry().bottom() < pane->geometry().top());
		QCOMPARE(overview->height(), overview->sizeHint().height());
		const QStringList words = rack.devices();
		QCOMPARE(words.size(), 6);
		for (int i = 0; i < words.size(); ++i) QVERIFY(overview->rect().contains(overview->lane_rect(i)) && overview->rect().contains(overview->name_rect(i)));
		/* A lane pressed: its device in sight, the pane scrolled to it. */
		QCOMPARE(pane->horizontalScrollBar()->value(), 0);
		QTest::mouseClick(overview, Qt::LeftButton, Qt::NoModifier, overview->lane_rect(int(words.size()) - 1).center());
		QTRY_VERIFY(pane->horizontalScrollBar()->value() > 0);
		/* One more: a lane more, the same height for each. */
		const int high = overview->height();
		QVERIFY(!rack.add(QStringLiteral("bass")).isEmpty());
		QTRY_COMPARE(overview->height() - high, overview->lane_rect(1).top() - overview->lane_rect(0).top());
		/* With the devices' own views there too, as they were without it. */
		for (const QString &word : rack.devices()) QVERIFY2(rack.findChild<QWidget *>(QStringLiteral("snurra-%1-view").arg(word))->isVisible(), qPrintable(word));
		/* Where it would take their views away, it gives way; and too low
		 * for it and a device, the knobs come first. */
		rack.resize(1000, 380);
		QTRY_VERIFY(!overview->isVisible());
		QVERIFY(rack.findChild<QWidget *>(QStringLiteral("snurra-bass-view"))->isVisible());
		rack.resize(1000, 200);
		QTRY_VERIFY(!overview->isVisible());
	}
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int played[4][3] = { { 69, 72, 76 }, { 72, 77, 81 }, { 72, 76, 79 }, { 74, 79, 83 } };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 48, [&](int i) {
			double v = 0;
			for (int n : played[(i / 96000) % 4]) v += std::sin(2 * M_PI * 440.0 * std::pow(2.0, (n - 69) / 12.0) * i / 48000);
			return int(4000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_follower_rack *rack = dj.followers();
	snurra_follower_overview *overview = rack->overview();
	const QStringList words = rack->devices();
	/* Turned on by their names in the overview. */
	for (const char *word : { "bass", "drum", "chord" }) {
		const int lane = int(words.indexOf(QLatin1String(word)));
		QVERIFY(lane >= 0);
		QVERIFY(!rack->panel(QLatin1String(word))->on());
		QTest::mouseClick(overview, Qt::LeftButton, Qt::NoModifier, overview->name_rect(lane).center());
		QVERIFY2(rack->panel(QLatin1String(word))->on(), word);
	}
	deck->set_playing(true);
	snurra_chord_follower *chords = rack->follower_as<snurra_chord_follower>("chord");
	QTRY_VERIFY_WITH_TIMEOUT(chords->bar_now() >= 1, 16000);
	QTRY_VERIFY_WITH_TIMEOUT(overview->marks(QStringLiteral("bass")) > 0 && overview->marks(QStringLiteral("drum")) > 0 && overview->marks(QStringLiteral("chord")) > 0, 4000);
	QCOMPARE(overview->marks(QStringLiteral("guitar")), 0);
	QVERIFY(!rack->made(QStringLiteral("guitar")));   /* not made for a view */
	/* The chord over the next bar is the pad's, its root the one played. */
	const char *roots[4] = { "A", "F", "C", "G" };
	const int64_t next = chords->bar_now() + 1;
	snurra_chord_bar bar;
	QTRY_VERIFY_WITH_TIMEOUT(chords->chords_of(next, bar) && bar[0].on, 4000);
	const QString said = overview->chord_of(next, 0);
	QCOMPARE(said, snurra_chord_name(bar[0].mask));
	QVERIFY2(said.startsWith(QLatin1String(roots[next % 4])) && (said.size() == 1 || said[1] == QLatin1Char('m') || said[1].isDigit()), qPrintable(said));
	/* Off by its name again: its lane empty. */
	QTest::mouseClick(overview, Qt::LeftButton, Qt::NoModifier, overview->name_rect(int(words.indexOf(QStringLiteral("bass")))).center());
	QVERIFY(!rack->panel(QStringLiteral("bass"))->on());
	QCOMPARE(overview->marks(QStringLiteral("bass")), 0);
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/*
 * A follower's knobs: each one's value read where its word is while it is
 * turned, as a person reads it -- a note, bars, a side of the middle --
 * the word lit while it is turned from its default; reset puts every knob
 * and the instrument back, keeping nothing, and leaves the level.
 */
void embed_test::a_followers_knobs_say_their_values_and_reset() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	snurra_follower_rack rack(nullptr, nullptr);
	rack.resize(1000, 460);
	rack.show();
	QVERIFY(QTest::qWaitForWindowExposed(&rack));
	snurra_follower_panel *bass = rack.panel(QStringLiteral("bass"));
	QAbstractSlider *busy = rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-density"));
	QLabel *said = rack.findChild<QLabel *>(QStringLiteral("snurra-bass-density-said"));
	QToolButton *reset = bass->reset_button();
	QVERIFY(busy && said && reset && reset->objectName() == QStringLiteral("snurra-bass-reset"));
	/* As made: nothing to reset, nothing kept, the word as it is. */
	QVERIFY(!reset->isEnabled());
	QCOMPARE(said->text(), QStringLiteral("BUSY"));
	const QColor plain = said->palette().color(QPalette::WindowText);
	QVERIFY(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).childGroups().indexOf(QStringLiteral("bass")) < 0);
	const int home = busy->value();
	busy->setValue(home == 70 ? 71 : 70);
	const QString value = QString::number(busy->value());
	QCOMPARE(said->text(), value);
	QVERIFY(busy->toolTip().contains(value));
	QVERIFY(reset->isEnabled());
	QTRY_COMPARE_WITH_TIMEOUT(said->text(), QStringLiteral("BUSY"), 3000);
	QVERIFY(said->palette().color(QPalette::WindowText) != plain);
	/* Read as a person reads them. */
	rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-lowest"))->setValue(40);
	QCOMPARE(bass->value_text("lowest"), QStringLiteral("E2"));
	rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-push"))->setValue(-30);
	QCOMPARE(bass->value_text("push"), QStringLiteral("-30"));
	rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-phrase"))->setValue(2);
	QCOMPARE(bass->value_text("phrase"), QStringLiteral("4"));
	QComboBox *voice = rack.findChild<QComboBox *>(QStringLiteral("snurra-bass-voice"));
	voice->setCurrentIndex(2);
	QAbstractSlider *level = bass->slider("level");
	level->setValue(33);
	/* Reset: all back but the level, and nothing of them kept. */
	reset->click();
	QCOMPARE(busy->value(), home);
	QCOMPARE(voice->currentIndex(), 0);
	QCOMPARE(level->value(), 33);
	QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
	for (const char *key : { "bass/density", "bass/lowest", "bass/push", "bass/phrase", "bass/voice" }) QVERIFY2(!kept.contains(QLatin1String(key)), key);
	QCOMPARE(kept.value(QStringLiteral("bass/level")).toInt(), 33);
	QVERIFY(!reset->isEnabled());
	QCOMPARE(said->palette().color(QPalette::WindowText), plain);
	/* The level is the mix's: it alone leaves reset with nothing to do. */
	QVERIFY(!bass->reset());
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

namespace {
/* WCAG's contrast of two colours, 1 to 21. */
double contrast_of(const QColor &one, const QColor &other) {
	auto luminance = [](const QColor &c) {
		auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
		return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF());
	};
	const double a = luminance(one), b = luminance(other);
	return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

/* The colour in `area` of `image` that stands most off `ground`. */
QColor most_off(const QImage &image, const QRect &area, const QColor &ground) {
	QColor most = ground;
	for (int y = area.top(); y <= area.bottom(); ++y)
		for (int x = area.left(); x <= area.right(); ++x)
			if (image.rect().contains(x, y) && contrast_of(image.pixelColor(x, y), ground) > contrast_of(most, ground)) most = image.pixelColor(x, y);
	return most;
}
}

/*
 * A word lit over a turned knob, and the overview's names of followers
 * that are off, read on a light desktop as on a dark one: lit in the
 * highlight made lighter, a turned knob's word was a pale blue on pale
 * grey, and the names and a device's view's "Off" in the disabled text
 * all but white on white (seen on a virtual screen, 2026-12-24). Each at 3 to 1 at least, WCAG's for
 * large or bold text, so short of the 4.5 for body text a small word is
 * not held to.
 */
void embed_test::a_followers_words_read_on_a_light_and_a_dark_desktop() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	const QPalette was = QApplication::palette();
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	for (const bool dark : { false, true }) {
		QApplication::setPalette(dark ? qtkit_dark_palette() : QApplication::style()->standardPalette());
		snurra_follower_rack rack(nullptr, nullptr);
		rack.resize(1000, 700);
		rack.show();
		QVERIFY(QTest::qWaitForWindowExposed(&rack));
		QAbstractSlider *busy = rack.findChild<QAbstractSlider *>(QStringLiteral("snurra-bass-density"));
		QLabel *said = rack.findChild<QLabel *>(QStringLiteral("snurra-bass-density-said"));
		QVERIFY(busy && said);
		busy->setValue(busy->value() == 70 ? 71 : 70);
		const QColor lit = said->palette().color(QPalette::WindowText), ground = said->palette().color(QPalette::Window);
		QVERIFY2(contrast_of(lit, ground) >= 3, qPrintable(QStringLiteral("%1: a lit word %2 on %3, %4 to 1").arg(dark ? "dark" : "light", lit.name(), ground.name()).arg(contrast_of(lit, ground), 0, 'f', 2)));
		snurra_follower_overview *overview = rack.findChild<snurra_follower_overview *>();
		QVERIFY(overview && overview->isVisible());
		const QImage drawn = overview->grab().toImage();
		const QColor base = overview->palette().color(QPalette::Base);
		/* The name's own part, above the level's line under it. */
		const QColor name = most_off(drawn, overview->name_rect(0).adjusted(2, 1, -2, -4), base);
		QVERIFY2(contrast_of(name, base) >= 3, qPrintable(QStringLiteral("%1: a name off %2 on %3, %4 to 1").arg(dark ? "dark" : "light", name.name(), base.name()).arg(contrast_of(name, base), 0, 'f', 2)));
		/* And a device's own view saying it is off. */
		QWidget *view = rack.findChild<QWidget *>(QStringLiteral("snurra-bass-view"));
		QVERIFY(view && view->isVisible());
		const QColor off = most_off(view->grab().toImage(), view->rect(), base);
		QVERIFY2(contrast_of(off, base) >= 3, qPrintable(QStringLiteral("%1: \"Off\" %2 on %3, %4 to 1").arg(dark ? "dark" : "light", off.name(), base.name()).arg(contrast_of(off, base), 0, 'f', 2)));
	}
	forget();
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * The overview's names are lit while their followers are on: turned on by
 * its own switch with no deck playing, the bass was drawn off until a
 * deck played -- the overview drew itself again only while one did (seen
 * 2026-12-24). And a level moved shows on the line under its name.
 */
void embed_test::the_racks_overview_is_drawn_again_when_a_follower_is_turned_on() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	auto forget = [] {
		for (const char *group : { "followers", "bass" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	snurra_follower_rack rack(nullptr, nullptr);
	rack.resize(1000, 700);
	rack.show();
	QVERIFY(QTest::qWaitForWindowExposed(&rack));
	snurra_follower_overview *overview = rack.findChild<snurra_follower_overview *>();
	QVERIFY(overview && overview->isVisible());
	struct counter : QObject {
		int paints = 0;
		bool eventFilter(QObject *, QEvent *event) override {
			if (event->type() == QEvent::Paint) ++paints;
			return false;
		}
	} painted;
	overview->installEventFilter(&painted);
	QTest::qWait(150);
	painted.paints = 0;
	/* No engine: the switch goes back off, and is drawn so twice. */
	rack.panel(QStringLiteral("bass"))->on_button()->click();
	QTRY_VERIFY_WITH_TIMEOUT(painted.paints > 0, 1000);
	painted.paints = 0;
	rack.panel(QStringLiteral("bass"))->slider("level")->setValue(20);
	QTRY_VERIFY_WITH_TIMEOUT(painted.paints > 0, 1000);
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * A knob's name on its face reads on the face the style draws, on a dark
 * desktop as on a light one, and fits it: the decks' "mix" and "tone"
 * were white on the light grey face Fusion draws on a dark desktop, and
 * the sound pads' "Hardness" ran off its knob (seen 2026-12-24).
 */
void embed_test::a_knobs_caption_reads_on_its_face_and_fits_it() {
	const QPalette was = QApplication::palette();
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	for (const bool dark : { false, true }) {
		QApplication::setPalette(dark ? qtkit_dark_palette() : QApplication::style()->standardPalette());
		QWidget window;
		snurra_knob *knob = new snurra_knob(&window);
		knob->setFixedSize(44, 44);
		window.resize(60, 60);
		window.show();
		QVERIFY(QTest::qWaitForWindowExposed(&window));
		/* The face as drawn with no word on it. */
		const QColor face = knob->grab().toImage().pixelColor(22, 22);
		knob->set_caption(QStringLiteral("Hardness"));
		const QColor caption = knob->caption_colour();
		QVERIFY2(contrast_of(caption, face) >= 3, qPrintable(QStringLiteral("%1: the caption %2 on a face %3, %4 to 1").arg(dark ? "dark" : "light", caption.name(), face.name()).arg(contrast_of(caption, face), 0, 'f', 2)));
		const int wide = QFontMetrics(knob->caption_font()).horizontalAdvance(QStringLiteral("Hardness"));
		QVERIFY2(wide <= 44, qPrintable(QStringLiteral("\"Hardness\" %1 wide on a knob of 44").arg(wide)));
	}
}

/*
 * The X-Y surface's eighths show on a dark desktop: drawn in the palette's
 * Mid, which a dark palette makes as dark as the ground, they were not
 * there at all (seen 2026-12-24).
 */
void embed_test::the_touch_pads_eighths_show_on_a_dark_desktop() {
	const QPalette was = QApplication::palette();
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	for (const bool dark : { false, true }) {
		QApplication::setPalette(dark ? qtkit_dark_palette() : QApplication::style()->standardPalette());
		snurra_touch_pad pad;
		pad.resize(400, 340);
		pad.show();
		QVERIFY(QTest::qWaitForWindowExposed(&pad));
		QWidget *surface = pad.surface_widget();
		const QImage drawn = surface->grab().toImage();
		const QColor base = surface->palette().color(QPalette::Base);
		/* An eighth's line, away from the cross where the finger last was. */
		const int x = surface->width() / 8, y = surface->height() / 8 + 5;
		const QColor line = most_off(drawn, QRect(x - 1, y, 3, 1), base);
		QVERIFY2(contrast_of(line, base) >= 1.4, qPrintable(QStringLiteral("%1: the eighths %2 on %3, %4 to 1").arg(dark ? "dark" : "light", line.name(), base.name()).arg(contrast_of(line, base), 0, 'f', 2)));
	}
}

/*
 * The drawer (follower_drawer.h): pulled out by its handle over the decks
 * beside the mixer, in line with the channels' faders; its strips are the
 * rack's own controls, either moving the other; a device added has a
 * strip, and one taken out none; away with the mixer on a phone.
 */
void embed_test::the_followers_levels_pull_out_beside_the_mixer() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	auto forget = [] {
		for (const char *group : { "followers", "bass", "bass2" }) QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QLatin1String(group));
	};
	forget();
	auto clean = qScopeGuard(forget);
	{
		snurra_dj dj;
		dj.resize(1200, 760);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QWidget *mixer = dj.findChild<QWidget *>(QStringLiteral("snurra-mixer"));
		QToolButton *handle = dj.findChild<QToolButton *>(QStringLiteral("snurra-follower-drawer-handle"));
		QWidget *drawer = dj.findChild<QWidget *>(QStringLiteral("snurra-follower-drawer"));
		QVERIFY(mixer && handle && drawer);
		QTRY_VERIFY(handle->isVisible() && !drawer->isVisible());
		handle->click();
		QTRY_VERIFY(drawer->isVisible());
		QTest::qWait(60);
		const QRect beside(mixer->mapTo(&dj, QPoint()), mixer->size()), out = drawer->geometry();
		QVERIFY2(out.left() == beside.right() + 1 || out.right() == beside.left() - 1, qPrintable(QStringLiteral("%1..%2 beside %3..%4").arg(out.left()).arg(out.right()).arg(beside.left()).arg(beside.right())));
		QVERIFY(out.left() > beside.right() && handle->mapTo(&dj, QPoint()).x() > beside.center().x());
		QVERIFY(out.top() == beside.top() && out.height() == beside.height() && dj.rect().contains(out));
		auto named = [&dj](const char *name) { return dj.findChild<QAbstractSlider *>(QString::fromLatin1(name)); };
		QAbstractSlider *strip = named("snurra-bass-strip-level"), *level = named("snurra-bass-level");
		QVERIFY(strip && level && strip->value() == level->value());
		/* Long: more than half the drawer. */
		QVERIFY2(strip->height() > out.height() / 2, qPrintable(QString::number(strip->height())));
		strip->setValue(33);
		QCOMPARE(level->value(), 33);
		level->setValue(44);
		QCOMPARE(strip->value(), 44);
		QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("bass/level")).toInt(), 44);
		named("snurra-bass-strip-dynamics")->setValue(70);
		QCOMPARE(named("snurra-bass-dynamics")->value(), 70);
		/* On there is on in the rack, and heard so. */
		QToolButton *on = dj.findChild<QToolButton *>(QStringLiteral("snurra-bass-strip-on"));
		on->click();
		QVERIFY(dj.followers()->panel(QStringLiteral("bass"))->on());
		QCOMPARE(dj.followers()->follower(QStringLiteral("bass"))->dynamics(), 0.7f);
		dj.followers()->panel(QStringLiteral("bass"))->set_on(false);
		QVERIFY(!on->isChecked());
		QVERIFY(!dj.followers()->add(QStringLiteral("bass")).isEmpty());
		QVERIFY(named("snurra-bass2-strip-level"));
		QVERIFY(dj.followers()->remove(QStringLiteral("bass2")));
		QTRY_VERIFY(!named("snurra-bass2-strip-level"));
		/* The window made narrow enough for a phone: away with the mixer. */
		dj.resize(412, 760);
		QTRY_VERIFY(!mixer->isVisible() && !drawer->isVisible());
		dj.resize(1200, 760);
		QTRY_VERIFY(mixer->isVisible() && drawer->isVisible());
	}
	snurra_dj again;
	QVERIFY(again.findChild<QToolButton *>(QStringLiteral("snurra-follower-drawer-handle"))->isChecked());
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/*
 * "Dynamics" (follower.h): with the music at its usual loudness a
 * follower sounds as it does without; with the music 20 dB down, at 1 it
 * is 20 dB down with it, at a half 10, at 0 as it was; with none, gone.
 */
void embed_test::dynamics_takes_a_follower_down_with_the_music() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	struct steady : snurra_follower {
		steady() : snurra_follower("other", true) {}
		~steady() override { stop(); }
		void take_asked() override {}
		void forget() override {}
		void hear(int64_t, const float *, int64_t, const float *, int64_t, int) override {}
		bool heard(int64_t) const override { return true; }
		void forget_before(int64_t) override {}
		void fill_in(int64_t, const lead_t &, const snurra_fill &, const std::array<uint32_t, 16> *, std::array<uint32_t, 16> &) override {}
		void land(int64_t, const lead_t &, std::array<uint32_t, 16> &) override {}
		void arrange(snurra_playing, std::array<uint32_t, 16> &) override {}
		std::array<uint32_t, 16> compose(int64_t, const lead_t &) override { return {}; }
		void begin_step(int64_t, uint32_t, int, int) override {}
		double act(double, int) override { return NEVER; }
		void let_go() override {}
		void sound(float *out, int frames, int) override {
			for (int i = 0; i < 2 * frames; ++i) out[i] += 0.5f;
		}
	};
	auto heard = [](float dynamics, float power) {
		steady one;
		one.set_dynamics(dynamics);
		std::vector<float> out(2 * 3000);
		for (int block = 0; block < 100; ++block) {
			std::fill(out.begin(), out.end(), 0.0f);
			one.music(power, 3000, 48000);
			one.render_add(out.data(), 3000, 48000, block * 62500);
		}
		return out.back();
	};
	const float usual = 0.047f;
	QCOMPARE(heard(0, usual), 0.5f);
	QCOMPARE(heard(0, 0), 0.5f);
	QVERIFY2(std::abs(heard(1, usual) - 0.5f) < 0.01f, qPrintable(QString::number(heard(1, usual))));
	QVERIFY2(std::abs(heard(1, usual / 100) - 0.05f) < 0.005f, qPrintable(QString::number(heard(1, usual / 100))));
	QVERIFY2(std::abs(heard(0.5f, usual / 100) - 0.158f) < 0.01f, qPrintable(QString::number(heard(0.5f, usual / 100))));
	QVERIFY(heard(1, 0) < 1e-4f);
	QVERIFY(heard(1, usual * 100) < 1.01f);
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

/*
 * The search over a library of the holder's size, under folders, where a
 * letter held the window for 30 s (2026-12-16): the tree was remade for
 * each run of rows the search took out. Each within a second, on a
 * machine much slower than it needs to be.
 */
void embed_test::a_letter_typed_over_ten_thousand_tunes_is_quick() {
	QTemporaryDir dir;
	const QStringList words{ "love", "night", "groove", "remix", "house", "live", "Bob", "funk", "sun", "baby", "disco", "original", "mix", "dub", "soul" };
	int with_love = 0;
	for (int i = 0; i < 10000; ++i) {
		const QString folder = dir.path() + QStringLiteral("/%1").arg(i / 12);
		if (i % 12 == 0) QVERIFY(QDir().mkpath(folder));
		const QString name = QStringLiteral("%1 - %2 %3.mp3").arg(i).arg(words[i * 7 % 15], words[i * 3 % 13]);
		with_love += name.contains(QLatin1String("love"));
		QFile file(folder + QLatin1Char('/') + name);
		QVERIFY(file.open(QIODevice::WriteOnly));
	}
	snurra_library library(dir.path());
	library.show();
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 30000);
	for (snurra_library::view_t view : { snurra_library::list_view, snurra_library::tree_view, snurra_library::folder_view }) {
		library.set_view(view);
		for (const char *typed : { "l", "love", "", "bob sun", "" }) {
			QElapsedTimer took;
			took.start();
			library.set_search(QString::fromLatin1(typed));
			QCoreApplication::processEvents();
			QVERIFY2(took.elapsed() < 1000, qPrintable(QStringLiteral("\"%1\" took %2 ms in view %3").arg(QLatin1String(typed)).arg(took.elapsed()).arg(view)));
			if (view != snurra_library::folder_view && qstrcmp(typed, "love") == 0) QCOMPARE(int(library.shown().size()), with_love);
		}
	}
}

/*
 * A tune put into the folder while it is shown is listed, in a folder new
 * too, with its name searched by; one deleted, gone; the one chosen still
 * chosen; and a folder that cannot be reached leaves the list as it was.
 */
void embed_test::the_browser_sees_what_comes_and_goes() {
	QTemporaryDir dir;
	const QString top = dir.path() + QStringLiteral("/music");
	QVERIFY(QDir().mkpath(top + QStringLiteral("/old")));
	auto put = [&top](const QString &name) {
		QFile file(top + QLatin1Char('/') + name);
		return file.open(QIODevice::WriteOnly) && file.write(make_wav_of(4800, [](int) { return 0; })) > 0;
	};
	QVERIFY(put(QStringLiteral("old/first.wav")) && put(QStringLiteral("old/second.wav")));
	snurra_library library(top);
	library.show();
	QTRY_VERIFY(!library.scanning() && library.shown().size() == 2);
	library.choose_row(1);
	QCOMPARE(library.current(), top + QStringLiteral("/old/second.wav"));
	QTest::qWait(30);   /* a folder's time is to the millisecond */
	QVERIFY(put(QStringLiteral("old/third.wav")));
	QVERIFY(QDir().mkpath(top + QStringLiteral("/new/deep")) && put(QStringLiteral("new/deep/fourth.wav")) && put(QStringLiteral("notes.txt")));
	library.look_again();
	QTRY_COMPARE(library.shown().size(), 4);
	QVERIFY(library.shown().contains(top + QStringLiteral("/new/deep/fourth.wav")));
	QCOMPARE(library.current(), top + QStringLiteral("/old/second.wav"));
	library.set_search(QStringLiteral("fourth"));
	QCOMPARE(library.shown().size(), 1);
	library.set_search(QString());
	QVERIFY(QFile::remove(top + QStringLiteral("/old/first.wav")) && QDir(top + QStringLiteral("/new")).removeRecursively());
	QTRY_VERIFY2(([&] {
		library.look_again();
		QTest::qWait(50);
		return library.shown().size() == 2;
	}()), qPrintable(library.shown().join(QLatin1Char(' '))));
	/* The whole of it out of reach, and back. */
	QVERIFY(QDir().rename(top, dir.path() + QStringLiteral("/away")));
	library.look_again();
	QTest::qWait(300);
	QCOMPARE(library.shown().size(), 2);
	QVERIFY(QDir().rename(dir.path() + QStringLiteral("/away"), top));
	QVERIFY(put(QStringLiteral("old/fifth.wav")));
	QTRY_VERIFY(([&] {
		library.look_again();
		QTest::qWait(50);
		return library.shown().size() == 3;
	}()));
	/* Come back to by its window, it looks by itself. */
	QTest::qWait(2100);
	QVERIFY(put(QStringLiteral("old/sixth.wav")));
	QEvent back(QEvent::WindowActivate);
	QCoreApplication::sendEvent(&library, &back);
	QTRY_COMPARE(library.shown().size(), 4);
}

/*
 * Music and films told apart by the sign before the name: by a file's
 * type at first, and by what it holds once read -- an .mp4 of sound alone
 * is music, and so is an .mp3 with a cover.
 */
void embed_test::the_browser_says_which_is_a_film() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir;
	auto made = [&](const QStringList &args) {
		QProcess encode;
		encode.start(ffmpeg, QStringList{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" } + args);
		return encode.waitForFinished(30000) && encode.exitCode() == 0;
	};
	const QStringList sound{ "-f", "lavfi", "-i", "sine=d=1" }, picture{ "-f", "lavfi", "-i", "testsrc2=s=160x120:r=10:d=1" };
	QVERIFY(made(sound + picture + QStringList{ "-map", "0", "-map", "1", "-c:v", "mpeg4", "-c:a", "aac", dir.filePath("film.mp4") }));
	QVERIFY(made(sound + QStringList{ "-c:a", "aac", dir.filePath("only sound.mp4") }));
	QVERIFY(made(sound + QStringList{ "-f", "lavfi", "-i", "color=s=64x64:d=0.1", "-map", "0", "-map", "1", "-frames:v", "1", "-c:v", "mjpeg", "-disposition:v:0",
	                                  "attached_pic", "-id3v2_version", "3", dir.filePath("cover.mp3") }));
	snurra_library library(dir.path());
	library.show();
	QTRY_COMPARE(library.shown().size(), 3);
	QTreeView *list = qobject_cast<QTreeView *>(library.list());
	QVERIFY(list);
	auto kind = [&](const QString &name) {
		for (int row = 0; row < list->model()->rowCount(); ++row) {
			const QModelIndex at = list->model()->index(row, 0);
			if (!at.data().toString().startsWith(name)) continue;
			if (at.data(Qt::DecorationRole).value<QPixmap>().isNull()) return QStringLiteral("no sign");
			return at.data(Qt::ToolTipRole).toString().section(QLatin1Char('\n'), 1, 1);
		}
		return QString();
	};
	QTRY_COMPARE(kind(QStringLiteral("only sound")), QStringLiteral("Music"));
	QCOMPARE(kind(QStringLiteral("film")), QStringLiteral("Video"));
	QCOMPARE(kind(QStringLiteral("cover")), QStringLiteral("Music"));
}

/*
 * Cues found by themselves (sections.h): a track with none lands on a
 * deck and has its first beat, drop, breakdown, second drop and outro on
 * its pads, named so, and nothing kept as the person's. One renamed, they
 * are the person's: the next deck has them as they were left. All
 * cleared, they stay away until asked for; and off, none are looked for.
 */
void embed_test::a_decks_cues_are_found_and_named_until_a_hand_takes_them() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("cues")); });
	const int part[] = { 8, 8, 8, 8, 8 };   /* bars: thin, full, no bass, full, thin */
	auto make = [&](const QString &name) {
		const QString path = dir.filePath(name);
		QFile file(path);
		if (!file.open(QIODevice::WriteOnly)) return QString();
		file.write(make_wav_of(40 * 4 * 24000, [&part](int i) {
			int bar = i / 96000, at = 0;
			while (at < 4 && bar >= part[at]) bar -= part[at++];
			const bool bass = at == 1 || at == 3, rest = at > 0 && at < 4;
			/* 6.9 kHz: parts are found from what is under 11. */
			return int(500 * std::sin(i * 0.9) + (rest ? 3000 * std::sin(2 * M_PI * 440 * i / 48000.0) : 0) + (bass ? 12000 * std::sin(2 * M_PI * 55 * i / 48000.0) : 0));
		}));
		file.close();
		snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
		return path;
	};
	const QString path = make(QStringLiteral("parts.wav")), other = make(QStringLiteral("other.wav"));
	QVERIFY(!path.isEmpty() && !other.isEmpty());
	auto deck_with = [](snurra_dj &dj, const QString &track) {
		snurra_media media;
		media.path = track;
		dj.load(0, media);
		return dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	};
	auto said = [](const snurra_tile *tile) {
		QStringList all;
		for (int i = 0; i < snurra_tile::HOT_CUES; ++i)
			if (tile->hot_cue_us(i) >= 0) all << QStringLiteral("%1 %2 %3").arg(i + 1).arg(tile->hot_cue_name(i)).arg(tile->hot_cue_us(i) / 2000000);
		return all.join(QStringLiteral(", "));
	};
	const QString found = QStringLiteral("1 first beat 0, 2 drop 8, 3 breakdown 16, 4 drop 2 24, 5 outro 32");
	const QString key = snurra_kept_key(path, -1), file = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/snurra/hot-cues.ini");
	{
		snurra_dj dj;
		dj.show();
		snurra_tile *tile = deck_with(dj, path);
		QVERIFY(tile);
		QTRY_COMPARE_WITH_TIMEOUT(said(tile), found, 15000);
		QVERIFY(tile->hot_cues_found());
		QVERIFY(!QSettings(file, QSettings::IniFormat).contains(key));
		tile->set_hot_cue_name(1, QStringLiteral("hands up"));
		QVERIFY(!tile->hot_cues_found() && QSettings(file, QSettings::IniFormat).contains(key));
		/* A name like markup in its tooltip as it is written (qtkit_plain.h). */
		tile->set_hot_cue_name(2, QStringLiteral("<b>loud</b> & low"));
		bool told = false;
		for (QToolButton *pad : tile->findChildren<QToolButton *>())
			if (pad->accessibleName() == QLatin1String("Hot cue 3")) told = pad->toolTip().contains(QLatin1String("<b>loud</b> & low"));
		QVERIFY(told);
		tile->set_hot_cue_name(2, QStringLiteral("breakdown"));
	}
	const QString mine = QString(found).replace(QStringLiteral("2 drop 8"), QStringLiteral("2 hands up 8"));
	{
		snurra_dj dj;
		dj.show();
		snurra_tile *tile = deck_with(dj, path);
		QCOMPARE(said(tile), mine);
		QTest::qWait(300);
		QCOMPARE(said(tile), mine);
		/* One cleared and asked for: it alone comes back. */
		tile->clear_hot_cue(2);
		QTRY_VERIFY(tile->beats().valid());
		tile->find_hot_cues();
		QTRY_COMPARE_WITH_TIMEOUT(said(tile), mine, 10000);
		for (int i = 0; i < snurra_tile::HOT_CUES; ++i) tile->clear_hot_cue(i);
	}
	{
		snurra_dj dj;
		dj.show();
		snurra_tile *tile = deck_with(dj, path);
		QTRY_VERIFY(tile->beats().valid());
		QTest::qWait(300);
		/* Cleared by hand: none of them back by itself. */
		QVERIFY2(said(tile).isEmpty(), qPrintable(said(tile)));
		tile->find_hot_cues();
		QTRY_COMPARE_WITH_TIMEOUT(said(tile), found, 10000);
		snurra_tile::set_finds_hot_cues(false);
	}
	{
		snurra_dj dj;
		dj.show();
		snurra_tile *tile = deck_with(dj, other);
		QTRY_VERIFY(tile->beats().valid());
		QTest::qWait(500);
		QVERIFY(said(tile).isEmpty());
	}
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The catchiness meter over what goes out (rating.h), fed faster than it
 * plays: four chords coming round are rated over notes that never do, the
 * voice said makes the number sure, silence has none, and what comes
 * after it is rated by itself. On the decks, its button starts it on the
 * engine's own output, its window closed leaves it going, and pressed
 * again it ends.
 */
void embed_test::the_set_is_rated_as_it_plays() {
#ifdef CONFIG_SNURRA_DJ
	snurra_tap tap;
	snurra_rating rating(&tap, 48000);
	QSignalSpy changed(&rating, &snurra_rating::changed);
	int64_t at = 0;
	std::mt19937 random(5);
	std::array<int, 3> chord{ 57, 60, 64 };
	auto feed = [&](int seconds, int kind) {   /* 0 silence, 1 a loop, 2 never the same */
		std::vector<float> block(2 * 48000);
		for (int s = 0; s < seconds; ++s) {
			for (int i = 0; i < 48000; ++i, ++at) {
				const int64_t beat = at / 24000;
				if (at % 24000 == 0) {
					static const std::array<int, 3> loop[4] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
					if (kind == 1) chord = loop[beat / 4 % 4];
					else
						for (int &note : chord) note = 48 + int(random() % 24);
				}
				double v = 0;
				for (int note : chord) v += 0.1 * std::sin(2 * M_PI * 440 * std::pow(2.0, (note - 69) / 12.0) * double(at) / 48000);
				const double in_beat = double(at % 24000) / 48000;
				v += 0.4 * std::sin(2 * M_PI * 55 * in_beat) * std::exp(-in_beat * 12);
				block[size_t(2 * i)] = block[size_t(2 * i + 1)] = kind ? float(v) : 0.0f;
			}
			tap.put(block.data(), 48000);
			/* The ring holds eight: taken before more is put, however
			 * slow the machine. */
			if (s % 4 == 3)
				while (tap.waiting() > 0) QTest::qWait(20);
		}
		while (tap.waiting() > 0) QTest::qWait(20);
	};
	feed(20, 1);
	QCOMPARE(rating.now(), -1);   /* too little to say */
	feed(80, 1);
	QTRY_VERIFY_WITH_TIMEOUT(rating.now() >= 0, 10000);
	QTest::qWait(1500);
	const int loop = rating.now();
	QVERIFY(!rating.rated().back().sure && rating.rated().back().parts.repeat > 0.9f);
	rating.set_voice(0.9);
	feed(8, 1);
	QTRY_VERIFY_WITH_TIMEOUT(rating.rated().back().sure, 10000);
	rating.set_voice(-1);
	feed(8, 0);
	QTRY_COMPARE_WITH_TIMEOUT(rating.now(), -1, 5000);
	const size_t before = rating.rated().size();
	feed(80, 2);
	QTRY_VERIFY_WITH_TIMEOUT(rating.rated().size() > before && rating.now() >= 0, 10000);
	QTest::qWait(1500);
	QVERIFY2(rating.now() < loop - 20, qPrintable(QStringLiteral("a loop %1, never the same %2").arg(loop).arg(rating.now())));
	QVERIFY(rating.best() >= 0 && rating.rated()[size_t(rating.best())].score >= loop && rating.average() < loop + 1);
	QVERIFY(changed.count() >= 4);

	snurra_dj dj;
	dj.show();
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-rating-toggle"));
	QDialog *window = dj.findChild<QDialog *>(QStringLiteral("snurra-rating-window"));
	QVERIFY(button && window && !window->isVisible());
	button->click();
	QTRY_VERIFY(window->isVisible());
	window->close();
	QVERIFY(button->isChecked());
	button->click();
	QVERIFY(!window->isVisible() && !button->isChecked());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The beat lights (deck_waves.h): kicks at 120 BPM played on a deck are
 * heard on the beat by its lamp and by the output's, held against a grid
 * that is right; against one a quarter beat out the lamps say so -- they
 * come from the sound, not the grid.
 */
void embed_test::the_beat_lights_show_a_grid_that_is_wrong() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("kicks.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [](int i) {
			const double t = double(i % 24000) / 48000;
			return int(16000 * std::sin(2 * M_PI * 55 * t) * std::exp(-t * 14) + 1500 * std::sin(2 * M_PI * 700 * i / 48000.0));
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.resize(1200, 760);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(tile && tile->beats().valid() && tile->deck()->length() > 0, 10000);
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>();
	QVERIFY(waves && waves->fill && waves->fill_output);
	dj.set_crossfader(-1);
	tile->set_playing(true);
	/* How far the kicks seen over two seconds were from the beat, at the
	 * median, on the deck and on the output; and how many. */
	auto seen = [&](bool output, int &count) {
		std::vector<double> off;
		double before = 1e9;
		QElapsedTimer t;
		t.start();
		while (t.elapsed() < 2200) {
			snurra_deck_waves::deck where;
			waves->fill(0, where);
			snurra_deck_waves::lights_t lights = where.lights;
			if (output) waves->fill_output(lights);
			if (lights.hit_ms >= 0 && lights.hit_ms < before) off.push_back(std::abs(lights.hit_off));
			before = lights.hit_ms;
			QTest::qWait(8);
		}
		count = int(off.size());
		std::sort(off.begin(), off.end());
		return off.empty() ? -1.0 : off[off.size() / 2];
	};
	QTest::qWait(800);
	int count = 0;
	for (const bool output : { false, true }) {
		const double off = seen(output, count);
		QVERIFY2(count >= 3 && count <= 6 && off < 0.06, qPrintable(QStringLiteral("%1 kicks, %2 off, output %3").arg(count).arg(off).arg(output)));
	}
	tile->set_beats(snurra_beat_grid{ 24000, 6000, 10, 48000 });
	for (const bool output : { false, true }) {
		const double off = seen(output, count);
		QVERIFY2(count >= 3 && off > 0.17, qPrintable(QStringLiteral("a quarter out: %1 kicks, %2 off, output %3").arg(count).arg(off).arg(output)));
	}
	/* Drawn: the deck's in its lane, the output's at the other end. */
	const QRectF lane = waves->lights_rect(0), all = waves->lights_rect(-1);
	QVERIFY(QRectF(waves->rect()).contains(lane) && QRectF(waves->rect()).contains(all) && !lane.intersects(all));
	tile->set_playing(false);
	QTest::qWait(300);
	snurra_deck_waves::deck where;
	waves->fill(0, where);
	QVERIFY(!where.lights.known && where.lights.hit_ms < 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A mix with a tracklist -- a cue sheet beside it -- on a deck: its
 * tracks are said under the pointer, each from where it starts to where
 * the next does, on the overview and on the scrolling waveform; the last
 * to the mix's end.
 */
void embed_test::a_mixs_tracks_are_marked_on_the_waveforms() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("set.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 60, [](int i) { return int(6000 * std::sin(i * 0.05)); }));
		QFile cue(dir.filePath(QStringLiteral("set.cue")));
		QVERIFY(cue.open(QIODevice::WriteOnly));
		cue.write("FILE \"set.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:20:00\n"
		          "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:45:00\n");
	}
	snurra_dj dj;
	dj.resize(1200, 760);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(tile && tile->deck()->length() > 0, 10000);
	QCOMPARE(tile->chapter_count(), 3);
	snurra_deck_waves *waves = dj.findChild<snurra_deck_waves *>();
	tile->seek_by(20000000);
	QTRY_VERIFY(tile->deck()->position_at(snurra_clock_us()) == 20 * 48000);
	QTest::qWait(60);
	const double y = waves->height() / 4.0, middle = waves->width() / 2.0;
	const double second = waves->width() / waves->span();
	QCOMPARE(waves->chapter_said(QPointF(middle - second, y)), QStringLiteral("1. First, 0:00 to 0:20"));
	QCOMPARE(waves->chapter_said(QPointF(middle + second, y)), QStringLiteral("2. Second, 0:20 to 0:45"));
	QVERIFY(waves->chapter_said(QPointF(middle, waves->height() * 0.75)).isEmpty());   /* an empty deck's lane */
	/* The overview's, asked as a pointer asks. */
	QWidget *overview = tile->findChild<QWidget *>(QStringLiteral("snurra-waveform"));
	QVERIFY(overview);
	const QPoint at(overview->width() * 9 / 10, overview->height() / 2);
	QHelpEvent asked(QEvent::ToolTip, at, overview->mapToGlobal(at));
	QApplication::sendEvent(overview, &asked);
	QCOMPARE(QToolTip::text(), QStringLiteral("3. Third, 0:45 to 1:00"));
	QToolTip::hideText();
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The browser's columns chosen, moved and kept: the date a tune came out,
 * its album, genre and length from its tags; the first release's date
 * before a remaster's; searched by and sorted by; and the usual ones back.
 */
void embed_test::the_browsers_fields_are_the_persons() {
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (ffmpeg.isEmpty()) QSKIP("no ffmpeg");
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("library/fields")); });
	QTemporaryDir dir;
	auto made = [&](const QString &name, int seconds, const QStringList &tags) {
		QStringList args{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i", QStringLiteral("sine=d=%1").arg(seconds) };
		for (const QString &tag : tags) args << "-metadata" << tag;
		QProcess encode;
		encode.start(ffmpeg, args << "-c:a" << "flac" << dir.filePath(name));
		return encode.waitForFinished(30000) && encode.exitCode() == 0;
	};
	QVERIFY(made("a.flac", 2, { "date=20170301", "album=Night", "genre=House" }));
	QVERIFY(made("b.flac", 65, { "date=2011", "originaldate=1996-05-20", "album=Day" }));
	QVERIFY(made("c.flac", 1, { "date=no idea" }));
	enum { RELEASED = 6, ALBUM, GENRE, LENGTH };
	{
		snurra_library library(dir.path());
		library.resize(1400, 400);
		library.show();
		QHeaderView *header = qobject_cast<QTreeView *>(library.list())->header();
		QAbstractItemModel *model = header->model();
		auto cell = [&](const QString &name, int column) {
			for (int row = 0; row < model->rowCount(); ++row)
				if (model->index(row, 0).data().toString() == name) return model->index(row, column).data().toString();
			return QStringLiteral("?");
		};
		QTRY_COMPARE(cell("b", LENGTH), QStringLiteral("1:05"));
		QCOMPARE(cell("b", RELEASED), QStringLiteral("1996-05-20"));
		QCOMPARE(cell("a", RELEASED), QStringLiteral("2017-03-01"));
		QCOMPARE(cell("a", GENRE), QStringLiteral("House"));
		QTRY_VERIFY(cell("c", LENGTH) == QLatin1String("0:01") && cell("c", RELEASED).isEmpty());
		QVERIFY(!header->isSectionHidden(RELEASED) && header->isSectionHidden(ALBUM) && header->isSectionHidden(LENGTH));
		library.set_search("1996");
		QCOMPARE(library.shown().size(), 1);
		library.set_search(QString());
		qobject_cast<QTreeView *>(library.list())->sortByColumn(RELEASED, Qt::AscendingOrder);
		QCOMPARE(model->index(0, 0).data().toString() + model->index(1, 0).data().toString() + model->index(2, 0).data().toString(), QStringLiteral("bac"));
		/* The header's menu, as a person uses it. */
		for (const char *field : { "snurra-field-album", "snurra-field-bpm" }) {
			QTimer::singleShot(200, &library, [field] {
				QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
				if (!menu) return;
				for (QAction *one : menu->actions())
					if (one->objectName() == QLatin1String(field)) one->trigger();
				menu->close();
			});
			emit header->customContextMenuRequested(QPoint(5, 5));
		}
		QVERIFY(!header->isSectionHidden(ALBUM) && header->isSectionHidden(2));
	}
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).setValue(QStringLiteral("library/fields"), QStringLiteral("name released flute length artist"));
	snurra_library again(dir.path());
	again.resize(500, 400);   /* narrow, and the person's all the same */
	again.show();
	QTest::qWait(50);
	QHeaderView *header = qobject_cast<QTreeView *>(again.list())->header();
	QStringList shown;
	for (int at = 0; at < header->count(); ++at)
		if (!header->isSectionHidden(header->logicalIndex(at))) shown << QString::number(header->logicalIndex(at));
	QCOMPARE(shown.join(QLatin1Char(' ')), QStringLiteral("0 6 9 1"));
}

/*
 * A mix with a tracklist in the browser: its tracks are rows under it, in
 * the list and under folders; found by a track's name; and one
 * double-clicked loads that stretch alone onto a deck, from its start to
 * its end. The mix itself still loads whole; a plain tune has no rows.
 */
#ifdef CONFIG_SNURRA_DJ
/* Noise, the same for a frame each time it is asked: a frame lost, heard
 * twice or put a frame off shows in the first sample compared. */
static int noise_at(int64_t frame) {
	uint32_t x = uint32_t(frame) * 2654435761u + 12345u;
	x ^= x >> 15;
	x *= 2246822519u;
	x ^= x >> 13;
	return int(x % 12000u) - 6000;
}

/* Where `heard` (stereo) and `expected` (the left channel, as 16 bits) part,
 * once heard has begun: the first 20 ms, the fade in, left out. -1 where
 * they never do; -2 where it was never heard. */
static int64_t parts_at(const std::vector<float> &heard, const std::vector<int> &expected) {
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

static void write_wav(const QString &path, const std::vector<int> &samples) {
	QFile file(path);
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(int(samples.size()), [&](int i) { return samples[size_t(i)]; }));
}
#endif

/*
 * Continuous play (sec 3f): one recording cut into two files, then a tune
 * with silence at both ends, then another, on one deck: what goes out is
 * their sound end to end, to the sample, the silences left out. Counted as
 * people count: 10 after 2.
 */
void embed_test::a_deck_plays_on_into_the_next_tune_with_no_gap_data() {
	QTest::addColumn<double>("tempo");
	QTest::newRow("as recorded") << 1.0;
	QTest::newRow("6 % faster") << 1.06;   /* told from the silence: none is heard between them */
}

void embed_test::a_deck_plays_on_into_the_next_tune_with_no_gap() {
#ifdef CONFIG_SNURRA_DJ
	QFETCH(double, tempo);
	QTemporaryDir dir, captures;
	std::vector<int> expected;
	auto noise = [](int64_t from, int count, int quiet_before, int quiet_after) {
		std::vector<int> made(size_t(quiet_before), 0);
		for (int i = 0; i < count; ++i) made.push_back(noise_at(from + i) | 64);   /* never silent at its ends */
		made.insert(made.end(), size_t(quiet_after), 0);
		return made;
	};
	struct { const char *name; int64_t from; int count, before, after; } const files[] = {
		{ "part 1.wav", 0, 100001, 0, 0 }, { "part 2.wav", 100001, 77777, 0, 0 }, { "part 10.wav", 500000, 60000, 24000, 96000 }, { "part 11.wav", 900000, 48000, 0, 0 }
	};
	for (const auto &file : files) {
		write_wav(dir.filePath(QLatin1String(file.name)), noise(file.from, file.count, file.before, file.after));
		const std::vector<int> sound = noise(file.from, file.count, 0, 0);
		expected.insert(expected.end(), sound.begin(), sound.end());
	}
	/* One that cannot be played, between: passed over. */
	{
		QFile bad(dir.filePath(QStringLiteral("part 3.wav")));
		QVERIFY(bad.open(QIODevice::WriteOnly));
		bad.write("not a wave");
	}
	/* Their levels left as they are: main.cpp turns the match off. */
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto after = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	{
		snurra_dj dj;
		dj.resize(1200, 800);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		/* The browser elsewhere: the folder's own order is used. */
		QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		QToolButton *onward = deck->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"));
		QVERIFY(onward && !onward->isChecked());
		snurra_media media;
		media.path = dir.filePath(QStringLiteral("part 1.wav"));
		QVERIFY(dj.load(0, media));
		dj.set_crossfader(-1);   /* full on its side: in the middle it is 3 dB down */
		onward->click();
		snurra_tile *first = deck->findChild<snurra_tile *>();
		first->set_level(100);
		first->set_tempo(float(tempo));
		first->set_playing(true);
		auto on_deck = [&] {
			snurra_tile *tile = deck->findChild<snurra_tile *>();
			return tile ? QFileInfo(tile->state().source).fileName() : QString();
		};
		QTRY_COMPARE_WITH_TIMEOUT(on_deck(), QStringLiteral("part 2.wav"), 10000);
		QTRY_COMPARE_WITH_TIMEOUT(on_deck(), QStringLiteral("part 10.wav"), 10000);
		QTRY_COMPARE_WITH_TIMEOUT(on_deck(), QStringLiteral("part 11.wav"), 10000);
		/* The last: nothing after it, and the deck stops at its end. */
		QTRY_VERIFY_WITH_TIMEOUT(!deck->findChild<snurra_tile *>()->playing(), 10000);
		QCOMPARE(on_deck(), QStringLiteral("part 11.wav"));
		QCOMPARE(double(deck->findChild<snurra_tile *>()->tempo()), double(float(tempo)));
	}
	const std::vector<float> heard = captured(captures.path());
	if (tempo == 1.0) {
		QCOMPARE(parts_at(heard, expected), int64_t(-1));
		return;
	}
	int64_t from = 0, to = int64_t(heard.size() / 2), quiet = 0, most = 0;
	while (from < to && heard[size_t(2 * from)] == 0) ++from;
	while (to > from && heard[size_t(2 * to - 2)] == 0) --to;
	/* Up to 15 ms less at the very end: key lock plays from that far on
	 * in the track, and past the last one there is nothing (stretch.h). */
	const double over = double(to - from) - double(expected.size()) / tempo;
	QVERIFY2(over < 50 && over > -770,
	         qPrintable(QStringLiteral("%1 frames heard of %2").arg(to - from).arg(double(expected.size()) / tempo)));
	for (int64_t i = from; i < to; ++i) {
		quiet = heard[size_t(2 * i)] == 0 ? quiet + 1 : 0;
		most = std::max(most, quiet);
	}
	QVERIFY2(most < 3, qPrintable(QStringLiteral("%1 frames of silence between them").arg(most)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A steady tone cut in two, its tempo 6 % up with the key locked: the
 * stretch goes on across the cut, so no sample is further from the one
 * before than the tone's own steepest, and no more or less of it is heard.
 */
void embed_test::a_recording_cut_in_two_is_whole_off_its_own_tempo() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir, captures;
	const double turn = 2 * M_PI * 220 / 48000;
	std::vector<int> whole;
	for (int i = 0; i < 150000; ++i) whole.push_back(int(std::lround(9000 * std::sin(i * turn))));
	const int cut = 80037;   /* not where the tone crosses zero */
	write_wav(dir.filePath(QStringLiteral("1.wav")), std::vector<int>(whole.begin(), whole.begin() + cut));
	write_wav(dir.filePath(QStringLiteral("2.wav")), std::vector<int>(whole.begin() + cut, whole.end()));
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto after = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	{
		snurra_dj dj;
		dj.resize(1200, 800);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		snurra_media media;
		media.path = dir.filePath(QStringLiteral("1.wav"));
		QVERIFY(dj.load(0, media));
		dj.set_crossfader(-1);
		deck->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"))->click();
		snurra_tile *first = deck->findChild<snurra_tile *>();
		QVERIFY(first->key_lock());
		first->set_tempo(1.06f);
		first->set_playing(true);
		auto tile = [deck] { return deck->findChild<snurra_tile *>(); };
		QTRY_VERIFY_WITH_TIMEOUT(tile() && tile()->state().source.endsWith("2.wav"), 10000);
		QTRY_VERIFY_WITH_TIMEOUT(!tile()->playing(), 10000);
	}
	const std::vector<float> heard = captured(captures.path());
	int64_t from = 0, to = int64_t(heard.size() / 2);
	while (from < to && std::abs(heard[size_t(2 * from)]) < 0.001f) ++from;
	while (to > from && std::abs(heard[size_t(2 * to - 2)]) < 0.001f) --to;
	QVERIFY2(std::abs(double(to - from) - 150000 / 1.06) < 300, qPrintable(QStringLiteral("%1 frames heard of %2").arg(to - from).arg(150000 / 1.06)));
	double steepest = 0;
	int64_t where = 0;
	for (int64_t i = from + 480; i + 480 < to; ++i) {
		const double step = std::abs(double(heard[size_t(2 * i + 2)]) - double(heard[size_t(2 * i)]));
		if (step > steepest) where = i - from;
		steepest = std::max(steepest, step);
	}
	const double own = 9000.0 / 32768 * turn;
	QVERIFY2(steepest < 1.1 * own, qPrintable(QStringLiteral("a step of %1 of the tone's own, %2 frames in").arg(steepest / own).arg(where)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* And a mix's track, loaded alone: on into the mix's next, the same tile
 * and reader, then past the mix's end into the tune after it as the browser
 * lists them. Turned off, it ends where it did. */
void embed_test::a_mixs_track_plays_on_into_the_next_of_the_mix() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir, captures;
	std::vector<int> mix, other;
	for (int i = 0; i < 48000 * 5; ++i) mix.push_back(noise_at(i) | 64);
	for (int i = 0; i < 48000; ++i) other.push_back(noise_at(700000 + i) | 64);
	write_wav(dir.filePath(QStringLiteral("a set.wav")), mix);
	write_wav(dir.filePath(QStringLiteral("b tune.wav")), other);
	{
		QFile cue(dir.filePath(QStringLiteral("a set.cue")));
		QVERIFY(cue.open(QIODevice::WriteOnly));
		cue.write("FILE \"a set.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:02:00\n"
		          "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:03:00\n");
	}
	/* Their levels left as they are: main.cpp turns the match off. */
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto after = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	{
		snurra_dj dj;
		dj.resize(1200, 800);
		dj.show();
		QVERIFY(QTest::qWaitForWindowExposed(&dj));
		snurra_library *browser = dj.findChild<snurra_library *>();
		browser->set_folder(dir.path());
		QTRY_COMPARE(browser->shown().size(), 2);
		QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
		QToolButton *onward = deck->findChild<QToolButton *>(QStringLiteral("snurra-deck-continuous"));
		snurra_media media;
		media.path = dir.filePath(QStringLiteral("a set.wav"));
		media.from_us = 2000000;
		media.to_us = 3000000;
		QVERIFY(dj.load(0, media));
		dj.set_crossfader(-1);   /* full on its side: in the middle it is 3 dB down */
		onward->click();
		snurra_tile *tile = deck->findChild<snurra_tile *>();
		tile->set_playing(true);
		QTRY_COMPARE_WITH_TIMEOUT(tile->state().end_us, qint64(-1), 10000);
		QCOMPARE(deck->findChild<snurra_tile *>(), tile);
		QTRY_VERIFY_WITH_TIMEOUT(deck->findChild<snurra_tile *>() && deck->findChild<snurra_tile *>()->state().source.endsWith("b tune.wav"), 10000);
		QTRY_VERIFY_WITH_TIMEOUT(!deck->findChild<snurra_tile *>()->playing(), 10000);
		/* Off, the same track stops at its own end. */
		onward->click();
		QVERIFY(dj.load(0, media));
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   /* the tile it took the place of */
		tile = deck->findChild<snurra_tile *>();
		tile->set_playing(true);
		QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->ended(), 10000);
		QCOMPARE(tile->state().end_us, qint64(3000000));
	}
	std::vector<int> expected(mix.begin() + 2 * 48000, mix.end());
	expected.insert(expected.end(), other.begin(), other.end());
	QCOMPARE(parts_at(captured(captures.path()), expected), int64_t(-1));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A set kept as a file (project.md #set-files): opened again, every choice
 * made in it is as it was and it sounds the same; moved with its music it
 * finds it; with music gone, the rest stands where it stood.
 */
void embed_test::a_set_saved_opens_as_it_was() {
	QTemporaryDir dir;
	QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("was/music")));
	const QString was = dir.filePath(QStringLiteral("was"));
	QStringList paths;
	for (int i = 0; i < 3; ++i) {
		paths << was + QStringLiteral("/music/%1.wav").arg(i);
		QFile file(paths.last());
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 12, [i](int at) { return int(5000 * std::sin(at * 0.02 * (i + 1))); }));
	}
	const QString kept = was + QStringLiteral("/evening.snurraset");
	std::vector<snurra_tile_state> made;
	{
		snurra_node node;
		QVERIFY(node.listen());
		for (int i = 0; i < 3; ++i) {
			snurra_tile_state state;
			state.source = paths[i];
			state.duration_us = 12000000;
			state.row = i == 2 ? 1 : 0;
			state.column = i == 1 ? 1 : 0;
			state.playing = false;
			state.controls = i == 0;
			if (i == 0) {
				state.level = 70;
				state.eq.part[0] = SNURRA_EQ_KILL;
				state.eq.db[7] = -3.7f;
				state.eq.splits = snurra_eq::SEVEN;
				state.envelope = { { 0, 1.0f }, { 2000000, 0.3f }, { 9000000, 0.9f } };
			} else if (i == 1) {
				state.overlap_us = 3000000;
				state.tempo = 1.0371f;
				state.from_us = 1000000;
				state.to_us = state.end_us = 9000000;
			} else {
				state.lane_start_us = 4321098;
				state.key_shift = -3;
				state.key_lock = false;
				state.offset_us = -12345;
				state.cue_us = 777;
				state.chapters = { { 0, QStringLiteral("\u00c5ngstr\u00f6m \"one\"") } };
			}
			node.add_tile(state);
		}
		made = node.set_states();
		QVERIFY(node.save_set(kept));
	}
	auto same = [&](const std::vector<snurra_tile_state> &now, const QString &folder) {
		if (now.size() != made.size()) return QStringLiteral("%1 tracks").arg(now.size());
		for (size_t i = 0; i < made.size(); ++i) {
			const snurra_tile_state &a = made[i], &b = now[i];
			if (QString(a.source).replace(was, folder) != b.source) return QStringLiteral("%1: source %2").arg(i).arg(b.source);
			if (a.row != b.row || a.column != b.column || a.level != b.level || a.tempo != b.tempo || a.key_lock != b.key_lock || a.key_shift != b.key_shift) return QStringLiteral("%1: its knobs").arg(i);
			if (!(a.eq == b.eq)) return QStringLiteral("%1: eq").arg(i);
			if (a.envelope != b.envelope || a.chapters != b.chapters) return QStringLiteral("%1: envelope or chapters").arg(i);
			if (a.lane_start_us != b.lane_start_us || a.overlap_us != b.overlap_us || a.offset_us != b.offset_us || a.from_us != b.from_us || a.to_us != b.to_us || a.end_us != b.end_us || a.cue_us != b.cue_us)
				return QStringLiteral("%1: its times").arg(i);
		}
		return QString();
	};
	std::vector<snurra_tile_state> read;
	snurra_master_settings master;
	QStringList missing;
	QVERIFY(snurra_read_set(kept, read, master, &missing));
	QCOMPARE(same(read, was), QString());
	QVERIFY(missing.isEmpty());
	/* And sounds so, to the sample. */
	{
		const auto a = snurra_open_timeline(made, 48000), b = snurra_open_timeline(read, 48000);
		QCOMPARE(a->length(), b->length());
		std::vector<float> first(2 * 4800), second(2 * 4800);
		float loudest = 0;
		for (int at = 0; at < 18; ++at) {
			a->seek(at * 48000);
			b->seek(at * 48000);
			QCOMPARE(a->read(first.data(), 4800), b->read(second.data(), 4800));
			QVERIFY2(first == second, qPrintable(QStringLiteral("other sound at %1 s").arg(at)));
			for (float one : first) loudest = std::max(loudest, std::abs(one));
		}
		QVERIFY(loudest > 0.05f);
	}
	/* Into a window, playing from its beginning. */
	{
		snurra_node node;
		QVERIFY(node.listen());
		node.show();
		QVERIFY(node.open_set(kept, true));
		QCOMPARE(same(node.set_states(), was), QString());
		QTRY_VERIFY_WITH_TIMEOUT(node.set_states()[0].playing && node.set_states()[0].position_now() > 200000, 5000);
		QVERIFY(node.set_states()[0].position_now() < 5000000);
		/* Into one with tiles, lanes below from a given place. */
		QVERIFY(node.open_set(kept, false, 2 * 48000));
		const std::vector<snurra_tile_state> both = node.set_states();
		QCOMPARE(both.size(), size_t(6));
		QCOMPARE(both[3].row, 2);
		QCOMPARE(both[5].row, 3);
		QCOMPARE(both[5].lane_start_us, qint64(6321098));
	}
	/* The folder moved, set and music together. */
	const QString now = dir.filePath(QStringLiteral("now"));
	QVERIFY(QDir().rename(was, now));
	QVERIFY(snurra_read_set(now + QStringLiteral("/evening.snurraset"), read, master, &missing));
	QCOMPARE(same(read, now), QString());
	/* One tune gone: said, and the rest where it was. */
	QVERIFY(QFile::remove(now + QStringLiteral("/music/1.wav")));
	{
		snurra_node node;
		QVERIFY(node.listen());
		node.show();
		QVERIFY(node.open_set(now + QStringLiteral("/evening.snurraset"), false));
		QMessageBox *box = node.findChild<QMessageBox *>(QStringLiteral("snurra-set-said"));
		QVERIFY(box && box->text().contains(QLatin1String("music/1.wav")) && !box->text().contains(QLatin1String("music/0.wav")));
		box->close();
		QCOMPARE(node.set_states().size(), size_t(3));
		QCOMPARE(node.set_states()[2].lane_start_us, made[2].lane_start_us);
	}
#ifdef CONFIG_SNURRA_DJ
	/* On the decks: across them, each track on one; saved from there, the
	 * same set; and on one deck alone while another plays. */
	{
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		snurra_media media;
		media.path = now + QStringLiteral("/evening.snurraset");
		QVERIFY(dj.load(0, media));
		for (QMessageBox *box : dj.findChildren<QMessageBox *>()) box->close();
		QTRY_COMPARE(dj.mixed().size(), qsizetype(3));
		const QString again = dir.filePath(QStringLiteral("again.snurraset"));
		QVERIFY(dj.save_set(again));
		QVERIFY(snurra_read_set(again, read, master, &missing));
		QCOMPARE(read.size(), size_t(3));
		QCOMPARE(read[1].overlap_us, made[1].overlap_us);
		QVERIFY(read[0].eq == made[0].eq);
	}
	{
		snurra_dj dj;
		dj.resize(1200, 900);
		dj.show();
		snurra_media media;
		media.path = now + QStringLiteral("/music/0.wav");
		QVERIFY(dj.load(0, media));
		snurra_tile *one = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
		one->set_playing(true);
		media.path = now + QStringLiteral("/evening.snurraset");
		QVERIFY(dj.load(1, media));
		for (QMessageBox *box : dj.findChildren<QMessageBox *>()) box->close();
		QVERIFY(one->playing());
		snurra_tile *two = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
		QVERIFY(two);
		QCOMPARE(two->state().player.size(), size_t(3));
	}
#endif
}

void embed_test::a_file_that_is_no_set_is_said_and_changes_nothing() {
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("x.snurraset"));
	auto put = [&path](const QByteArray &bytes) {
		QFile file(path);
		return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
	};
	std::vector<snurra_tile_state> states;
	snurra_master_settings master;
	QByteArray deep = "{\"source\":\"tone:440\"}";
	for (int i = 0; i < 40; ++i) deep = "{\"source\":\"x\",\"tracks\":[" + deep + "]}";
	for (const QByteArray &bad : { QByteArray(), QByteArray("not it"), QByteArray("{}"), QByteArray("{\"snurra_set\":1}"), QByteArray("{\"snurra_set\":1,\"tracks\":[{}]}"),
		                           QByteArray("{\"snurra_set\":2,\"tracks\":[{\"source\":\"tone:440\"}]}"), QByteArray("{\"snurra_set\":1,\"tracks\":[" + deep + "]}") }) {
		QVERIFY(put(bad));
		QString why;
		QVERIFY2(!snurra_read_set(path, states, master, nullptr, &why), bad.left(60).constData());
		QVERIFY(states.empty() && !why.isEmpty());
	}
	/* Values no knob gives are brought inside what one can. */
	QVERIFY(put("{\"snurra_set\":1,\"tracks\":[{\"source\":\"tone:440\",\"tempo\":0,\"level\":1e300,\"lane\":-5,\"from_us\":-1e300,\"stems\":[9,\"x\"],\"envelope\":[[5,2],[1,0.5],[\"a\"]],\"eq\":{\"db\":[99]}}],\"master\":{\"level\":50}}"));
	QVERIFY(snurra_read_set(path, states, master));
	QCOMPARE(states[0].tempo, 0.25f);
	QCOMPARE(states[0].level, 100);
	QCOMPARE(states[0].row, 0);
	QCOMPARE(states[0].from_us, qint64(0));
	QCOMPARE(states[0].eq.db[0], 6.0f);
	QCOMPARE(states[0].envelope.size(), 1);
	QCOMPARE(states[0].envelope[0].second, 1.0f);
	QCOMPARE(master.level, 1.0f);
	/* A master's drawn EQ kept with the set, its knobs too; a set of
	 * before, its knobs alone. */
	snurra_master_settings drawn;
	drawn.eq.split(4, true);
	drawn.eq.set_band_level(2, -9);
	drawn.eq.set_part(2, 3);
	const QString written = dir.filePath(QStringLiteral("drawn.snurraset"));
	QVERIFY(snurra_write_set(written, states, drawn));
	snurra_master_settings back;
	QVERIFY(snurra_read_set(written, states, back));
	QVERIFY(back.eq == drawn.eq);
	QVERIFY(put("{\"snurra_set\":1,\"tracks\":[{\"source\":\"tone:440\"}],\"master\":{\"eq\":[-3,0,2]}}"));
	QVERIFY(snurra_read_set(path, states, back));
	QVERIFY(back.eq.part_db(0) == -3.0f && back.eq.part_db(2) == 2.0f && back.eq.splits == snurra_eq::THREE);
	/* In a window, said, and what is there stays. */
	snurra_node node;
	QVERIFY(node.listen());
	node.show();
	node.play_file(QStringLiteral("tone:440"));
	QVERIFY(put("junk"));
	QVERIFY(!node.open_set(path, true));
	QCOMPARE(node.set_states().size(), size_t(1));
	QMessageBox *box = node.findChild<QMessageBox *>(QStringLiteral("snurra-set-said"));
	QVERIFY(box);
	box->close();
	/* Nor is a set written where it cannot be, and it is said. */
	QVERIFY(!node.save_set(dir.filePath(QStringLiteral("no/such/folder/a.snurraset"))));
}

/*
 * A mix's tracks in Auto DJ's list are those tracks (project.md
 * #auto-dj-parts): each as long as it is in the mix, read from its place
 * there, and crossed into the next. The file's sound is its own second, a
 * level that says where it was read from.
 */
void embed_test::auto_dj_takes_one_track_out_of_a_mix() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("set.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 40, [](int i) { return 500 * (i / 48000); }));
		QFile cue(dir.filePath(QStringLiteral("set.cue")));
		QVERIFY(cue.open(QIODevice::WriteOnly));
		cue.write("FILE \"set.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:10:00\n"
		          "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:18:00\n  TRACK 04 AUDIO\n    TITLE \"Fourth\"\n    INDEX 01 00:30:00\n");
	}
	const QByteArray had = qgetenv("SNURRA_TRAIN_OVERLAP_MS");
	qputenv("SNURRA_TRAIN_OVERLAP_MS", "2000");
	auto after = qScopeGuard([had] { had.isNull() ? (void)qunsetenv("SNURRA_TRAIN_OVERLAP_MS") : (void)qputenv("SNURRA_TRAIN_OVERLAP_MS", had); });
	/* As a source, as a render and a deck read it: 8 s of the second, 10
	 * of the fourth, two across. */
	std::vector<snurra_tile_state> states(2);
	for (int i = 0; i < 2; ++i) {
		states[size_t(i)].source = path;
		states[size_t(i)].duration_us = 40000000;
		states[size_t(i)].column = i;
	}
	states[0].from_us = 10000000;
	states[0].to_us = states[0].end_us = 18000000;
	states[1].from_us = 30000000;
	const std::unique_ptr<snurra_source> source = snurra_open_timeline(states, 48000);
	QVERIFY(source);
	QCOMPARE(source->length(), int64_t(16 * 48000));
	std::vector<float> sound(2 * 48000);
	for (const auto &[second, said] : { std::pair{ 1, 11 }, std::pair{ 5, 15 }, std::pair{ 9, 33 }, std::pair{ 15, 39 } }) {
		source->seek(int64_t(second) * 48000);
		QVERIFY(source->read(sound.data(), 24000) > 12000);
		QVERIFY2(std::abs(sound[2 * 12000] * 32768 / 500 - float(said)) < 0.1f, qPrintable(QStringLiteral("at %1 s: second %2 of the file").arg(second).arg(double(sound[2 * 12000]) * 32768 / 500)));
	}
	/* Over the wire and back. */
	{
		QByteArray bytes;
		QDataStream out(&bytes, QIODevice::WriteOnly);
		out << states[0];
		QDataStream in(bytes);
		snurra_tile_state back;
		in >> back;
		QVERIFY(in.status() == QDataStream::Ok && in.atEnd());
		QCOMPARE(back.from_us, states[0].from_us);
		QCOMPARE(back.to_us, states[0].to_us);
	}
	/* Chosen in the browser and given to Auto DJ. */
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_library *browser = dj.findChild<snurra_library *>();
	browser->set_view(snurra_library::list_view);
	browser->set_folder(dir.path());
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	QAbstractItemModel *rows = list->model();
	QTRY_VERIFY(rows->rowCount() == 1 && rows->rowCount(rows->index(0, 0)) == 4);
	list->expand(rows->index(0, 0));
	auto choose = [&](int row) {
		list->selectionModel()->select(rows->index(row, 0, rows->index(0, 0)), QItemSelectionModel::Select | QItemSelectionModel::Rows);
	};
	list->clearSelection();
	choose(1);
	choose(3);
	const QList<snurra_part> parts = browser->chosen_parts();
	QCOMPARE(parts.size(), 2);
	QCOMPARE(parts[0].from_us, qint64(10000000));
	QCOMPARE(parts[0].to_us, qint64(18000000));
	QCOMPARE(parts[1].from_us, qint64(30000000));
	dj.add_to_mix(parts);
	auto on = [&dj](const char *deck) { return dj.findChild<QWidget *>(QLatin1String(deck))->findChild<snurra_tile *>(); };
	QTRY_VERIFY_WITH_TIMEOUT(on("snurra-deck-a") && on("snurra-deck-a")->playing(), 10000);
	const qint64 first = on("snurra-deck-a")->state().position_us;
	QVERIFY2(first > 9900000 && first < 12500000, qPrintable(QString::number(first)));
	QCOMPARE(on("snurra-deck-a")->state().end_us, qint64(18000000));
	QTRY_VERIFY_WITH_TIMEOUT(on("snurra-deck-b") && on("snurra-deck-b")->playing(), 12000);
	/* Started ahead of its moment, it counts down to it. */
	QTRY_VERIFY_WITH_TIMEOUT(on("snurra-deck-b")->state().position_us > 30000000, 3000);
	const qint64 second = on("snurra-deck-b")->state().position_us;
	QVERIFY2(second > 29900000 && second < 32500000, qPrintable(QString::number(second)));
	const qint64 leaving = on("snurra-deck-a")->state().position_us;
	QVERIFY2(leaving > 15500000 && leaving < 18000000, qPrintable(QString::number(leaving)));
	/* Beside the whole mix its tracks are in it already. */
	list->clearSelection();
	list->selectionModel()->select(rows->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
	choose(2);
	QCOMPARE(browser->chosen_parts().size(), 1);
	QCOMPARE(browser->chosen_parts().first().to_us, qint64(-1));
#endif
}

void embed_test::a_mix_opens_into_its_tracks_in_the_browser() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QVERIFY(QDir().mkpath(dir.filePath("sets")));
	const QString path = dir.filePath(QStringLiteral("sets/set.wav"));
	for (const QString &name : { path, dir.filePath(QStringLiteral("plain.wav")) }) {
		QFile file(name);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 30, [](int i) { return int(6000 * std::sin(i * 0.05)); }));
	}
	{
		QFile cue(dir.filePath(QStringLiteral("sets/set.cue")));
		QVERIFY(cue.open(QIODevice::WriteOnly));
		cue.write("FILE \"set.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"First\"\n    INDEX 01 00:00:00\n  TRACK 02 AUDIO\n    TITLE \"Second\"\n    INDEX 01 00:10:00\n"
		          "  TRACK 03 AUDIO\n    TITLE \"Third\"\n    INDEX 01 00:22:00\n");
	}
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_library *browser = dj.findChild<snurra_library *>();
	browser->set_view(snurra_library::list_view);
	browser->set_folder(dir.path());
	QTreeView *list = qobject_cast<QTreeView *>(browser->list());
	QAbstractItemModel *rows = list->model();
	auto row_of = [&](const QString &name, const QModelIndex &under) {
		for (int row = 0; row < rows->rowCount(under); ++row)
			if (rows->index(row, 0, under).data().toString() == name) return rows->index(row, 0, under);
		return QModelIndex();
	};
	QTRY_VERIFY(row_of("set", {}).isValid() && rows->rowCount(row_of("set", {})) == 3);
	QCOMPARE(rows->rowCount(row_of("plain", {})), 0);
	QModelIndex mix = row_of("set", {});
	list->expand(mix);
	const QModelIndex second = row_of("2. Second", mix);
	QVERIFY(second.isValid() && second.parent() == mix && rows->rowCount(second) == 0);
	QVERIFY(second.data(Qt::ToolTipRole).toString().contains("0:10 to 0:22"));
	/* Sorted the other way, it is still open, and still that track's. */
	const QPersistentModelIndex kept(second);
	list->sortByColumn(0, Qt::DescendingOrder);
	QVERIFY(kept.isValid() && kept.data().toString() == "2. Second" && list->isExpanded(kept.parent()));
	browser->set_search("third");
	QCOMPARE(browser->shown(), QStringList{ path });
	browser->set_search(QString());
	/* Loaded, by the double click a person gives it. */
	mix = row_of("set", {});
	emit list->doubleClicked(row_of("2. Second", mix));
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(tile && tile->deck()->length() > 0, 10000);
	QCOMPARE(tile->state().source, path);
	QTRY_VERIFY(std::abs(tile->state().position_us - 10000000) < 50000);
	QCOMPARE(tile->state().end_us, qint64(22000000));
	/* Chosen, the deck's load button takes that track too, and a drag of
	 * it dropped on a deck; a whole tune is dragged whole. */
	auto loaded_from = [&dj](const char *deck) {
		snurra_tile *on = dj.findChild<QWidget *>(QLatin1String(deck))->findChild<snurra_tile *>();
		return on ? on->state().position_us / 1000000 : -1;
	};
	list->selectionModel()->select(row_of("1. First", row_of("set", {})), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	list->selectionModel()->select(row_of("2. Second", row_of("set", {})), QItemSelectionModel::Select | QItemSelectionModel::Rows);
	QCOMPARE(browser->chosen(), QStringList{ path });   /* two of its tracks: the one mix */
	list->setCurrentIndex(row_of("3. Third", row_of("set", {})));
	dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<QToolButton *>(QStringLiteral("snurra-deck-load"))->click();
	QTRY_COMPARE(loaded_from("snurra-deck-b"), qint64(22));
	{
		std::unique_ptr<QMimeData> mime(snurra_library::mime_for({ path }));
		qint64 from = 5, to = 6;
		QVERIFY(!snurra_dropped_part(mime.get(), from, to));
		QCOMPARE(from, qint64(5));
		mime->setData(QLatin1String(SNURRA_PART_MIME), "10000000\n22000000");
		QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"));
		QDragEnterEvent enter(QPoint(5, 5), Qt::CopyAction, mime.get(), Qt::LeftButton, {});
		QCoreApplication::sendEvent(deck, &enter);   /* as Qt asks, else the drop goes nowhere */
		QVERIFY(enter.isAccepted());
		QDropEvent drop(QPointF(5, 5), Qt::CopyAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
		QCoreApplication::sendEvent(deck, &drop);
		QTRY_COMPARE(loaded_from("snurra-deck-b"), qint64(10));
	}
	/* Under folders too. */
	browser->set_view(snurra_library::tree_view);
	const QModelIndex folder = row_of("sets", {});
	QVERIFY(folder.isValid());
	mix = row_of("set", folder);
	QVERIFY(mix.isValid() && rows->rowCount(mix) == 3 && row_of("3. Third", mix).parent() == mix);
	QCOMPARE(browser->shown().size(), 2);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A track with stems whose drums are a loud cluster -- C#, F#, B, twice
 * the chords' level -- that hides the chords in the mix: the follower
 * reads them from the stem named "other", and its roots are the chords'.
 * Heard from the mix alone (the stem not called "other"), they are not.
 */
void embed_test::the_bass_follower_hears_the_chords_in_their_stem() {
#ifdef CONFIG_SNURRA_STEMS
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	if (QStandardPaths::findExecutable(QStringLiteral("ffmpeg")).isEmpty()) QSKIP("no ffmpeg");
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	/* The track, plain, and its stems kept where a separation of it
	 * would be (separate.h). */
	const QString path = dir.filePath(QStringLiteral("clustered.wav"));
	const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
	/* The chords a bar each; the cluster always: five tracks, the mix
	 * first, written plainly and put into one file. */
	auto chord_at = [&chords](int i) {
		const int *chord = chords[(i / 96000) % 4];
		double v = 0;
		for (int n = 0; n < 3; ++n) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[n] - 69) / 12.0) * i / 48000.0);
		return 3000 * v;
	};
	auto cluster_at = [](int i) {
		double v = 0;
		for (int midi : { 61, 66, 71 }) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (midi - 69) / 12.0) * i / 48000.0);
		return 6000 * v;
	};
	const std::function<int(int)> tracks[5] = {
		[&](int i) { return int(chord_at(i) + cluster_at(i)); },
		[&](int i) { return int(cluster_at(i)); },
		[](int) { return 0; },
		[&](int i) { return int(chord_at(i)); },
		[](int) { return 0; },
	};
	QStringList args{ "-nostdin", "-hide_banner", "-loglevel", "error", "-y" };
	for (int k = 0; k < 5; ++k) {
		const QString one = k ? dir.filePath(QStringLiteral("track%1.wav").arg(k)) : path;
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, tracks[k]));
		file.close();
		args << "-i" << one;
	}
	for (int k = 0; k < 5; ++k) args << "-map" << QString::number(k);
	const QStringList names{ "drums", "bass", "other", "vocals" };
	for (int k = 0; k < 4; ++k) args << QStringLiteral("-metadata:s:a:%1").arg(k + 1) << QStringLiteral("title=") + names[k];
	const QString kept = snurra_separation::kept_file(path);
	QVERIFY(QDir().mkpath(QFileInfo(kept).path()));
	args << "-c:a" << "flac" << "-f" << "matroska" << kept;
	QProcess encode;
	encode.start(QStandardPaths::findExecutable(QStringLiteral("ffmpeg")), args);
	QVERIFY(encode.waitForFinished(60000) && encode.exitCode() == 0);
	QCOMPARE(snurra_separation::kept(path), kept);
	QCOMPARE(snurra_stem_names(kept), names);
	snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	dj.show();
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	QCOMPARE(snurra_tile::stems_for(deck->state()), kept);
	snurra_bass_follower *bass = dj.followers()->follower_as<snurra_bass_follower>("bass");
	snurra_bass_params asked;
	asked.follow = 1;
	asked.density = 0.2f;
	asked.push = 0;
	asked.motion = 0;
	asked.length = 0.8f;
	asked.sub = 0;
	asked.level = 1;
	bass->set_params(asked);
	bass->set_on(true);
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(bass->bar_now() >= 5, 16000);
	QTest::qWait(300);
	/* What it composed for the bars heard, against the chords. */
	int notes = 0, on_root = 0;
	QStringList said;
	for (int64_t bar = bass->bar_now() - 1; bar <= bass->bar_now(); ++bar) {
		snurra_bass_bar composed;
		QVERIFY(bass->notes_of(bar, composed));
		for (int s = 0; s < 16; ++s) {
			if (!composed[size_t(s)].on) continue;
			++notes;
			const int root = chords[bar % 4][0] % 12;
			on_root += composed[size_t(s)].pitch % 12 == root;
			said << QStringLiteral("%1/%2").arg(composed[size_t(s)].pitch % 12).arg(root);
		}
	}
	qInfo("composed under the cluster: %d of %d on the chord's root (%s)", on_root, notes, qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(notes >= 6, qPrintable(said.join(QLatin1Char(' '))));
	QVERIFY2(on_root == notes, qPrintable(said.join(QLatin1Char(' '))));
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
#else
	QSKIP("built without stems (CONFIG_SNURRA_STEMS)");
#endif
}

/*
 * A player's window has the followers too: its right-click's "Bass
 * follower..." shows the panel, and on, the follower composes the roots
 * of the chords its lane plays -- Am, F, C, G, a bar each; its "Chord
 * follower..." likewise, each bar the lane's triad.
 */
void embed_test::a_players_window_has_the_bass_follower_too() {
#ifdef CONFIG_SNURRA_FOLLOWERS
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 60, 64, 67 }, { 55, 59, 62 } };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, [&chords](int i) {
			const int *chord = chords[(i / 96000) % 4];
			double v = 0;
			for (int n = 0; n < 3; ++n) v += std::sin(2 * M_PI * 440 * std::pow(2.0, (chord[n] - 69) / 12.0) * i / 48000.0);
			return int(3000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_node node;
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	snurra_tile_state state;
	state.source = path;
	state.duration_us = 32000000;
	state.sampled_at_us = snurra_clock_us();
	node.add_tile(state);
	snurra_tile *tile = node.findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0 && tile->beats().valid(), 10000);
	/* The menu's entry, its panel. */
	QTimer::singleShot(300, &node, [] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		QAction *found = nullptr;
		if (menu)
			for (QAction *action : menu->actions())
				if (action->objectName() == QLatin1String("snurra-followers")) found = action;
		if (found) found->trigger();
		if (menu) menu->close();
	});
	QContextMenuEvent ask(QContextMenuEvent::Mouse, QPoint(5, 5), node.mapToGlobal(QPoint(5, 5)));
	QApplication::sendEvent(&node, &ask);
	QWidget *window = node.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
	QTRY_VERIFY(window && window->isVisible());
	QVERIFY(window->findChild<snurra_bass_panel *>());
	snurra_bass_follower *bass = node.followers()->follower_as<snurra_bass_follower>("bass");
	QVERIFY(bass);
	snurra_bass_params asked;
	asked.follow = 1;
	asked.density = 0.2f;
	asked.push = 0;
	asked.motion = 0;
	bass->set_params(asked);
	bass->set_on(true);
	tile->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(bass->bar_now() >= 2, 10000);
	QTest::qWait(300);
	int notes = 0, on_root = 0;
	for (int64_t bar = bass->bar_now(); bar <= bass->bar_now() + 1; ++bar) {
		snurra_bass_bar composed;
		QVERIFY(bass->notes_of(bar, composed));
		for (int s = 0; s < 16; ++s) {
			if (!composed[size_t(s)].on) continue;
			++notes;
			on_root += composed[size_t(s)].pitch % 12 == chords[bar % 4][0] % 12;
		}
	}
	QVERIFY2(notes >= 6 && on_root == notes, qPrintable(QStringLiteral("%1 of %2").arg(on_root).arg(notes)));
	/* And the chord follower, in the same rack: each bar the lane's triad. */
	QVERIFY(window->findChild<snurra_chord_panel *>());
	snurra_chord_follower *pad = node.followers()->follower_as<snurra_chord_follower>("chord");
	QVERIFY(pad);
	snurra_chord_params chord_asked;
	chord_asked.follow = 1;
	chord_asked.colour = 0;
	pad->set_params(chord_asked);
	pad->set_on(true);
	const int64_t from = bass->bar_now() + 2;
	QTRY_VERIFY_WITH_TIMEOUT(pad->bar_now() >= from, 10000);
	for (int64_t bar = from; bar <= from + 1; ++bar) {
		snurra_chord_bar composed;
		QTRY_VERIFY_WITH_TIMEOUT(pad->chords_of(bar, composed), 3000);
		const int *chord = chords[bar % 4];
		const uint16_t triad = uint16_t(1u << (chord[0] % 12) | 1u << (chord[1] % 12) | 1u << (chord[2] % 12));
		int sounding = 0;
		for (const snurra_chord_step &step : composed) {
			if (!step.on) continue;
			++sounding;
			QCOMPARE(step.mask, triad);
		}
		QVERIFY(sounding > 0);
	}
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
}

void embed_test::the_browser_previews_a_tune_in_the_headphones() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QTemporaryDir captures;
	const QString path = dir.filePath(QStringLiteral("intro.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(9 * 48000, [](int i) { return i < 3 * 48000 ? 0 : int(8000 * std::sin(2 * M_PI * 880 * i / 48000.0)); }));
	}
	snurra_dj dj;
	dj.resize(900, 600);
	dj.set_browser_folder(dir.path());
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	QVERIFY(!dj.preview(path));   /* no headphones: not heard */
	QVERIFY(dj.previewing().isEmpty());
	QCOMPARE(dj.add_listener(QStringLiteral("capture:") + captures.path()), 0);
	const QString capture = QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid()));
	/* The last quarter second in the headphones: loudness and pitch. */
	auto heard = [&capture](double &hz, double &rms) {
		QFile file(capture);
		if (!file.open(QIODevice::ReadOnly)) return false;
		const QByteArray all = file.readAll();
		std::vector<float> left;
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		const size_t span = 12000;
		if (left.size() < span) return false;
		int crossings = 0;
		double sum = 0;
		for (size_t i = left.size() - span; i < left.size(); ++i) {
			sum += double(left[i]) * left[i];
			if (i > left.size() - span && (left[i - 1] < 0) != (left[i] < 0)) ++crossings;
		}
		rms = std::sqrt(sum / double(span));
		hz = crossings / 2.0 / (double(span) / 48000);
		return true;
	};
	double hz = 0, rms = 0;
	QVERIFY(dj.preview(path));
	QCOMPARE(dj.previewing(), path);
	/* From a third in: the tone at once, not three seconds of intro. */
	QTest::qWait(800);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 880) < 30, qPrintable(QStringLiteral("previewed: %1 Hz at %2").arg(hz).arg(rms)));
	/* Seen under the list: the intro flat, the tone drawn; a click in the
	 * intro heard from there (silence), a click past it the tone again. */
	QWidget *strip = dj.findChild<QWidget *>(QStringLiteral("snurra-preview-strip"));
	QVERIFY(strip);
	QTRY_VERIFY(strip->isVisible());
	const int middle = strip->height() / 2;
	const QColor base = strip->palette().color(QPalette::Base);
	QTRY_VERIFY_WITH_TIMEOUT(strip->grab().toImage().pixelColor(strip->width() * 8 / 10, middle) != base, 5000);
	QCOMPARE(strip->grab().toImage().pixelColor(strip->width() / 10, middle), base);
	QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(strip->width() / 20, middle));
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms < 1e-3, qPrintable(QStringLiteral("clicked into the intro: %1").arg(rms)));
	QTest::mouseClick(strip, Qt::LeftButton, {}, QPoint(strip->width() * 7 / 10, middle));
	QTest::qWait(700);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms > 0.1 && qAbs(hz - 880) < 30, qPrintable(QStringLiteral("clicked past it: %1 Hz at %2").arg(hz).arg(rms)));
	QVERIFY(dj.preview(path));   /* again: stopped */
	QVERIFY(dj.previewing().isEmpty());
	QVERIFY(!strip->isVisible());
	QTest::qWait(600);
	QVERIFY(heard(hz, rms));
	QVERIFY2(rms < 1e-4, qPrintable(QStringLiteral("stopped: %1").arg(rms)));

	/* From a controller, the tune chosen in the browser. */
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/note80"), QStringLiteral("preview"), snurra_control_kind::button);
		bindings.save();
	}
	snurra_library *browser = dj.findChild<snurra_library *>();
	QTRY_COMPARE_WITH_TIMEOUT(browser->shown().size(), 1, 5000);
	browser->choose_row(0);
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_midi_event press;
	press.port = QStringLiteral("pads");
	press.kind = snurra_midi_event::note_on;
	press.number = 80;
	press.value = 127;
	press.at_us = snurra_clock_us();
	controller->take(press);
	QTRY_COMPARE_WITH_TIMEOUT(dj.previewing(), path, 2000);
	/* Loaded on a deck: the preview is done. */
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.previewing().isEmpty());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A phase meter (Traktor's): A heard most, B the same 120 BPM track. As
 * an instant double B is in step -- its meter near 0 -- and moved an
 * eighth of a second on, a quarter of a beat ahead: +0.25. The leader's
 * own head shows none, nor does a deck stopped.
 */
void embed_test::a_phase_meter_shows_a_deck_against_the_one_heard() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	const QString path = QFileInfo(dir.filePath(QStringLiteral("beat.wav"))).absoluteFilePath();
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(30 * 48000, [](int i) { return (i % 24000) < 2400 ? ((i / 60) % 2 ? 8000 : -8000) : 0; }));
	}
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.first = 0;
	snurra_cache_beats(path, -1, grid);
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(a);
	QTRY_VERIFY_WITH_TIMEOUT(a->beats().valid(), 5000);
	a->request_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(a->deck()->position_at(snurra_clock_us()) > 24000, 5000);
	QVERIFY(dj.load(1, media));
	snurra_tile *b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QVERIFY(b && b->playing());
	b->set_level(50);   /* A is the one heard */
	snurra_deck_head *head_a = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_deck_head *>();
	snurra_deck_head *head_b = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_deck_head *>();
	QVERIFY(head_a && head_b);
	QTRY_VERIFY_WITH_TIMEOUT(!std::isnan(head_b->phase_apart()), 3000);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(head_b->phase_apart()) < 0.03, qPrintable(QString::number(head_b->phase_apart())), 3000);
	QVERIFY(std::isnan(head_a->phase_apart()));
	/* An eighth of a second on: a quarter beat ahead. */
	b->seek_by(125000);
	QTRY_VERIFY2_WITH_TIMEOUT(std::abs(head_b->phase_apart() - 0.25) < 0.03, qPrintable(QString::number(head_b->phase_apart())), 3000);
	QWidget *meter = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<QWidget *>(QStringLiteral("snurra-phase"));
	QVERIFY(meter && meter->toolTip().contains(QLatin1String("ahead")));
	b->request_playing(false);
	QTRY_VERIFY_WITH_TIMEOUT(std::isnan(head_b->phase_apart()), 3000);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_controller_plays_the_touch_pad_across_up_and_by_its_touch() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc31"), QStringLiteral("pad_across"), snurra_control_kind::absolute);
		bindings.save();
	}
	snurra_dj dj;
	dj.resize(1400, 900);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = QStringLiteral("tone:440");
	QVERIFY(dj.load(0, media));
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	snurra_touch_pad *pad = dj.findChild<snurra_touch_pad *>();
	QVERIFY(controller && pad);
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QToolButton *toggle = dj.findChild<QToolButton *>(QStringLiteral("snurra-pad-toggle"));
	if (toggle && toggle->isVisible() && !pad->isVisible()) toggle->click();
	QTRY_VERIFY_WITH_TIMEOUT(pad->isVisible(), 2000);
	QWidget *surface = pad->surface_widget();
	QCOMPARE(surface->property("snurra_control").toString(), QStringLiteral("pad"));
	auto send = [&](snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = snurra_clock_us();
		controller->take(made);
		QTest::qWait(10);
	};
	controller->set_learning(true);
	const QPoint upper(surface->width() / 2, surface->height() / 4);
	QTest::mousePress(surface, Qt::LeftButton, Qt::NoModifier, upper);
	for (int i = 0; i < 12; ++i) send(snurra_midi_event::cc, 30, 10 + i * 8);
	QTest::mouseRelease(surface, Qt::LeftButton, Qt::NoModifier, upper);
	const QPoint lower(surface->width() / 2, surface->height() * 3 / 4);
	QTest::mousePress(surface, Qt::LeftButton, Qt::NoModifier, lower);
	for (int i = 0; i < 3; ++i) {
		send(snurra_midi_event::note_on, 50, 127);
		send(snurra_midi_event::note_off, 50, 0);
	}
	QTest::mouseRelease(surface, Qt::LeftButton, Qt::NoModifier, lower);
	controller->set_learning(false);
	{
		snurra_bindings kept;
		kept.load();
		QVERIFY2(kept.control_for(QStringLiteral("pads/ch1/cc30")) == QLatin1String("pad_up"), qPrintable(kept.lines().join(QLatin1Char('|'))));
		QVERIFY2(kept.control_for(QStringLiteral("pads/ch1/note50")) == QLatin1String("pad_touch"), qPrintable(kept.lines().join(QLatin1Char('|'))));
	}
	/* Learning touched nothing. */
	QVERIFY(!pad->touched());

	snurra_fx &unit = tile->deck()->fx(2);
	send(snurra_midi_event::cc, 31, 127);
	QVERIFY(pad->touched());
	QVERIFY(unit.on());
	QCOMPARE(pad->place().x(), 1.0);
	QTRY_VERIFY_WITH_TIMEOUT(!pad->touched(), 2000);
	QVERIFY(!unit.on());

	send(snurra_midi_event::note_on, 50, 127);
	QVERIFY(pad->touched());
	send(snurra_midi_event::cc, 30, 0);
	QCOMPARE(pad->place().y(), 0.0);
	QTest::qWait(snurra_touch_pad::LET_GO_MS * 2);
	QVERIFY(pad->touched());
	QVERIFY(unit.on());
	send(snurra_midi_event::note_off, 50, 0);
	QVERIFY(!pad->touched());
	QVERIFY(!unit.on());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * The loop length knob (the holder, 2026-12-11: "the loop length knob
 * effect"): a controller's encoder, learned on the loop as its length,
 * turned down a step at a time while the loop plays -- 4 beats, 2, 1,
 * 1/2 ... 1/32, a roll's build-up -- and back up. At every step the deck
 * keeps the loop itself and is heard inside it, from the same start.
 */
void embed_test::a_loops_length_knob_turns_it_down_to_a_32nd_as_it_plays() {
#ifdef CONFIG_SNURRA_DJ
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers")); });
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc21"), QStringLiteral("ch_1_loop_size"), snurra_control_kind::relative);
		bindings.bind(QStringLiteral("pads/ch1/note41"), QStringLiteral("ch_1_loop"), snurra_control_kind::button);
		bindings.save();
	}
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 40, [](int) { return 1000; }));
	file.close();
	/* Its grid kept before it is loaded, so the analysis hands back this one
	 * (a grid set after waiting it out was undone when it finished later). */
	snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(controller && deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(deck->beats().period, 24000.0, 10000);
	deck->set_playing(true);
	QTest::qWait(1500);
	qint64 at = snurra_clock_us();
	auto send = [&](snurra_midi_event::kind_t kind, int number, int value) {
		snurra_midi_event made;
		made.port = QStringLiteral("pads");
		made.kind = kind;
		made.number = number;
		made.value = value;
		made.at_us = (at += 2000000);
		controller->take(made);
	};
	deck->set_loop_size(2);
	send(snurra_midi_event::note_on, 41, 127);   /* the loop's button: on, 4 beats */
	QVERIFY(deck->looping());
	const int64_t from = deck->loop_from();
	auto inside = [&](int size) -> QString {
		const int64_t length = std::llround(std::ldexp(24000.0, size));
		if (deck->loop_size() != size || deck->loop_to() - deck->loop_from() != length) return QStringLiteral("size %1, %2 long").arg(deck->loop_size()).arg(deck->loop_to() - deck->loop_from());
		if (deck->loop_from() != from) return QStringLiteral("from %1, not %2").arg(deck->loop_from()).arg(from);
		if (deck->deck()->kept_loop_to() != deck->loop_to()) return QStringLiteral("the deck keeps %1, not %2").arg(deck->deck()->kept_loop_to()).arg(deck->loop_to());
		for (int i = 0; i < 20; ++i) {
			QTest::qWait(10);
			const int64_t frame = deck->frame_now();
			if (frame < deck->loop_from() || frame >= deck->loop_to() + 480) {
				QStringList seen;
				for (int j = 0; j < 8; ++j) {
					QTest::qWait(3);
					seen << QString::number(deck->frame_now());
				}
				return QStringLiteral("heard at %1, outside [%2, %3); then %4").arg(frame).arg(deck->loop_from()).arg(deck->loop_to()).arg(seen.join(QLatin1Char(' ')));
			}
		}
		return QString();
	};
	QString fault = inside(2);
	QVERIFY2(fault.isEmpty(), qPrintable(fault));
	for (int size = 1; size >= snurra_tile::LOOP_SMALLEST; --size) {
		send(snurra_midi_event::cc, 21, 127);   /* one step down */
		fault = inside(size);
		QVERIFY2(fault.isEmpty(), qPrintable(QStringLiteral("down to %1: ").arg(size) + fault));
	}
	send(snurra_midi_event::cc, 21, 127);   /* past the smallest: stays */
	QCOMPARE(deck->loop_size(), snurra_tile::LOOP_SMALLEST);
	for (int size = snurra_tile::LOOP_SMALLEST + 1; size <= 2; ++size) {
		send(snurra_midi_event::cc, 21, 1);   /* one step up */
		fault = inside(size);
		QVERIFY2(fault.isEmpty(), qPrintable(QStringLiteral("up to %1: ").arg(size) + fault));
	}
	send(snurra_midi_event::note_on, 41, 127);   /* off: plays on */
	QVERIFY(!deck->looping());
	QCOMPARE(deck->deck()->kept_loop_to(), int64_t(0));
	QTRY_VERIFY_WITH_TIMEOUT(deck->frame_now() > from + 4 * 24000 + 4800, 4000);

	/* The touch pad's "Loop roll", the same on a finger: across its
	 * length, a 1/32 at the left and 4 beats at the right, the deck
	 * keeping each; slip on while it rolls, as it was once let go. */
	snurra_touch_pad *pad = dj.findChild<snurra_touch_pad *>();
	QVERIFY(pad);
	int roll = -1;
	for (int i = 0; i < snurra_touch_pad::programs(); ++i)
		if (snurra_touch_pad::program_name(i) == QLatin1String("Loop roll")) roll = i;
	QVERIFY(roll >= 0);
	pad->set_program(roll);
	pad->set_target(0);
	QVERIFY(!deck->slip());
	pad->touch(QPointF(0.01, 0.5));
	QVERIFY(deck->looping() && deck->slip());
	QCOMPARE(deck->loop_size(), snurra_tile::LOOP_SMALLEST);
	QCOMPARE(deck->deck()->kept_loop_to(), deck->loop_to());
	pad->touch(QPointF(0.99, 0.5));
	QCOMPARE(deck->loop_size(), 2);
	pad->lift();
	QVERIFY(!deck->looping());
	QVERIFY(!deck->slip());
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Slip (2026-12-11): a loop, a hand on the record and a hot cue held each
 * move what is heard while the track runs on beneath; let go, it plays
 * from where the track has got to, within 10 ms of an unbroken count.
 * Without slip the same loop let go plays on from inside it -- the
 * control, so the count is not met by the deck merely playing on.
 */
void embed_test::slip_plays_on_from_where_the_track_got_to() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 60, [](int) { return 1000; }));
	file.close();
	/* Its grid kept before it is loaded, so the analysis hands back this
	 * one: a grid set after a 1.5 s wait was undone, under
	 * AddressSanitizer every time, by the analysis finishing later with
	 * no beat, and the loops were then a jump's length, not two beats. */
	snurra_cache_beats(file.fileName(), -1, snurra_beat_grid{ 12000, 0, 10, 48000 });
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(deck->beats().period, 12000.0, 10000);
	deck->set_playing(true);
	QTest::qWait(300);
	/* Where an unbroken count from now says it is, in ms off. */
	const qint64 start_us = snurra_clock_us();
	const int64_t start = deck->deck()->position_at(start_us);
	auto off_ms = [&] {
		const qint64 now = snurra_clock_us();
		return double(deck->deck()->position_at(now) - start - snurra_us_to_frames(now - start_us, 48000)) * 1000 / 48000;
	};
	QVERIFY(!deck->findChild<QToolButton *>(QStringLiteral("snurra-loop"))->font().underline());
	deck->set_slip(true);
	QVERIFY(deck->slip());
	QVERIFY(deck->findChild<QToolButton *>(QStringLiteral("snurra-loop"))->font().underline());
	QCOMPARE(deck->slip_frame(), int64_t(-1));

	/* A loop of two beats, half a second, round twice and more, let go. */
	deck->set_loop_size(qEnvironmentVariableIntValue("SLIP_SIZE_PROBE") ? 0 : 1);
	deck->set_loop(true);
	QVERIFY(deck->looping());
	QTest::qWait(1500);
	QVERIFY2(off_ms() < -400, qPrintable(QStringLiteral("looping: %1 ms off, at %2 in [%3, %4)").arg(off_ms()).arg(deck->frame_now()).arg(deck->loop_from()).arg(deck->loop_to())));   /* the loop holds it back */
	QVERIFY(std::abs(double(deck->slip_frame() - start - snurra_us_to_frames(snurra_clock_us() - start_us, 48000))) < 480);
	deck->set_loop(false);
	QTest::qWait(400);
	QVERIFY2(std::abs(off_ms()) < 10, qPrintable(QStringLiteral("loop: %1 ms off").arg(off_ms())));
	QCOMPARE(deck->slip_frame(), int64_t(-1));

	/* A hand, a second back, let go. */
	deck->hold_by_hand(true);
	deck->deck()->set_hand(double(deck->frame_now() - 48000));
	QTest::qWait(600);
	deck->hold_by_hand(false);
	QTest::qWait(400);
	QVERIFY2(std::abs(off_ms()) < 10, qPrintable(QStringLiteral("hand: %1 ms off").arg(off_ms())));

	/* A hot cue some seconds back, held a second. */
	deck->move_hot_cue(0);
	QTest::qWait(2000);
	deck->hot_cue_pressed(0);
	QTest::qWait(1000);
	QVERIFY(off_ms() < -1000);
	deck->hot_cue_released();
	QTest::qWait(400);
	QVERIFY2(std::abs(off_ms()) < 10, qPrintable(QStringLiteral("hot cue: %1 ms off").arg(off_ms())));
	/* The same by its pad, held past the hold that opens its menu: the
	 * slip ends on letting go, not held for good by a menu that took the
	 * press. */
	QToolButton *pad = nullptr;
	for (QToolButton *one : deck->findChildren<QToolButton *>())
		if (one->accessibleName() == QLatin1String("Hot cue 1")) pad = one;
	QVERIFY(pad);
	deck->set_touch(true);   /* where a hold opens the pad's menu */
	QTest::mousePress(pad, Qt::LeftButton);
	QTest::qWait(1000);
	QVERIFY(pad->isDown());
	QVERIFY(off_ms() < -1000);
	QTest::mouseRelease(pad, Qt::LeftButton);
	QTest::qWait(400);
	QVERIFY2(std::abs(off_ms()) < 10, qPrintable(QStringLiteral("hot cue pad: %1 ms off").arg(off_ms())));
	deck->set_touch(false);

	/* The control: slip off, the loop let go plays on from inside it. */
	deck->set_slip(false);
	deck->set_loop(true);
	const int64_t loop_end = deck->loop_to();
	QTest::qWait(1200);
	deck->set_loop(false);
	QTest::qWait(400);
	QVERIFY2(deck->frame_now() < loop_end + 48000 / 2, qPrintable(QStringLiteral("no slip: at %1, the loop ended at %2").arg(deck->frame_now()).arg(loop_end)));
	QVERIFY2(off_ms() < -400, qPrintable(QStringLiteral("no slip: %1 ms off, at %2, the loop ended at %3").arg(off_ms()).arg(deck->frame_now()).arg(loop_end)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * A timed seek (start_at, as a jump and a loop's way back make one): asked
 * for a moment 400 ms on, the position reported never steps back before
 * that moment -- it is the old place, heard -- and is the target from
 * then on, while the plan is the target from the asking. It read the
 * target, then the old place, then the target, for some 100 ms before
 * every jump (2026-11-14).
 */
void embed_test::a_timed_seek_is_reported_where_it_is_heard() {
#ifdef CONFIG_SNURRA_DJ
	QTemporaryDir dir;
	QFile file(dir.filePath(QStringLiteral("deck.wav")));
	QVERIFY(file.open(QIODevice::WriteOnly));
	file.write(make_wav_of(48000 * 40, [](int) { return 1000; }));
	file.close();
	snurra_dj dj;
	snurra_media media;
	media.path = file.fileName();
	QVERIFY(dj.load(0, media));
	dj.show();
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(tile);
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0, 3000);
	tile->set_playing(true);
	QTest::qWait(800);
	snurra_deck *deck = tile->deck();
	const qint64 asked_at = snurra_clock_us();
	const qint64 moment = asked_at + 400000;
	const int64_t target = deck->position_at(asked_at) + 20 * 48000;
	deck->start_at(target, moment);
	int64_t last = -1;
	int backward = 0;
	int planned_wrong = 0;
	double worst_after_ms = 0;
	while (snurra_clock_us() < moment + 400000) {
		QTest::qWait(5);
		const qint64 now = snurra_clock_us();
		const int64_t heard = deck->position_at(now);
		if (now < moment - 20000) {
			if (heard < last) ++backward;
			if (heard >= target) ++backward;   /* the target before its moment */
			if (deck->planned_at(now) < target) ++planned_wrong;
			last = heard;
		} else if (now > moment + 100000) {
			const int64_t expected = target + snurra_us_to_frames(now - moment, 48000);
			worst_after_ms = std::max(worst_after_ms, std::abs(double(heard - expected)) * 1000 / 48000);
		}
	}
	qInfo("before the moment: %d steps back or early; plan off %d times; after it, %.1f ms off at worst", backward, planned_wrong, worst_after_ms);
	QCOMPARE(backward, 0);
	QCOMPARE(planned_wrong, 0);
	QVERIFY2(worst_after_ms < 5, qPrintable(QString::number(worst_after_ms)));
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/*
 * Key sync (Traktor's): the leader in A minor, 8A. D minor (7A) goes down
 * five semitones to A minor; C major (8B, its relative) stays; at +6 %
 * without key lock D minor is heard as Eb minor (2A) and goes six up.
 * The leader's own shift counts: shifted two up, to B minor (10A), D
 * minor goes three down, to B minor too.
 */
void embed_test::key_sync_moves_a_tile_into_the_leaders_key() {
	snurra_node node;
	snurra_tile_state state = placed(QStringLiteral("a"), 0, 0);
	state.controls = true;
	snurra_tile *leader = node.add_tile(state);
	snurra_tile *mine = node.add_tile(placed(QStringLiteral("b"), 0, 1));
	snurra_beat_grid grid;
	grid.rate = 48000;
	grid.period = 24000;
	grid.key = 21;
	leader->set_beats(grid);
	QToolButton *button = node.findChild<QToolButton *>(QStringLiteral("snurra-key-sync"));
	QVERIFY(button && button->isEnabled());
	auto synced = [&](int key, float tempo, bool key_lock) {
		snurra_beat_grid ours = grid;
		ours.key = key;
		mine->set_beats(ours);
		mine->set_key_lock(key_lock);
		mine->set_tempo(tempo);
		mine->set_key_shift(0);
		if (!mine->match_key_of(leader)) return 99;
		return mine->state().key_shift;
	};
	QCOMPARE(synced(14, 1.0f, true), -5);
	QCOMPARE(snurra_key_name(mine->key_heard()), QStringLiteral("8A Am"));
	QCOMPARE(synced(0, 1.0f, true), 0);
	QCOMPARE(synced(14, 1.06f, false), 6);
	QCOMPARE(snurra_key_name(mine->key_heard()), QStringLiteral("8A Am"));
	leader->set_key_shift(2);
	QCOMPARE(synced(14, 1.0f, true), -3);
	QCOMPARE(snurra_key_name(mine->key_heard()), QStringLiteral("10A Bm"));
	snurra_beat_grid none = grid;
	none.key = -1;
	mine->set_beats(none);
	QVERIFY(!mine->match_key_of(leader));
}

/*
 * Find tempos (the library's button): a folder of a 120 kick, a 126 kick
 * and a steady tone. Listed, nothing is analysed, however long it waits;
 * asked, the kicks get their BPM and keep it (beats.h), and the tone,
 * with no beat, stays blank.
 */
void embed_test::the_library_finds_tempos_only_when_asked() {
	QTemporaryDir dir;
	const QString slow = kick_file(dir, QStringLiteral("a slow.wav"), 120, 0.1);
	const QString fast = kick_file(dir, QStringLiteral("b fast.wav"), 126, 0.2);
	QFile tone(dir.filePath(QStringLiteral("c tone.wav")));
	QVERIFY(tone.open(QIODevice::WriteOnly));
	tone.write(make_wav_of(48000 * 8, [](int i) { return int(8000 * std::sin(2 * M_PI * 440 * i / 48000.0)); }));
	tone.close();
	snurra_library library(dir.path());
	QTRY_VERIFY_WITH_TIMEOUT(!library.scanning(), 5000);
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	auto bpm_of = [&](const QString &path) { return model->index(int(library.shown().indexOf(path)), 2).data().toString(); };
	QTest::qWait(500);
	QVERIFY2(bpm_of(slow).isEmpty() && bpm_of(fast).isEmpty(), "a tempo was found without being asked for");
	snurra_beat_grid kept;
	QVERIFY(!snurra_cached_beats(slow, -1, 48000, kept));

	QPushButton *find = library.findChild<QPushButton *>(QStringLiteral("snurra-find-tempos"));
	QVERIFY(find);
	find->click();
	QVERIFY(library.finding_tempos());
	QTRY_VERIFY_WITH_TIMEOUT(!library.finding_tempos(), 20000);
	QCOMPARE(bpm_of(slow), QStringLiteral("120.0"));
	QCOMPARE(bpm_of(fast), QStringLiteral("126.0"));
	QVERIFY(bpm_of(dir.filePath(QStringLiteral("c tone.wav"))).isEmpty());
	QVERIFY(find->isEnabled());
	QVERIFY(snurra_cached_beats(slow, -1, 48000, kept) && qAbs(kept.bpm() - 120) < 0.1);

	/* Sorted by the column clicked: BPM by number, the tone with none
	 * last whichever way; Folder, the first order, by path. */
	QTreeView *view = library.findChild<QTreeView *>();
	const QString tone_path = dir.filePath(QStringLiteral("c tone.wav"));
	view->sortByColumn(2, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ fast, slow, tone_path }));
	view->sortByColumn(2, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ slow, fast, tone_path }));
	view->sortByColumn(0, Qt::DescendingOrder);
	QCOMPARE(library.shown(), (QStringList{ tone_path, fast, slow }));
	view->sortByColumn(4, Qt::AscendingOrder);
	QCOMPARE(library.shown(), (QStringList{ slow, fast, tone_path }));
}

/*
 * The scans as the browser shows them (the holder, 2026-12-17: "a realtime
 * very fast scanner that fills in when scans haven't been done yet.
 * Replaced by a slow scan when it completes"): a list never scanned has its
 * tempos by itself, dimmed; scanned, they are black, and the year the tune
 * sounds like is beside them where that column is shown.
 */
void embed_test::what_is_in_sight_fills_in_at_a_glance_and_then_for_good() {
	QSettings settings(QStringLiteral("snurra"), QStringLiteral("snurra"));
	settings.setValue(QStringLiteral("scan/quick"), true);
	settings.setValue(QStringLiteral("library/fields"), QStringLiteral("name bpm key like"));
	auto clean = qScopeGuard([] {
		QSettings kept(QStringLiteral("snurra"), QStringLiteral("snurra"));
		kept.setValue(QStringLiteral("scan/quick"), false);
		kept.remove(QStringLiteral("library/fields"));
	});
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("tune.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 80, [](int i) {
			const int at = i % 24000;
			return int(15000 * std::exp(-at / 900.0) * std::sin(at * 0.015) + 1500 * std::sin(i * 2 * M_PI * 440 / 48000.0) + 1500 * std::sin(i * 2 * M_PI * 554.37 / 48000.0));
		}));
	}
	snurra_library library(dir.path());
	library.resize(900, 400);
	library.show();
	QAbstractItemModel *model = library.findChild<QTreeView *>()->model();
	auto cell = [&](const char *field, int role = Qt::DisplayRole) {
		for (int column = 0; column < model->columnCount(); ++column)
			if (model->headerData(column, Qt::Horizontal).toString() == QLatin1String(field)) return model->index(0, column).data(role);
		return QVariant();
	};
	QTRY_COMPARE_WITH_TIMEOUT(cell("BPM").toString(), QStringLiteral("120.0"), 60000);
	QVERIFY(cell("BPM", Qt::ForegroundRole).isValid() && cell("BPM", Qt::ToolTipRole).toString().contains("glance"));
	QTRY_VERIFY_WITH_TIMEOUT(cell("Sounds like").toString().toInt() > 1950, 60000);
	library.find_tempos();
	QVERIFY(library.finding_tempos());
	QTRY_VERIFY_WITH_TIMEOUT(!library.finding_tempos(), 200000);
	QCOMPARE(cell("BPM").toString(), QStringLiteral("120.0"));
	QVERIFY(!cell("BPM", Qt::ForegroundRole).isValid() && !cell("Sounds like", Qt::ForegroundRole).isValid());
	QVERIFY(cell("Sounds like", Qt::ToolTipRole).toString().contains("give or take"));
	library.find_tempos();   /* all there is to know: nothing to do */
	QVERIFY(!library.finding_tempos());
}

/*
 * A cue sheet beside a file, as hydra writes beside a saved mix: its
 * tracks are the file's chapters, from INDEX 01 at 75 frames a second,
 * titled "PERFORMER - TITLE" -- the sheet's performer where a track has
 * none -- INDEX 00 passed over. A sheet of two files gives each its own.
 */
void embed_test::a_cue_sheet_beside_a_file_is_its_tracklist() {
	QTemporaryDir dir;
	auto write = [&dir](const QString &name, const QByteArray &bytes) {
		QFile file(dir.filePath(name));
		return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
	};
	QVERIFY(write(QStringLiteral("mix.wav"), make_wav_of(48000 * 10, [](int) { return 0; })));
	QVERIFY(write(QStringLiteral("mix.cue"), "PERFORMER \"Sheet DJ\"\nTITLE \"The Mix\"\nFILE \"mix.wav\" WAVE\n"
	                                         "  TRACK 01 AUDIO\n    PERFORMER \"A\"\n    TITLE \"One\"\n    INDEX 01 00:00:00\n"
	                                         "  TRACK 02 AUDIO\n    TITLE \"Two\"\n    INDEX 01 00:03:00\n"
	                                         "  TRACK 03 AUDIO\n    PERFORMER \"C\"\n    TITLE \"Three\"\n"
	                                         "    INDEX 00 00:05:00\n    INDEX 01 00:06:37\n"));
	const std::vector<snurra_chapter> read = snurra_read_chapters(dir.filePath(QStringLiteral("mix.wav")));
	QCOMPARE(int(read.size()), 3);
	QCOMPARE(read[0].start_us, qint64(0));
	QCOMPARE(read[1].start_us, qint64(3000000));
	QCOMPARE(read[2].start_us, qint64(6000000 + 37 * 1000000 / 75));
	QCOMPARE(read[0].title, QStringLiteral("A - One"));
	QCOMPARE(read[1].title, QStringLiteral("Sheet DJ - Two"));
	QCOMPARE(read[2].title, QStringLiteral("C - Three"));

	QVERIFY(write(QStringLiteral("two.cue"), "FILE \"a.wav\" WAVE\n  TRACK 01 AUDIO\n    TITLE \"A1\"\n    INDEX 01 00:00:00\n"
	                                         "  TRACK 02 AUDIO\n    TITLE \"A2\"\n    INDEX 01 00:01:00\n"
	                                         "FILE \"b.wav\" WAVE\n  TRACK 03 AUDIO\n    TITLE \"B1\"\n    INDEX 01 00:00:00\n"));
	const std::vector<snurra_chapter> b = snurra_read_cue(dir.filePath(QStringLiteral("two.cue")), dir.filePath(QStringLiteral("b.wav")));
	QCOMPARE(int(b.size()), 1);
	QCOMPARE(b[0].title, QStringLiteral("B1"));
	QCOMPARE(int(snurra_read_cue(dir.filePath(QStringLiteral("two.cue")), dir.filePath(QStringLiteral("a.wav"))).size()), 2);
}

/*
 * A train's crossfade as curves (project.md sec 3b): A 10 s, B 4 s and C
 * 10 s in a lane, D 6 s alone below. The overlap is 5 s capped at half the
 * shorter, so 2 s each side of B: A fades out over its last fifth, B in
 * and out over a half each, C in over its first fifth; D, with no
 * neighbour, has none. Drawn: A's waveform is not what it is without.
 */
void embed_test::a_trains_crossfade_is_drawn_on_its_tiles() {
	snurra_node node;
	auto lasting = [](const QString &name, int row, int column, qint64 us) {
		snurra_tile_state state = placed(name, row, column);
		state.duration_us = us;
		return state;
	};
	snurra_tile *a = node.add_tile(lasting(QStringLiteral("a"), 0, 0, 10000000));
	snurra_tile *b = node.add_tile(lasting(QStringLiteral("b"), 0, 1, 4000000));
	snurra_tile *c = node.add_tile(lasting(QStringLiteral("c"), 0, 2, 10000000));
	snurra_tile *d = node.add_tile(lasting(QStringLiteral("d"), 1, 0, 6000000));
	node.resize(800, 300);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	auto near = [](QPair<double, double> got, double in, double out) {
		return qAbs(got.first - in) < 1e-3 && qAbs(got.second - out) < 1e-3;
	};
	QTRY_VERIFY_WITH_TIMEOUT(near(a->crossfade(), 0, 0.2), 2000);
	QVERIFY2(near(b->crossfade(), 0.5, 0.5), "B does not cross both ways over half of it");
	QVERIFY2(near(c->crossfade(), 0.2, 0), "C does not fade in over its first fifth");
	QVERIFY2(near(d->crossfade(), 0, 0), "a lone lane has a crossfade");

	QWidget *waveform = waveform_of(a);
	QVERIFY(waveform);
	const QImage with = waveform->grab().toImage();
	a->set_crossfade(0, 0);
	const QImage without = waveform->grab().toImage();
	int differ = 0;
	for (int y = 0; y < with.height(); ++y)
		for (int x = 0; x < with.width(); ++x)
			if (with.pixel(x, y) != without.pixel(x, y)) {
				QVERIFY2(x >= with.width() * 0.8 - 2, "the fade out is drawn outside A's last fifth");
				++differ;
			}
	QVERIFY2(differ > with.width() / 10, "A's fade out is not drawn");
}

/*
 * A host's dark palette (hydra's, qtkit's, which BeerSSH and fuzzypickles
 * take): Mid darker than the window, as a style shades frames. The part
 * of the waveform still to come stands off the ground all the same --
 * drawn in Mid, it was 0.04 of luma from it, all but unseen.
 */
void embed_test::the_waveform_to_come_shows_on_a_hosts_dark_palette() {
	snurra_node node;
	QPalette dark;
	const QColor window(0x2b, 0x2b, 0x2e);
	dark.setColor(QPalette::Window, window);
	dark.setColor(QPalette::WindowText, QColor(0xe6, 0xe6, 0xe6));
	dark.setColor(QPalette::Text, QColor(0xe6, 0xe6, 0xe6));
	dark.setColor(QPalette::Base, QColor(0x1f, 0x1f, 0x22));
	dark.setColor(QPalette::Highlight, QColor(0x3d, 0x7e, 0xb8));
	dark.setColor(QPalette::Mid, window.darker(130));
	/* As a host gives it: the whole application's. */
	const QPalette was = QApplication::palette();
	QApplication::setPalette(dark);
	auto restore = qScopeGuard([was] { QApplication::setPalette(was); });
	snurra_tile_state tone = placed(QStringLiteral("tone:220"), 0, 0);
	tone.playing = false;
	snurra_tile *tile = node.add_tile(tone);
	node.resize(600, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	QWidget *waveform = waveform_of(tile);
	QVERIFY(waveform);
	auto luma = [](const QColor &c) { return 0.2126 * c.redF() + 0.7152 * c.greenF() + 0.0722 * c.blueF(); };
	auto seen = [&] {
		const QImage drawn = waveform->grab().toImage();
		int count = 0;
		for (int y = 0; y < drawn.height(); ++y)
			for (int x = 0; x < drawn.width(); ++x)
				if (luma(drawn.pixelColor(x, y)) - luma(window) > 0.12) ++count;
		/* More than the playhead's one column. */
		return count > 4 * drawn.height();
	};
	QTRY_VERIFY_WITH_TIMEOUT(seen(), 3000);
}

/*
 * About (the holder, 2026-11-23): in the window's right-click menu, as
 * the player sets it -- its version and copyright, the address escaped --
 * and not there in a host's window, which has its own; the waveforms'
 * look the same.
 */
void embed_test::about_is_in_the_right_click_menu() {
	snurra_node node;
	snurra_tile *tile = node.add_tile(placed(QStringLiteral("tone:220"), 0, 0));
	node.resize(600, 200);
	node.show();
	QVERIFY(QTest::qWaitForWindowExposed(&node));
	auto offered = [&]() -> QString {
		QString said;
		QTimer::singleShot(200, [&said] {
			QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
			if (!menu) return;
			bool colours = false;
			for (QAction *action : menu->actions()) {
				if (action->objectName() == QLatin1String("snurra-about")) said = action->text();
				/* The waveforms' look with it, the player's too. */
				if (action->menu() && action->text() == QLatin1String("Waveform colours")) colours = true;
			}
			if (colours) said += QStringLiteral(" + colours");
			menu->close();
		});
		const QPoint over = tile->geometry().center();
		QContextMenuEvent asked(QContextMenuEvent::Mouse, over, node.mapToGlobal(over));
		QCoreApplication::sendEvent(&node, &asked);
		QTest::qWait(300);
		return said;
	};
	QVERIFY2(offered().isEmpty(), "a host's window offers snurra's About");
	snurra_set_about(QStringLiteral("<p>snurra 9</p><p>%1</p>")
	                         .arg(QStringLiteral("Copyright (C) 2026 Nabeel Sowan <nabeel@vibes.se>").toHtmlEscaped()));
	auto unset = qScopeGuard([] { snurra_set_about(QString()); });
	QCOMPARE(offered(), QStringLiteral("About snurra + colours"));

	/* Chosen, the box says whose, the address shown rather than dropped. */
	QString shown;
	QTimer::singleShot(200, [&shown] {
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		if (!menu) return;
		for (QAction *action : menu->actions())
			if (action->objectName() == QLatin1String("snurra-about")) {
				QTimer::singleShot(300, [&shown] {
					if (QMessageBox *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
						QTextDocument text;
						text.setHtml(box->text());
						shown = text.toPlainText();
						box->accept();
					}
				});
				action->trigger();
			}
		menu->close();
	});
	const QPoint over = tile->geometry().center();
	QContextMenuEvent asked(QContextMenuEvent::Mouse, over, node.mapToGlobal(over));
	QCoreApplication::sendEvent(&node, &asked);
	QTRY_VERIFY_WITH_TIMEOUT(!shown.isEmpty(), 3000);
	QVERIFY2(shown.contains(QLatin1String("Copyright (C) 2026 Nabeel Sowan <nabeel@vibes.se>")), qPrintable(shown));
}

/*
 * Sync (project.md sec 4): two kicks stacked and playing, 120 BPM and 126,
 * their beats apart. Sync on the 126: its tempo becomes 120/126, and once
 * the bend has played out its beats fall on the 120's, to a millisecond.
 */
void embed_test::sync_matches_a_beat_to_another() {
	QTemporaryDir dir;
	const QString slow = kick_file(dir, QStringLiteral("slow.wav"), 120, 0.1);
	const QString fast = kick_file(dir, QStringLiteral("fast.wav"), 126, 0.33);
	snurra_node node;
	snurra_tile_state a = placed(slow, 0, 0);
	snurra_tile_state b = placed(fast, 1, 0);
	a.duration_us = b.duration_us = 20000000;
	snurra_tile *leader = node.add_tile(a);
	snurra_tile *follower = node.add_tile(b);
	QTRY_VERIFY_WITH_TIMEOUT(leader->beats().valid() && follower->beats().valid(), 15000);
	leader->request_playing(true);
	QTest::qWait(500);
	QVERIFY(leader->playing() && follower->playing());
	QVERIFY(node.sync(follower));
	QVERIFY2(std::abs(follower->tempo() * follower->beats().bpm() - leader->tempo() * leader->beats().bpm()) < 0.01,
	         qPrintable(QStringLiteral("tempo %1 makes %2 BPM against %3")
	                            .arg(follower->tempo())
	                            .arg(follower->tempo() * follower->beats().bpm())
	                            .arg(leader->beats().bpm())));
	QTest::qWait(3500);   /* half a beat at most, bent at a tenth: under 2.5 s */
	auto phase_ms = [](snurra_tile *tile) {
		const snurra_beat_grid grid = tile->beats();
		const double beats = (double(tile->frame_now()) - grid.first) / grid.period;
		return (beats - std::floor(beats)) * grid.period / 48000 / tile->tempo() * 1000;
	};
	double apart = phase_ms(follower) - phase_ms(leader);
	const double beat_ms = 60000.0 / 120;
	if (apart > beat_ms / 2) apart -= beat_ms;
	if (apart < -beat_ms / 2) apart += beat_ms;
	qInfo("sync: tempo %.5f, beats %.2f ms apart", follower->tempo(), apart);
	/* Within 2 ms: the follower is off tempo 1 with key lock on (the
	 * default since 2026-11-25), so it is read through WSOLA, which moves
	 * in its own grains -- 1.2 ms measured where varispeed gave under 1.
	 * Two beats are heard as a flam from about 5 ms. */
	QVERIFY2(std::abs(apart) < 2, qPrintable(QStringLiteral("the beats %1 ms apart").arg(apart)));
}

/*
 * Tempo in a stack (project.md sec 4): the lower lane at +10 %. A seek of
 * the group to 10 s puts the upper at 10 s of its track and the lower at
 * 11 s; played on, the lower's track goes 1.1 times as fast.
 */
void embed_test::a_lane_at_a_tempo_keeps_the_groups_time() {
	snurra_node node;
	snurra_tile_state a = placed(QStringLiteral("a"), 0, 0);
	snurra_tile_state b = placed(QStringLiteral("b"), 1, 0);
	a.duration_us = b.duration_us = 60000000;
	snurra_tile *upper = node.add_tile(a);
	snurra_tile *lower = node.add_tile(b);
	lower->set_tempo(1.1f);
	upper->jump(1, false);   /* the group, paused, to 10 s */
	QTest::qWait(100);
	QCOMPARE(upper->state().position_us, qint64(10000000));
	QCOMPARE(lower->state().position_us, qint64(11000000));
	upper->request_playing(true);
	QTest::qWait(1200);
	const double up = double(upper->state().position_now() - 10000000);
	const double down = double(lower->state().position_now() - 11000000);
	qInfo("played: upper %.0f us, lower %.0f us, %.4f times", up, down, down / up);
	QVERIFY2(up > 500000, "the group did not play");
	QVERIFY2(std::abs(down / up - 1.1) < 0.01, qPrintable(QStringLiteral("the lower went %1 times as fast").arg(down / up)));
}

/*
 * The facade (embed.h), as BeerSSH uses it: a host's bytes, a quarter here,
 * play and hold where they stop; closing every tile says emptied. Names say
 * what snurra would try.
 */
void embed_test::a_player_plays_a_hosts_bytes_and_says_when_empty() {
#ifdef CONFIG_SNURRA_DJ
	QCOMPARE(SNURRA_EMBED_VERSION, 8);   /* 2: subtitles; 3: snurra_dj; 4: position, state, ended; 5: four decks, the wire; 6: a nested track's socket; 7: unfold on arrival; 8: show_player */
	QVERIFY(snurra_player::can_play(QStringLiteral("set.FLAC")));
	QVERIFY(snurra_player::can_play(QStringLiteral("film.mkv")));
	QVERIFY(!snurra_player::can_play(QStringLiteral("notes.txt")));
	QVERIFY(!snurra_player::can_play(QStringLiteral("README")));
	/* The kinds the browser adds by extension, a host's player too. */
	for (const char *name : { "a.tta", "a.caf", "a.eac3", "a.VOB", "a.mpc" })
		QVERIFY2(snurra_player::can_play(QString::fromLatin1(name)), name);
	QCOMPARE(snurra_player::can_play(QStringLiteral("a.xm")), snurra_playable_by_name(QStringLiteral("a.xm")));

	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 4));
	bytes->arrive(0, bytes->size() / 4);
	snurra_player player;
	QSignalSpy emptied(&player, &snurra_player::emptied);
	QVERIFY(!player.open(snurra_media{ QStringLiteral("nothing.wav"), QString(), nullptr }));
	QVERIFY(player.open(snurra_media{ QStringLiteral("song.wav"), QString(), bytes }));
	QCOMPARE(player.count(), 1);
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(tile);
	qint64 held = -1;
	qint64 last = -2;
	for (int i = 0; i < 60 && held < 0; ++i) {
		QTest::qWait(100);
		const qint64 now = tile->state().position_now();
		if (now > 0 && now == last) held = now;
		last = now;
	}
	QVERIFY2(held > 500000 && held < 1100000, qPrintable(QStringLiteral("held at %1 us").arg(held)));
	player.close_all();
	QCOMPARE(emptied.count(), 1);
	QCOMPARE(player.count(), 0);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::a_player_says_where_each_tile_is_and_that_it_ended() {
	using state = snurra_player::play_state;
	auto bytes = std::make_shared<memory_bytes>(make_wav(48000 * 2));
	bytes->arrive(0, bytes->size() / 4);   /* about half a second */
	snurra_player player;
	QSignalSpy ended(&player, &snurra_player::ended);
	QCOMPARE(player.state_of(0), state::none);
	QCOMPARE(player.position_ms(0), qint64(-1));
	QVERIFY(player.open(snurra_media{ QStringLiteral("song.wav"), QString(), bytes }));
	QCOMPARE(player.state_of(1), state::none);

	/* It plays, then waits where the bytes stop -- asked to play, silent. */
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::waiting, 5000);
	const qint64 held = player.position_ms(0);
	QVERIFY2(held > 250 && held < 600, qPrintable(QStringLiteral("waiting at %1 ms").arg(held)));
	QTRY_COMPARE_WITH_TIMEOUT(player.length_ms(0), qint64(2000), 3000);
	QCOMPARE(ended.count(), 0);

	/* Paused by the person is paused, not waiting. */
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(tile);
	tile->set_playing(false);
	QCOMPARE(player.state_of(0), state::paused);
	tile->set_playing(true);

	/* The rest comes: it plays on, to the end, and says so once. */
	bytes->arrive(0, bytes->size());
	QTRY_COMPARE_WITH_TIMEOUT(player.state_of(0), state::playing, 3000);
	QVERIFY(player.position_ms(0) >= held);
	QVERIFY2(ended.wait(5000), "no ended() at the end");
	QCOMPARE(ended.count(), 1);
	QCOMPARE(ended.first().at(0).toString(), QStringLiteral("song.wav"));
	QCOMPARE(player.state_of(0), state::ended);
	QVERIFY(player.position_ms(0) > 1900);
	QTest::qWait(300);
	QCOMPARE(ended.count(), 1);
	QCOMPARE(player.count(), 1);   /* the tile stays */
}

void embed_test::a_player_says_what_it_cannot_play() {
	auto bytes = std::make_shared<memory_bytes>(QByteArray(100000, 'x'));
	bytes->arrive(0, bytes->size());
	snurra_player player;
	QSignalSpy failed(&player, &snurra_player::failed);
	QVERIFY(player.open(snurra_media{ QStringLiteral("junk.mp3"), QString(), bytes }));
	QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
	/* And the tile says so, where a person looks: across its waveform. */
	snurra_tile *tile = player.findChild<snurra_tile *>();
	QVERIFY(waveform_of(tile)->toolTip().contains(QStringLiteral("cannot play")));
	QCOMPARE(failed.first().at(0).toString(), QStringLiteral("junk.mp3"));
	QVERIFY(!failed.first().at(1).toString().isEmpty());
}

/* Bytes that count calls, and note any made once the host was told none
 * would come. */
class watched_bytes : public memory_bytes {
public:
	using memory_bytes::memory_bytes;
	int64_t read(int64_t offset, uint8_t *out, int64_t n) override {
		if (closed.load()) ++after;
		return memory_bytes::read(offset, out, n);
	}
	void wait(int ms) override {
		if (closed.load()) ++after;
		memory_bytes::wait(ms);
	}
	std::atomic<bool> closed{ false };
	std::atomic<int> after{ 0 };
};

/* Deleted while a reader waits on bytes not here: once the destructor has
 * returned, nothing calls the bytes again (embed.h). */
void embed_test::a_player_deleted_at_once_never_calls_the_bytes_again() {
	auto bytes = std::make_shared<watched_bytes>(make_wav(48000 * 4));
	bytes->arrive(0, bytes->size() / 8);
	/* Another player holds the engine, so its going does not join the
	 * readers for this one. */
	snurra_player other;
	auto held = std::make_shared<memory_bytes>(make_wav(48000));
	held->arrive(0, held->size());
	QVERIFY(other.open(snurra_media{ QStringLiteral("held.wav"), QString(), held }));
	auto player = std::make_unique<snurra_player>();
	QVERIFY(player->open(snurra_media{ QStringLiteral("song.wav"), QString(), bytes }));
	QTest::qWait(800);   /* playing, then waiting where the bytes stop */
	/* The control: a reader waiting on bytes not here does call them. */
	bytes->closed = true;
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	const int waiting = bytes->after.exchange(0);
	bytes->closed = false;
	qInfo("a waiting reader called the bytes %d times in 300 ms", waiting);
	QVERIFY2(waiting > 0, "the reader was not waiting on the bytes: nothing to prove");
	player.reset();
	bytes->closed = true;
	/* No event loop: nothing of snurra's can be swept up meanwhile, so a
	 * reader still alive would be calling. */
	std::this_thread::sleep_for(std::chrono::milliseconds(300));
	QCOMPARE(bytes->after.load(), 0);
	QTest::qWait(200);
	QCOMPARE(bytes->after.load(), 0);
}

int run_embed_tests(int argc, char **argv) {
	embed_test test;
	return QTest::qExec(&test, argc, argv);
}

/*
 * The drum follower under a deck (project.md sec 3g): a track of off-beat
 * hats alone, nothing below 150 Hz; the DRUMS button shows its panel,
 * whose switch turns it on with its knobs' parameters -- following little
 * of the track, four on the floor -- and its bars have kicks on 0 4 8 12,
 * heard in the main output as a low end the track does not have; off, it
 * is gone within a second. A controller's knob learned as drum_density
 * turns that knob and the follower hears it; the knob is kept. With the
 * deck view telling the drum follower nothing, it never composes and the
 * test fails.
 */
/*
 * Where the drum follower's kicks land against the deck's own beats, in
 * what goes out: a deck of 4 kHz clicks on its grid's beats and a kick
 * on each, their onsets within a few milliseconds -- at the deck's own
 * tempo, and 8 % faster with the key locked, read through WSOLA. Two
 * beats are heard as a flam from about 5 ms (the holder, 2026-12-23:
 * "the beat detection isn't perfect").
 */
void embed_test::the_drum_followers_kicks_land_on_the_decks_beats() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum"));
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum")); });
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString path = dir.filePath(QStringLiteral("clicks.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		/* 2 ms of 4 kHz at each beat, 120 BPM, nothing below. */
		file.write(make_wav_of(48000 * 40, [](int i) {
			const int into = i % 24000;
			return into < 96 ? int(26000 * std::sin(2 * M_PI * 4000 * into / 48000.0)) : 0;
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_drum_follower *drums = dj.followers()->follower_as<snurra_drum_follower>("drum");
	QVERIFY(drums);
	snurra_drum_params asked;
	asked.follow = 0;
	asked.ghost = 0;
	asked.fill = 0;
	asked.snare = 0;
	asked.hat = 0;
	asked.clap = 0;
	asked.kick = 0.9f;
	asked.level = 0.5f;
	drums->set_params(asked);
	drums->set_fill_every(0);
	drums->set_by_parts(false);
	drums->set_on(true);
	auto captured = [&captures] {
		QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
		std::vector<float> left;
		if (!file.open(QIODevice::ReadOnly)) return left;
		const QByteArray all = file.readAll();
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		return left;
	};
	/* Each click's onset (over 2 kHz) and the kick's after it (under 200 Hz),
	 * from `from` on: their distances in ms, the kick's later. */
	auto apart = [](const std::vector<float> &x, size_t from, double beat_frames) {
		const double rc_high = 1 / (2 * M_PI * 2000), rc_low = 1 / (2 * M_PI * 200), dt = 1 / 48000.0;
		const float a_high = float(rc_high / (rc_high + dt)), a_low = float(dt / (rc_low + dt));
		std::vector<float> high(x.size()), low(x.size());
		float h = 0, l1 = 0, l2 = 0, last = 0;
		for (size_t i = 0; i < x.size(); ++i) {
			h = a_high * (h + x[i] - last);
			last = x[i];
			l1 += a_low * (x[i] - l1);
			l2 += a_low * (l1 - l2);
			high[i] = std::abs(h);
			low[i] = std::abs(l2);
		}
		std::vector<double> ms;
		const size_t half = size_t(beat_frames / 2);
		for (size_t i = from; i + 2 * size_t(beat_frames) < x.size(); ++i) {
			if (high[i] < 0.2f) continue;
			/* A click: the kick within half a beat either side, its onset
			 * where its envelope (the loudest of the last 10 ms, a 50 Hz
			 * period's half and more) rises fastest over 5 ms -- the tail
			 * of the one before is still there. */
			const size_t a = i - std::min(i, half) + 720, b = i + half;
			double rise_most = 0;
			size_t at = 0;
			auto envelope = [&low](size_t k) {
				float most = 0;
				for (size_t j = k - 480; j <= k; ++j) most = std::max(most, low[j]);
				return most;
			};
			for (size_t k = a; k < b; k += 24) {
				const double rise = envelope(k) - envelope(k - 240);
				if (rise > rise_most) {
					rise_most = rise;
					at = k;
				}
			}
			if (rise_most > 0.02) ms.push_back((double(at) - double(i)) / 48.0);
			i += half;
		}
		return ms;
	};
	for (const float tempo : { 1.0f, 1.08f }) {
		deck->set_key_lock(true);
		deck->set_tempo(tempo);
		deck->set_playing(true);
		QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() >= 2, 16000);
		const size_t from = captured().size();
		QTest::qWait(4000);
		const std::vector<float> heard = captured();
		deck->set_playing(false);
		const std::vector<double> ms = apart(heard, from, 24000 / tempo);
		QStringList said;
		double worst = 0, mean = 0;
		for (double m : ms) {
			said << QString::number(m, 'f', 1);
			worst = std::max(worst, std::abs(m));
			mean += m / double(ms.size());
		}
		qInfo("tempo %.2f: the kicks %.1f ms after the deck's beats on average, at worst %.1f (%s)", double(tempo), mean, worst, qPrintable(said.join(QLatin1Char(' '))));
		QVERIFY2(ms.size() >= 5, qPrintable(said.join(QLatin1Char(' '))));
		QVERIFY2(worst < 5, qPrintable(QStringLiteral("tempo %1: %2").arg(tempo).arg(said.join(QLatin1Char(' ')))));
		QTest::qWait(300);
	}
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

void embed_test::the_drum_follower_plays_under_a_deck_and_its_panel_sets_it() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] {
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("drum"));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	});
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc21"), QStringLiteral("drum_density"), snurra_control_kind::absolute);
		bindings.save();
	}
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString path = dir.filePath(QStringLiteral("hats.wav"));
	{
		/* A bar of hats on the off beats, made by the follower's own voice. */
		std::vector<float> bar(size_t(2 * 96000));
		snurra_drum_voice voice;
		snurra_drum_params sound;
		sound.level = 1;
		for (int s = 0; s < 16; ++s) {
			if (s % 4 == 2) voice.hit(SNURRA_DRUM_HAT, 1);
			voice.render_add(bar.data() + 2 * s * 6000, 6000, 48000, sound);
		}
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, [&bar](int i) { return int(20000 * bar[size_t(2 * (i % 96000))]); }));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	/* Its panel, by the FOLLOWERS button (or the row's "more", where it has
	 * folded there). */
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
	QVERIFY(button);
	QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
	QVERIFY(window && !window->isVisible());
	button->toggle();
	QTRY_VERIFY(window->isVisible());
	snurra_drum_panel *panel = window->findChild<snurra_drum_panel *>();
	QVERIFY(panel);
	for (QLabel *word : panel->findChildren<QLabel *>())
		QVERIFY2(word->width() >= word->fontMetrics().horizontalAdvance(word->text()), qPrintable(QStringLiteral("%1 %2 wide").arg(word->text()).arg(word->width())));
	panel->findChild<QDial *>(QStringLiteral("snurra-drum-follow"))->setValue(0);
	panel->findChild<QDial *>(QStringLiteral("snurra-drum-fill"))->setValue(0);
	panel->findChild<QDial *>(QStringLiteral("snurra-drum-memory"))->setValue(100);
	panel->findChild<QToolButton *>(QStringLiteral("snurra-drum-on"))->click();
	snurra_drum_follower *drums = dj.followers()->follower_as<snurra_drum_follower>("drum");
	QVERIFY(drums && drums->on());
	QCOMPARE(drums->params().follow, 0.0f);
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() >= 3, 16000);
	snurra_drum_bar hits;
	QVERIFY(drums->hits_of(drums->bar_now(), hits));
	std::set<int> kicks;
	for (int s = 0; s < 16; ++s)
		if (hits[size_t(s)].velocity[SNURRA_DRUM_KICK] > 0) kicks.insert(s);
	QVERIFY2(kicks == (std::set<int>{ 0, 4, 8, 12 }), qPrintable(QStringLiteral("%1 kicks").arg(kicks.size())));
	/* The view: what is coming is there before it is heard; a beat pressed
	 * is a bar's first, at once, and the next time the track is played. */
	{
		snurra_follower_view *view = panel->findChild<snurra_follower_view *>();
		QVERIFY(view && view->isVisible());
		double now = 0;
		QTRY_VERIFY_WITH_TIMEOUT(drums->heard_now(now, snurra_clock_us()), 10000);
		const int64_t next = int64_t(std::floor(now / 4)) + 2;
		snurra_follower::row_t kick;
		QTRY_VERIFY_WITH_TIMEOUT((drums->row(2, next, kick), kick.known), 4000);
		QVERIFY(kick.plays[0] > 0);
		QTest::qWait(100);
		const int was = drums->one();
		const double pressed = std::floor(view->beat_at(view->width() / 2.0) / 4) * 4 + 3;   /* a bar's last beat */
		QTest::mouseClick(view, Qt::LeftButton, {}, QPoint(int(std::lround(view->x_of(pressed))), view->height() / 2));
		QCOMPARE(drums->one(), (was + 3) % 4);
		QVERIFY(drums->one_pressed());
		const double kept = snurra_kept_one(path, deck->state().audio_track);
		QVERIFY2(kept >= 0 && std::abs(std::remainder(kept / 0.5 - drums->one(), 4)) < 0.05, qPrintable(QString::number(kept)));
		drums->find_one();
		QVERIFY(!drums->one_pressed() && snurra_kept_one(path, deck->state().audio_track) < 0);
	}
	/* The main output so far, its left channel. */
	auto captured = [&captures] {
		QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
		std::vector<float> left;
		if (!file.open(QIODevice::ReadOnly)) return left;
		const QByteArray all = file.readAll();
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		return left;
	};
	auto low_end = [](const std::vector<float> &x, size_t n) {
		/* The kick's 50 to 150 Hz, at its strongest. */
		double most = 0;
		for (double hz : { 50.0, 60.0, 80.0, 100.0 }) {
			const double c = 2 * std::cos(2 * M_PI * hz / 48000);
			double s1 = 0, s2 = 0;
			for (size_t i = x.size() - n; i < x.size(); ++i) {
				const double v = x[i] + c * s1 - s2;
				s2 = s1;
				s1 = v;
			}
			most = std::max(most, s1 * s1 + s2 * s2 - c * s1 * s2);
		}
		return most;
	};
	QTest::qWait(500);
	const double on_low = low_end(captured(), 48000);
	QVERIFY2(on_low > 1e4, qPrintable(QString::number(on_low)));
	/* A controller's knob, three quarters up: the follower hears it. */
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_midi_event turn;
	turn.port = QStringLiteral("pads");
	turn.kind = snurra_midi_event::cc;
	turn.number = 21;
	turn.value = 95;
	turn.at_us = snurra_clock_us();
	controller->take(turn);
	QTRY_COMPARE(drums->params().density, 0.75f);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("drum/density")).toInt(), 75);
	/* The pads' sound of one's own for the kick is the follower's too, and
	 * none again with none chosen. */
	const QString own = dir.filePath(QStringLiteral("own_kick.wav"));
	{
		QFile file(own);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(4800, [](int i) { return int(10000 * std::sin(2 * M_PI * 1000 * i / 48000.0)); }));
	}
	QCOMPARE(drums->sample(SNURRA_DRUM_KICK), static_cast<const snurra_sample *>(nullptr));
	snurra_drum_sounds::all().choose(snurra_fx::kick, own);
	QTRY_VERIFY_WITH_TIMEOUT(drums->sample(SNURRA_DRUM_KICK) != nullptr, 5000);
	QCOMPARE(drums->sample(SNURRA_DRUM_KICK), snurra_drum_sounds::all().sound(snurra_fx::kick).get());
	snurra_drum_sounds::all().choose(snurra_fx::kick, QString());
	QTRY_COMPARE(drums->sample(SNURRA_DRUM_KICK), static_cast<const snurra_sample *>(nullptr));
	/* Off: the low end gone within a second. */
	drums->set_on(false);
	QTest::qWait(1000);
	const double off_low = low_end(captured(), 12000);
	QVERIFY2(off_low < on_low / 1000, qPrintable(QStringLiteral("%1 against %2").arg(off_low).arg(on_low)));
	deck->set_playing(false);
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* FILL, over a deck of Am F C G with four followers on: the same bar of
 * each has the gesture, the bass led into the next bar's own root, and all
 * of them strike that bar's first sixteenth. A follower off is left off.
 * Then by itself every four bars, and kept. */
void embed_test::a_fill_is_played_by_every_follower_that_is_on() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("followers")); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	const int played[4][3] = { { 69, 72, 76 }, { 72, 77, 81 }, { 72, 76, 79 }, { 74, 79, 83 } };
	const int roots[4] = { 9, 5, 0, 7 };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 48, [&](int i) {
			double v = 0;
			for (int n : played[(i / 96000) % 4]) v += std::sin(2 * M_PI * 440.0 * std::pow(2.0, (n - 69) / 12.0) * i / 48000);
			return int(4000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_follower_rack *rack = dj.followers();
	QVERIFY(!rack->fill());   /* none on: nothing to fill */
	for (const char *word : { "bass", "drum", "chord", "guitar" }) rack->panel(QLatin1String(word))->on_button()->click();
	snurra_bass_follower *bass = rack->follower_as<snurra_bass_follower>("bass");
	snurra_drum_follower *drums = rack->follower_as<snurra_drum_follower>("drum");
	snurra_chord_follower *chords = rack->follower_as<snurra_chord_follower>("chord");
	snurra_guitar_follower *guitar = rack->follower_as<snurra_guitar_follower>("guitar");
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(bass->bar_now() >= 1 && drums->bar_now() >= 1 && chords->bar_now() >= 1 && guitar->bar_now() >= 1, 16000);
	QTest::mousePress(rack->fill_button(), Qt::LeftButton);
	QTest::mouseRelease(rack->fill_button(), Qt::LeftButton);
	QVERIFY(drums->filling() && bass->filling());
	/* Lit at once, and not asked of the bar it ends on, which may be past. */
	QTRY_VERIFY_WITH_TIMEOUT(snurra_shown_active(rack->fill_button()), 1000);
	/* The first gesture is the roll: its last four sixteenths, rising. */
	int64_t bar = -1;
	snurra_drum_bar hits;
	auto rolled = [&] {
		for (int64_t one = drums->bar_now(); one <= drums->bar_now() + 1; ++one)
			if (drums->hits_of(one, hits) && hits[15].velocity[SNURRA_DRUM_SNARE] > 0.99f && hits[13].velocity[SNURRA_DRUM_SNARE] > 0.8f && hits[13].velocity[SNURRA_DRUM_HAT] == 0) {
				bar = one;
				return true;
			}
		return false;
	};
	QTRY_VERIFY_WITH_TIMEOUT(rolled(), 2000);
	const int next = roots[(bar + 1) % 4];
	snurra_bass_bar notes;
	QTRY_VERIFY_WITH_TIMEOUT(bass->notes_of(bar, notes) && notes[15].on && notes[15].pitch % 12 == (next + 11) % 12, 4000);
	QCOMPARE(notes[12].pitch % 12, (next + 7) % 12);
	snurra_chord_bar chord_bar;
	QTRY_VERIFY_WITH_TIMEOUT(chords->chords_of(bar, chord_bar) && chord_bar[14].on && chord_bar[14].velocity > 0.9f, 4000);
	QCOMPARE(chord_bar[14].mask >> roots[bar % 4] & 1, 1);
	/* Landed on by all of them. */
	QTRY_VERIFY_WITH_TIMEOUT(drums->hits_of(bar + 1, hits) && hits[0].velocity[SNURRA_DRUM_KICK] == 1.0f, 4000);
	QTRY_VERIFY_WITH_TIMEOUT(bass->notes_of(bar + 1, notes) && notes[0].on && notes[0].pitch % 12 == next && notes[0].velocity == 1.0f, 4000);
	QTRY_VERIFY_WITH_TIMEOUT(chords->chords_of(bar + 1, chord_bar) && chord_bar[0].on && chord_bar[0].velocity == 1.0f, 4000);
	snurra_guitar_bar strokes;
	QTRY_VERIFY_WITH_TIMEOUT(guitar->strokes_of(bar + 1, strokes) && strokes[0].on && !strokes[0].dead, 4000);
	QTRY_VERIFY_WITH_TIMEOUT(!snurra_shown_active(rack->fill_button()), 8000);   /* over */
	QVERIFY(!rack->panel(QStringLiteral("organ"))->on());

	/* By itself, every four. */
	QComboBox *every = rack->findChild<QComboBox *>(QStringLiteral("snurra-followers-fill-every"));
	every->setCurrentIndex(every->findData(4));
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("followers/fill_every")).toInt(), 4);
	QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() % 4 == 2, 12000);
	const int64_t due = drums->bar_now() + 1;
	auto due_is_filled = [&] {   /* from the pass after it was asked */
		if (!drums->hits_of(due, hits)) return false;
		snurra_drum_bar expected = hits;
		snurra_fill_drums(expected, snurra_fill{ 8, int((due / 4) % SNURRA_FILLS) });
		for (size_t s = 8; s < 16; ++s)
			for (size_t part = 0; part < SNURRA_DRUM_PARTS; ++part)
				if (std::abs(hits[s].velocity[part] - expected[s].velocity[part]) >= 0.01f) return false;
		return true;
	};
	QTRY_VERIFY_WITH_TIMEOUT(due_is_filled(), 2000);
	every->setCurrentIndex(0);
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("followers/fill_every")));
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/* The followers by the track's parts (arrange.h): a track kept as a
 * breakdown to its ninth bar and a drop from there is played on with no
 * kick and one held bass note a half bar until then, rolled out of, landed
 * on and played in full after; PARTS let up, in full all through, and that
 * is kept. And what each part asks, by the rules alone. */
void embed_test::followers_play_by_the_tracks_parts() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	snurra_structure made;
	made.made = SNURRA_TRACK_CLUB;
	auto part = [&made](snurra_section_kind kind, qint64 at_us, float energy) {
		snurra_section one;
		one.kind = kind;
		one.at_us = at_us;
		one.energy = energy;
		made.parts.push_back(one);
	};
	constexpr qint64 BAR = 2000000;
	part(SNURRA_BREAKDOWN, 0, 0.2f);
	part(SNURRA_DROP, 8 * BAR, 1);
	part(SNURRA_VERSE, 16 * BAR, 0.7f);
	part(SNURRA_PART, 18 * BAR, 0.9f);
	part(SNURRA_PART, 30 * BAR, 0.4f);
	const std::vector<int64_t> starts = snurra_part_bars(made, [](qint64 us) { return double(us) / BAR; });
	auto place = [&made, &starts](int bar) { return snurra_place_in_bars(made, starts, bar, 0); };
	QCOMPARE(int(place(0).playing), int(SNURRA_PLAY_THIN));
	QVERIFY(!place(6).leads && place(7).leads && place(7).fill.kind == SNURRA_FILL_ROLL && place(7).fill.from == 8);
	QCOMPARE(int(place(8).playing), int(SNURRA_PLAY_FULL));
	QVERIFY(place(15).leads && place(15).fill.kind == SNURRA_FILL_BREAK && place(15).fill.from == 12);
	QVERIFY(place(16).playing == SNURRA_PLAY_HELD && !place(17).leads);   /* two bars: no part to lead out of */
	QVERIFY(place(20).playing == SNURRA_PLAY_FULL && place(31).playing == SNURRA_PLAY_HELD && !place(60).leads);
	QCOMPARE(int(snurra_place_in_bars(snurra_structure(), {}, 0, 0).playing), int(SNURRA_PLAY_FULL));

	auto clean = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("followers")); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("parts.wav"));
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 48, [](int i) {
			const double in_beat = std::fmod(i, 24000.0) / 48000;
			return int(5000 * std::sin(2 * M_PI * 220 * i / 48000.0) + 14000 * std::sin(2 * M_PI * 55 * in_beat) * std::exp(-in_beat * 12));
		}));
	}
	const snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	snurra_cache_beats(path, -1, grid);
	made.parts.resize(2);
	snurra_cache_structure(path, -1, grid, made);
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	snurra_follower_rack *rack = dj.followers();
	QVERIFY(rack->by_parts() && rack->parts_button()->isChecked());
	for (const char *word : { "bass", "drum" }) rack->panel(QLatin1String(word))->on_button()->click();
	snurra_bass_follower *bass = rack->follower_as<snurra_bass_follower>("bass");
	snurra_drum_follower *drums = rack->follower_as<snurra_drum_follower>("drum");
	drums->set_one_at(0);   /* the bars where the parts are */
	deck->set_playing(true);
	auto kicks = [drums](int64_t bar) {
		snurra_drum_bar hits;
		if (!drums->hits_of(bar, hits)) return -1;
		return int(std::count_if(hits.begin(), hits.end(), [](const snurra_drum_step &one) { return one.velocity[SNURRA_DRUM_KICK] > 0; }));
	};
	QTRY_VERIFY_WITH_TIMEOUT(drums->bar_now() >= 1 && drums->bar_now() < 6, 20000);
	const int64_t early = drums->bar_now() + 1;
	QTRY_VERIFY_WITH_TIMEOUT(kicks(early) == 0, 4000);
	snurra_bass_bar notes;
	auto held = [&] {
		if (!bass->notes_of(early, notes)) return false;
		const int struck = int(std::count_if(notes.begin(), notes.end(), [](const snurra_bass_step &one) { return one.on; }));
		return struck >= 1 && struck <= 2;
	};
	QTRY_VERIFY_WITH_TIMEOUT(held(), 4000);
	deck->seek_by(6 * BAR - qint64(deck->deck()->position_at(snurra_clock_us()) * 1000000 / deck->deck()->rate()));
	snurra_drum_bar hits;
	QTRY_VERIFY_WITH_TIMEOUT(drums->hits_of(7, hits) && hits[15].velocity[SNURRA_DRUM_SNARE] > 0.99f && hits[13].velocity[SNURRA_DRUM_SNARE] > 0.8f, 8000);
	QTRY_VERIFY_WITH_TIMEOUT(drums->hits_of(8, hits) && hits[0].velocity[SNURRA_DRUM_KICK] == 1.0f, 8000);
	QTRY_VERIFY_WITH_TIMEOUT(kicks(9) > 1, 8000);
	/* Let up: in full where it was thin. */
	rack->parts_button()->click();
	QVERIFY(!rack->by_parts() && !drums->by_parts());
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("followers/by_parts")).toBool(), false);
	deck->seek_by(2 * BAR - qint64(deck->deck()->position_at(snurra_clock_us()) * 1000000 / deck->deck()->rate()));
	QTRY_VERIFY_WITH_TIMEOUT(kicks(4) > 1, 8000);
	rack->parts_button()->click();
	QVERIFY(!QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).contains(QStringLiteral("followers/by_parts")));
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/* A deck whose track slows down, from 120 to some 100 beats a minute (its
 * beats kept as found, beat_map.h): a loop, a hot cue and the phase are on
 * the beats where they are, though the grid is a straight one, and so is a
 * deck brought to it by SYNC. In a window the same track keeps its grid. */
void embed_test::a_deck_goes_by_a_moving_beat() {
#ifdef CONFIG_SNURRA_DJ
	snurra_tile::set_finds_hot_cues(false);
	auto finds = qScopeGuard([] { snurra_tile::set_finds_hot_cues(true); });
	QTemporaryDir dir;
	const QString path = dir.filePath(QStringLiteral("slowing.wav")), other = dir.filePath(QStringLiteral("other.wav"));
	for (const QString &one : { path, other }) {
		QFile file(one);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(60 * 48000, [](int i) { return (i / 2400) % 2 ? 9000 : 0; }));
	}
	const snurra_beat_grid grid{ 24000, 0, 10, 48000 };
	snurra_cache_beats(path, -1, grid);
	snurra_cache_beats(other, -1, grid);
	snurra_beat_map map;
	for (double at = 0.1, period = 0.5; at < 60; at += period, period += 0.001) map.at.push_back(at);
	snurra_cache_beat_map(path, -1, grid, map);
	auto near = [&map](double seconds) { return map.time_of(std::round(map.beat_of(seconds))); };
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	for (int deck = 0; deck < 2; ++deck) {
		snurra_media media;
		media.path = deck ? other : path;
		QVERIFY(dj.load(deck, media));
	}
	snurra_tile *tile = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	snurra_tile *steady = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-b"))->findChild<snurra_tile *>();
	QTRY_VERIFY_WITH_TIMEOUT(tile->deck()->length() > 0 && tile->beats().valid() && steady->beats().valid(), 10000);
	tile->seek_by(40000000);
	QTRY_VERIFY_WITH_TIMEOUT(std::abs(tile->beats_here().bpm() - 60 / (map.time_of(map.beat_of(40) + 1) - 40)) < 0.5, 10000);
	QCOMPARE(tile->beats().bpm(), 120.0);
	const double rate = tile->deck()->rate();
	tile->set_loop_size(2);
	tile->set_loop(true);
	const double from = double(tile->loop_from()) / rate, to = double(tile->loop_to()) / rate;
	QVERIFY2(std::abs(from - near(from)) < 0.004 && std::abs(to - near(to)) < 0.004, qPrintable(QStringLiteral("%1 %2").arg(from - near(from)).arg(to - near(to))));
	QCOMPARE(std::round(map.beat_of(to) - map.beat_of(from)), 4.0);
	tile->set_loop(false);
	tile->seek_by(3170000);
	tile->move_hot_cue(0);
	const double cue = double(tile->hot_cue_us(0)) / 1e6;
	QVERIFY2(std::abs(cue - near(cue)) < 0.004 && std::abs(cue - 43.17) < 0.35, qPrintable(QString::number(cue)));
	/* Another deck matched to it: as fast as it is there. */
	steady->match_beat_of(tile);
	QVERIFY2(std::abs(steady->beats().bpm() * double(steady->tempo()) - tile->beats_here().bpm()) < 0.5, qPrintable(QString::number(double(steady->tempo()))));
	/* And that one, steady, goes by its grid to the frame. */
	QVERIFY(steady->beats_here().first == steady->beats().first && steady->beats_here().period == steady->beats().period);
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

/* The words over the decks, on a desktop and a phone, with no window of
 * their own asked for (the holder, 2026-12-17: "i still haven't seen any
 * lyrics"): from a file beside the tune, each word lit as it comes; from
 * the tune's own tags; and no room taken by a tune with none. */
void embed_test::the_line_sung_is_shown_over_the_decks() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_LYRICS)
	QTemporaryDir dir;
	for (const char *name : { "sung.wav", "silent.wav" }) write_wav(dir.filePath(QLatin1String(name)), std::vector<int>(48000 * 12, 3000));
	{
		QFile lrc(dir.filePath(QStringLiteral("sung.lrc")));
		QVERIFY(lrc.open(QIODevice::WriteOnly));
		lrc.write("[00:00.50]<00:00.50>one <00:01.00>two <00:01.50>three\n[00:03.00]and the next of them\n[00:06.00]\n");
	}
	const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
	if (!ffmpeg.isEmpty())
		QCOMPARE(QProcess::execute(ffmpeg, { "-v", "error", "-i", dir.filePath("silent.wav"), "-metadata", "lyrics=[00:00.00]carried inside\n[00:05.00]", dir.filePath("tagged.flac") }), 0);
	snurra_dj dj;
	dj.resize(1200, 800);
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_lyric_strip *strip = dj.findChild<snurra_lyric_strip *>();
	QVERIFY(strip);
	QTest::qWait(150);
	QVERIFY(strip->isHidden());
	auto put = [&dj, &dir](const char *name) {
		snurra_media media;
		media.path = dir.filePath(QLatin1String(name));
		return dj.load(0, media);
	};
	QVERIFY(put("sung.wav"));
	dj.set_crossfader(-1);
	QTRY_VERIFY(strip->isVisible() && strip->height() >= strip->fontMetrics().height());
	QCOMPARE(strip->next(), QStringLiteral("one two three"));   /* cued: what comes first */
	QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
	dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(strip->line() == QLatin1String("one two three") && strip->lit() == 1, 4000);
	QCOMPARE(strip->next(), QStringLiteral("and the next of them"));
	const QImage first = strip->grab().toImage();
	QTRY_COMPARE_WITH_TIMEOUT(strip->lit(), 3, 4000);
	QVERIFY(strip->grab().toImage() != first);
	QTRY_COMPARE_WITH_TIMEOUT(strip->line(), QStringLiteral("and the next of them"), 4000);
	if (!ffmpeg.isEmpty()) {
		QVERIFY(put("tagged.flac"));
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()->set_playing(true);
		QTRY_COMPARE_WITH_TIMEOUT(strip->line(), QStringLiteral("carried inside"), 4000);
	}
	if (!ffmpeg.isEmpty()) {
		/* Words without times, as most tags have them: about where they
		 * are, marked as a guess, never as the line sung; all of them by a
		 * click. */
		QCOMPARE(QProcess::execute(ffmpeg, { "-v", "error", "-i", dir.filePath("silent.wav"), "-metadata", "lyrics=[Verse]\nrow one\n\nrow two\nrow three\nrow four", dir.filePath("plain.flac") }), 0);
		QVERIFY(put("plain.flac"));
		QTRY_COMPARE(strip->next(), QStringLiteral("~ row one"));
		QVERIFY(strip->isVisible() && strip->line().isEmpty());
		QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
		dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>()->hold_at(int64_t(11) * 48000);
		QTRY_COMPARE(strip->next(), QStringLiteral("~ row four"));
		QVERIFY(strip->line().isEmpty());
		QTest::mouseClick(strip, Qt::LeftButton);
		QPointer<QDialog> sheet = dj.findChild<QDialog *>(QStringLiteral("snurra-words"));
		QVERIFY(sheet && sheet->isVisible() && !sheet->isModal());
		QCOMPARE(sheet->findChild<QPlainTextEdit *>()->toPlainText(), QStringLiteral("row one\nrow two\nrow three\nrow four"));
		sheet->close();
		QTRY_VERIFY(!sheet);
	}
	/* Being made: said; then none, no room. */
	QVERIFY(put("silent.wav"));
	QTRY_VERIFY(strip->isHidden());
	strip->set_making(dir.filePath(QStringLiteral("silent.wav")), QStringLiteral("Making the lyrics: 40 %"));
	QTRY_VERIFY(strip->isVisible() && strip->next().contains("40 %"));
	strip->set_making(dir.filePath(QStringLiteral("silent.wav")), QString());
	QTRY_VERIFY(strip->isHidden());
	/* And in a plain player's window, the everyday one. */
	{
		snurra_node node;
		QVERIFY(node.listen());
		node.show();
		node.play_file(dir.filePath(QStringLiteral("sung.wav")));
		snurra_lyric_strip *own = node.findChild<snurra_lyric_strip *>();
		QVERIFY(own);
		QTRY_VERIFY_WITH_TIMEOUT(own->isVisible() && own->line() == QLatin1String("one two three"), 5000);
	}
	/* On a phone too. */
	dj.set_layout_by_screen(true);
	dj.resize(412, 683);
	QVERIFY(put("sung.wav"));
	QTRY_VERIFY(dj.layout_name() == QLatin1String("phone") && strip->isVisible() && strip->height() > 0);
	QVERIFY(dj.rect().contains(QRect(strip->mapTo(&dj, QPoint(0, 0)), strip->size())));
#else
	QSKIP("built without the decks view or the lyrics");
#endif
}

/* A button is lit while something it opens is going, though what it opens
 * is out of sight, and goes out with it (snurra_show_active): a phone's
 * sections and the desktop's row. */
void embed_test::a_button_is_lit_while_something_in_it_goes() {
#if defined(CONFIG_SNURRA_DJ) && defined(CONFIG_SNURRA_FOLLOWERS)
	QTemporaryDir dir;
	write_wav(dir.filePath(QStringLiteral("tune.wav")), std::vector<int>(48000 * 20, 3000));
	snurra_dj dj;
	snurra_library *browser = phone_browser(dj, dir.path(), QSize(412, 683));
	QVERIFY(browser);
	snurra_media media;
	media.path = dir.filePath(QStringLiteral("tune.wav"));
	QVERIFY(dj.load(0, media));
	auto section = [&dj](const char *name) -> QToolButton * {
		for (QToolButton *one : dj.findChild<QWidget *>(QStringLiteral("snurra-slot-sections"))->findChildren<QToolButton *>())
			if (one->text() == QLatin1String(name)) return one;
		return nullptr;
	};
	QTest::qWait(400);
	for (const char *name : { "music", "cues", "EQ", "FX", "drums", "pad", "followers", "master" })
		QVERIFY2(section(name) && !snurra_shown_active(section(name)), name);
	QWidget *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"));
	snurra_tile *tile = deck->findChild<snurra_tile *>();
	QAbstractButton *effect = nullptr, *loop = nullptr;
	for (QAbstractButton *one : deck->findChildren<QAbstractButton *>()) {
		if (one->accessibleName() == QLatin1String("Effect on")) effect = one;
		if (one->accessibleName() == QLatin1String("Drum loop")) loop = one;
	}
	QVERIFY(effect && loop);
	const struct {
		const char *name;
		std::function<void(bool)> set;
	} each[] = {
		{ "FX", [&](bool) { effect->click(); } },
		{ "drums", [&](bool) { loop->click(); } },
		{ "EQ", [&](bool on) { tile->set_eq(on ? SNURRA_EQ_KILL : 0, 0, 0); } },
		{ "cues", [&](bool on) { tile->set_slip(on); } },
		{ "followers", [&](bool) { dj.followers()->panel(QStringLiteral("bass"))->on_button()->click(); } },
	};
	for (const auto &one : each) {
		one.set(true);
		QTRY_VERIFY2_WITH_TIMEOUT(snurra_shown_active(section(one.name)), one.name, 2000);
		const QImage lit = section(one.name)->grab().toImage();
		for (const auto &other : each)
			if (&other != &one) QVERIFY2(!snurra_shown_active(section(other.name)), other.name);
		one.set(false);
		QTRY_VERIFY2_WITH_TIMEOUT(!snurra_shown_active(section(one.name)), one.name, 2000);
		QVERIFY2(section(one.name)->grab().toImage() != lit, one.name);
	}
	/* The desktop's row, its followers' button. */
	dj.set_layout_by_screen(false);
	QVERIFY(dj.set_layout(QStringLiteral("snurra")));
	QToolButton *followers = dj.findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
	QVERIFY(followers && !snurra_shown_active(followers));
	dj.followers()->panel(QStringLiteral("bass"))->on_button()->click();
	QTRY_VERIFY_WITH_TIMEOUT(snurra_shown_active(followers) && !followers->isChecked(), 2000);
	dj.followers()->panel(QStringLiteral("bass"))->on_button()->click();
#else
	QSKIP("built without the decks view or the followers");
#endif
}

/*
 * The chord follower under a deck (project.md sec 3g): a track of Am, F,
 * C and G, a bar each, its notes all A4 or above; the CHORDS button
 * shows its panel, whose switch turns it on with its knobs' parameters,
 * its lowest note set to C3 -- and each bar it composes is that bar's
 * triad, heard in the main output between 120 and 330 Hz, where the
 * track has nothing; off, gone within a second (a release turned short). A
 * controller's knob learned as chord_colour turns the knob, and the
 * follower hears it and keeps it. With the deck view telling the chord
 * follower nothing, it never composes and the test fails.
 */
void embed_test::the_chord_follower_plays_a_decks_chords_and_its_panel_sets_it() {
#ifdef CONFIG_SNURRA_DJ
#ifdef CONFIG_SNURRA_FOLLOWERS
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("chord"));
	QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	auto clean = qScopeGuard([] {
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("chord"));
		QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("controllers"));
	});
	{
		snurra_bindings bindings;
		bindings.bind(QStringLiteral("pads/ch1/cc22"), QStringLiteral("chord_colour"), snurra_control_kind::absolute);
		bindings.save();
	}
	QTemporaryDir dir, captures;
	qputenv("SNURRA_OUTPUT", "capture:" + captures.path().toLocal8Bit());
	auto quiet = qScopeGuard([] { qputenv("SNURRA_OUTPUT", "null"); });
	const QString path = dir.filePath(QStringLiteral("chords.wav"));
	/* Am, F, C, G, between A4 and B5, where the harmony is heard. */
	const int roots[4] = { 69, 77, 72, 79 };
	const bool minor[4] = { true, false, false, false };
	const int played[4][3] = { { 69, 72, 76 }, { 72, 77, 81 }, { 72, 76, 79 }, { 74, 79, 83 } };
	{
		QFile file(path);
		QVERIFY(file.open(QIODevice::WriteOnly));
		file.write(make_wav_of(48000 * 32, [&](int i) {
			const int c = (i / 96000) % 4;
			double v = 0;
			for (int n : played[c]) v += std::sin(2 * M_PI * 440.0 * std::pow(2.0, (n - 69) / 12.0) * i / 48000);
			return int(4000 * v);
		}));
	}
	snurra_cache_beats(path, -1, snurra_beat_grid{ 24000, 0, 10, 48000 });
	snurra_dj dj;
	dj.show();
	QVERIFY(QTest::qWaitForWindowExposed(&dj));
	snurra_media media;
	media.path = path;
	QVERIFY(dj.load(0, media));
	snurra_tile *deck = dj.findChild<QWidget *>(QStringLiteral("snurra-deck-a"))->findChild<snurra_tile *>();
	QVERIFY(deck);
	QTRY_VERIFY_WITH_TIMEOUT(deck->deck()->length() > 0 && deck->beats().valid(), 10000);
	QToolButton *button = dj.findChild<QToolButton *>(QStringLiteral("snurra-followers-toggle"));
	QVERIFY(button);
	QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
	QVERIFY(window && !window->isVisible());
	button->toggle();
	QTRY_VERIFY(window->isVisible());
	snurra_chord_panel *panel = window->findChild<snurra_chord_panel *>();
	QVERIFY(panel);
	for (QLabel *word : panel->findChildren<QLabel *>())
		QVERIFY2(word->width() >= word->fontMetrics().horizontalAdvance(word->text()), qPrintable(QStringLiteral("%1 %2 wide").arg(word->text()).arg(word->width())));
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-lowest"))->setValue(48);
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-colour"))->setValue(0);
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-follow"))->setValue(100);
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-release"))->setValue(0);
	panel->findChild<QDial *>(QStringLiteral("snurra-chord-attack"))->setValue(0);
	panel->findChild<QToolButton *>(QStringLiteral("snurra-chord-on"))->click();
	snurra_chord_follower *chords = dj.followers()->follower_as<snurra_chord_follower>("chord");
	QVERIFY(chords && chords->on());
	QCOMPARE(chords->params().lowest, 48);
	deck->set_playing(true);
	QTRY_VERIFY_WITH_TIMEOUT(chords->bar_now() >= 2, 16000);
	for (int64_t bar = chords->bar_now(); bar <= chords->bar_now() + 1; ++bar) {
		snurra_chord_bar got;
		QTRY_VERIFY_WITH_TIMEOUT(chords->chords_of(bar, got), 4000);
		const int c = int(bar % 4);
		const uint16_t triad = uint16_t(1u << (roots[c] % 12) | 1u << ((roots[c] + (minor[c] ? 3 : 4)) % 12) | 1u << ((roots[c] + 7) % 12));
		int sounding = 0;
		for (const snurra_chord_step &step : got) {
			if (!step.on) continue;
			++sounding;
			QCOMPARE(step.mask, triad);
			for (int n : step.notes()) QVERIFY2(n >= 43 && n < 72, qPrintable(QString::number(n)));
		}
		QVERIFY(sounding > 0);
	}
	/* And the guitar with it, in the same rack: "disco scratch"
	 * sets it, and its ringing strokes are the bar's chord. */
	{
		auto forget = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("guitar")); });
		QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
		QTRY_VERIFY(window && window->isVisible());
		snurra_guitar_panel *panel = window->findChild<snurra_guitar_panel *>();
		QVERIFY(panel);
		QToolButton *style = panel->findChild<QToolButton *>(QStringLiteral("snurra-guitar-style"));
		QVERIFY(style && style->menu() && !style->menu()->actions().isEmpty());
		style->menu()->actions().first()->trigger();
		panel->findChild<QToolButton *>(QStringLiteral("snurra-guitar-on"))->click();
		snurra_guitar_follower *guitar = dj.followers()->follower_as<snurra_guitar_follower>("guitar");
		QVERIFY(guitar && guitar->on());
		QCOMPARE(guitar->params().density, 1.0f);
		QTRY_VERIFY_WITH_TIMEOUT(guitar->bar_now() >= chords->bar_now() && guitar->bar_now() >= 2, 8000);
		const int64_t bar = guitar->bar_now() + 1;
		snurra_guitar_bar got;
		QTRY_VERIFY_WITH_TIMEOUT(guitar->strokes_of(bar, got), 4000);
		const int c = int(bar % 4);
		const uint16_t triad = uint16_t(1u << (roots[c] % 12) | 1u << ((roots[c] + (minor[c] ? 3 : 4)) % 12) | 1u << ((roots[c] + 7) % 12));
		int strokes = 0;
		for (const snurra_guitar_step &step : got) {
			if (!step.on) continue;
			++strokes;
			QCOMPARE(uint16_t(step.mask & triad), triad);
		}
		QCOMPARE(strokes, 16);
		guitar->set_on(false);
	}
	/* And the organ, a style choosing the house organ. */
	{
		auto forget = qScopeGuard([] { QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).remove(QStringLiteral("organ")); });
		QWidget *window = dj.findChild<QWidget *>(QStringLiteral("snurra-followers-window"));
		QTRY_VERIFY(window && window->isVisible());
		snurra_organ_panel *panel = window->findChild<snurra_organ_panel *>();
		QVERIFY(panel);
		QAction *house = nullptr;
		for (QAction *one : panel->findChild<QToolButton *>(QStringLiteral("snurra-organ-style"))->menu()->actions())
			if (one->text() == QLatin1String("house stabs")) house = one;
		QVERIFY(house);
		house->trigger();
		panel->findChild<QToolButton *>(QStringLiteral("snurra-organ-on"))->click();
		snurra_organ_follower *organ = dj.followers()->follower_as<snurra_organ_follower>("organ");
		QVERIFY(organ && organ->on());
		QCOMPARE(organ->params().organ, int(SNURRA_ORGAN_HOUSE));
		QCOMPARE(organ->params().chords.push, -1.0f);
		organ->set_on(false);
	}
	auto captured = [&captures] {
		QFile file(QDir(captures.path()).filePath(QStringLiteral("%1.capture").arg(QCoreApplication::applicationPid())));
		std::vector<float> left;
		if (!file.open(QIODevice::ReadOnly)) return left;
		const QByteArray all = file.readAll();
		for (qsizetype at = 0; at + 12 <= all.size();) {
			int32_t frames = 0;
			std::memcpy(&frames, all.constData() + at + 8, 4);
			const qsizetype size = 12 + qsizetype(frames) * 8;
			if (at + size > all.size()) break;
			const float *samples = reinterpret_cast<const float *>(all.constData() + at + 12);
			for (int i = 0; i < frames; ++i) left.push_back(samples[2 * i]);
			at += size;
		}
		return left;
	};
	auto pad_band = [](const std::vector<float> &x, size_t n) {
		/* 120 to 330 Hz, by semitones: the follower's, not the track's. */
		double sum = 0;
		if (x.size() < n) return sum;
		for (int note = 47; note <= 64; ++note) {
			const double c = 2 * std::cos(2 * M_PI * 440.0 * std::pow(2.0, (note - 69) / 12.0) / 48000);
			double s1 = 0, s2 = 0;
			for (size_t i = x.size() - n; i < x.size(); ++i) {
				const double v = x[i] + c * s1 - s2;
				s2 = s1;
				s1 = v;
			}
			sum += s1 * s1 + s2 * s2 - c * s1 * s2;
		}
		return sum;
	};
	QTest::qWait(500);
	const double on_band = pad_band(captured(), 24000);
	QVERIFY2(on_band > 1e4, qPrintable(QString::number(on_band)));
	/* A controller's knob, three quarters up: the follower hears it. */
	QVERIFY(dj.take_controllers());
	snurra_controller *controller = dj.findChild<snurra_controller *>();
	QVERIFY(controller);
	snurra_midi_event turn;
	turn.port = QStringLiteral("pads");
	turn.kind = snurra_midi_event::cc;
	turn.number = 22;
	turn.value = 95;
	turn.at_us = snurra_clock_us();
	controller->take(turn);
	QTRY_COMPARE(chords->params().colour, 0.75f);
	QCOMPARE(QSettings(QStringLiteral("snurra"), QStringLiteral("snurra")).value(QStringLiteral("chord/colour")).toInt(), 75);
	/* Off: gone within a second. */
	chords->set_on(false);
	QTest::qWait(1000);
	const double off_band = pad_band(captured(), 12000);
	QVERIFY2(off_band < on_band / 1000, qPrintable(QStringLiteral("%1 against %2").arg(off_band).arg(on_band)));
	deck->set_playing(false);
#else
	QSKIP("built without the followers (CONFIG_SNURRA_FOLLOWERS)");
#endif
#else
	QSKIP("built without the decks view (CONFIG_SNURRA_DJ)");
#endif
}

#include "embed_test.moc"
