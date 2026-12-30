# Test map

One row for every requirement and acceptance criterion of the specification: what shows it in phase 1, the item of
[RUBRIC.md](RUBRIC.md) that judges it, and what phase 2 adds on a real Recorder ([VALIDATE.md](VALIDATE.md), chapters 3 and 4).

A name in `code` is a test or a function in `tests/`; in `[brackets]`, a scene in `tests/scenes/`; "check" is a command
`tools/validate.py <name>`. `tools/rules.py` fails if a name in this table no longer exists. **Everything in the second
column runs on the computer. It proves the logic, not the device.**

| Id | Phase 1 | Rubric | Phase 2 |
|---|---|---|---|
| REQ-OFF-1 | `[AC-OFF-1]`, `[AC-BOOT-2]` | R-OFF-1 | - |
| REQ-OFF-2 | `[AC-OFF-1]`, `[AC-BOOT-2]` | R-OFF-1 | - |
| REQ-OFF-3 | `[AC-OFF-1]`, `[AC-BOOT-2]` | R-OFF-1 | - |
| REQ-OFF-4 | `[AC-OFF-2-radio]` | R-OFF-2 | - |
| REQ-OFF-5 | `[AC-OFF-3]` | R-ONL-4, R-OFF-3 | - |
| REQ-OFF-6 | `REQ_TIM_2_network_time_once_a_day`, `S7_04_clock_that_lost_power_is_unset` | R-TIM-1 | - |
| REQ-SET-1 | `AC_SET_6_every_setting`, `AC_LOC_2_unpaired_phones` | R-SET-1 | - |
| REQ-SET-2 | `X_BLE_3_nearby_list_is_short_and_strongest_first`, `AC_CON_2_setup_over_bluetooth` | R-SET-1 | - |
| REQ-SET-3 | `AC_SET_3_names_and_passwords`, `AC_SET_3_AC_SET_4_networks_over_http` | R-SET-3 | - |
| REQ-SET-4 | `REQ_SET_4_empty_password_keeps_the_old_one` | R-SET-4 | - |
| REQ-SET-5 | `AC_SET_4_sixth_network` | R-SET-4 | - |
| REQ-SET-6 | `AC_SET_9_the_key_stays_secret`, `X_WRITE_every_change` | R-WRITE | - |
| REQ-CAP-1 | `AC_REC_5_recording_stops_by_itself_after_60_minutes`, `[recording-hands-free--switch]` | R-REC-5 | - |
| REQ-CAP-2 | `AC_REC_5_recording_stops_by_itself_after_60_minutes`, `[AC-REC-5]` | R-REC-5 | - |
| REQ-CAP-3 | check `busy`, `SC_2_recording_is_sample_exact_while_the_card_pauses`, `LIB_reading_goes_on_while_recording` | S3-06, R-REC-1, G4-02 | - |
| REQ-CAP-4 | `AC_REC_4_short_or_silent_recordings_leave_nothing` | R-REC-4 | - |
| REQ-DEL-1 | `[undo--select]`, `[undo--switch]`, `device_record_and_undo` | R-UI-7 | - |
| REQ-DEL-2 | `[T-delete-all-online]`, `ONL_parts_of_a_deleted_note_are_erased` | R-DEL-2 | - |
| REQ-DEL-3 | `[undo--select]`, `[undo--switch]`, `device_record_and_undo` | R-UI-7 | - |
| REQ-DEL-4 | `REQ_DEL_4_a_note_that_cannot_be_removed_stays_whole` | R-DEL-2 | - |
| REQ-BTN-1 | `[AC-UI-6]` | R-UI-6 | - |
| REQ-BTN-2 | `[AC-UI-6]` | R-UI-6 | - |
| REQ-BTN-3 | `S7_06_sleep_only_after_the_wake_button_is_up_for_50_ms` | R-UI-6 | - |
| REQ-BTN-4 | `[AC-UI-4]` | R-UI-4 | - |
| REQ-BTN-5 | `REQ_BTN_5_one_press_acts_once_when_the_rule_changes`, `REQ_BTN_5_the_second_tap_after_an_end_is_absorbed` | R-UI-3 | - |
| REQ-BTN-6 | check `budget`, `newer_press_sound_replaces_one_still_waiting` | R-BTN-6 | - |
| REQ-BTN-7 | check `busy`, `[AC-ONL-4]` | S3-06 | - |
| REQ-BTN-8 | `[AC-CON-6]`, `REQ_CON_2_and_7_events_in_the_middle_of_a_join` | R-BTN-8 | - |
| REQ-BTN-9 | `[recording-hands-free--select]`, `reset_ignores_a_button_until_it_is_released` | R-BTN-9 | - |
| REQ-BTN-10 | `[AC-PWR-4]` | R-BTN-10 | - |
| REQ-UI-1 | scenes `scr15-…` | R-MSG-1 | - |
| REQ-UI-2 | `[scr15-deleted]`, `[scr15-deleting]`, `[AC-UI-7]` | R-MSG-2 | - |
| REQ-UI-3 | `[scr15-problem-after-10-s]`, `[home-record-new-problem--select]`, `[home-record-old-problem--select]` | R-MSG-2 | - |
| REQ-UI-4 | `[AC-OFF-1]`, `[scr15-setup-needed]` | R-MSG-1 | - |
| REQ-VIS-1 | design review of `capture`; check `compare` within 1 pixel | S4-07 | - |
| REQ-VIS-2 | `REQ_VIS_2_light_text_keeps_similar_characters_apart` | S4-07 | - |
| REQ-VIS-3 | design review of `capture`; check `compare` within 1 pixel | S4-07 | - |
| REQ-VIS-4 | design review of `capture`; check `compare` within 1 pixel | S4-07 | - |
| REQ-SND-1 | `REQ_SND_1_chime_is_over_before_capture_and_nothing_sounds_during_it`, `REQ_SND_1_recording_right_after_the_radio_stays_silent` | R-REC-2 | - |
| REQ-SND-2 | `AC_UI_2_press_and_hold_limits`, check `budget` | R-BTN-6 | - |
| REQ-SND-3 | `REQ_SND_3_nothing_sounds_while_recording` | R-SND-3 | - |
| REQ-SND-4 | `REQ_SND_4_every_sound_follows_the_volume`, `REQ_SND_4_speaker_follows_volume_theme_and_switches`, `REQ_SND_4_computer_sounds_soon_after_it_is_steady` | R-SND-3 | - |
| REQ-SND-5 | `REQ_SND_5_sound_is_whole_after_a_quiet_spell` | R-SND-2 | - |
| REQ-SND-6 | `cues_are_the_same_in_blocks_of_any_size_and_end_in_silence`; made by formulas in `core/sound` | R-SND-1 | - |
| REQ-EPD-1 | check `budget` | R-UI-10 | - |
| REQ-EPD-2 | `REQ_EPD_3_a_large_change_refreshes_fully_after_8_and_any_after_40`, `[AC-UI-10]` | R-UI-10 | - |
| REQ-EPD-3 | `REQ_EPD_3_a_large_change_refreshes_fully_after_8_and_any_after_40` | R-UI-10 | - |
| REQ-EPD-4 | `REQ_EPD_3_a_large_change_refreshes_fully_after_8_and_any_after_40`, `device_sleeps_and_wakes` | S4-11 | - |
| REQ-EPD-5 | check `busy`, `[AC-UI-4]` | S3-06, R-REC-1 | - |
| REQ-EPD-6 | `R_PWR_9_panel_always_busy_costs_one_bounded_wait`, `[AC-PWR-9]` | R-PWR-9, S7-06 | - |
| REQ-VIS-5 | `AC_UI_12_every_settings_page_in_every_setup`, `AC_UI_12_storage_legend_in_every_setup` | S4-04 | - |
| REQ-REC-1 | `REQ_REC_1_wav_header_is_16_bit_mono_16_kHz` | R-REC-1 | - |
| REQ-REC-2 | `REQ_REC_2_recording_is_refused_without_room_card_or_battery` | R-REC-7 | - |
| REQ-REC-3 | `SC_2_recording_is_sample_exact_while_the_card_pauses` | R-REC-8 | - |
| REQ-REC-4 | `REQ_REC_4_nearly_full_card_ends_the_recording_normally` | R-REC-7 | - |
| REQ-REC-5 | `REQ_REC_5_needs_80_ms_of_sound_in_total`, `REQ_REC_5_level_limit_is_about_minus_54_dBFS`, `REQ_REC_5_level_limit_to_half_a_decibel` | R-REC-4 | - |
| REQ-REC-6 | `AC_REC_12_no_number_is_used_twice` | R-REC-12 | - |
| REQ-REC-7 | `AC_REC_12_no_number_is_used_twice` | R-REC-12 | - |
| REQ-REC-8 | `REQ_STO_3_a_damaged_part_never_hides_the_note`, check `faults` | R-REC-13 | - |
| REQ-REC-9 | `REQ_REC_9_a_copy_is_made_and_listed_and_only_once`, `REQ_REC_9_a_long_copy_is_written_in_pieces` | R-REC-14 | - |
| REQ-REC-10 | `AC_REC_10_an_error_in_the_middle_keeps_what_was_recorded`, `AC_REC_10_card_errors_keep_the_readable_part_and_end_at_once` | R-REC-10 | - |
| REQ-REC-11 | `REQ_REC_11_safe_level_is_one_named_value`, `REQ_REC_11_low_battery_ends_the_recording_and_saves_it` | R-REC-11 | - |
| REQ-MOM-1 | `AC_REC_6_moments_need_250_ms_between_them` | R-REC-6 | - |
| REQ-MOM-2 | `REQ_MOM_2_moments_are_a_nicety` | R-MOM-2 | - |
| REQ-STO-1 | `AC_STO_1_a_lost_list_comes_back_from_the_recordings` | R-STO-1 | - |
| REQ-STO-2 | `REQ_STO_2_power_cuts_everywhere_and_twice_for_short_scenarios` | R-REC-9, S5-04 | - |
| REQ-STO-3 | `REQ_STO_3_a_damaged_part_never_hides_the_note`, `REQ_STO_3_a_note_copied_in_with_a_far_number_does_not_block_recording` | R-STO-1 | - |
| REQ-STO-4 | by design; the contract clients see no path of the card | R-STO-7 | - |
| REQ-TIM-1 | `X_ID_one_spelling_of_time`, `AC_APP_15_deleting_the_only_note`, `S4_09_ages_at_their_borders` | R-TIM-1 | - |
| REQ-TIM-2 | `REQ_TIM_2_network_time_once_a_day` | R-TIM-1 | - |
| REQ-TIM-3 | `X_ID_one_spelling_of_time`, `AC_APP_15_deleting_the_only_note`, `S4_09_ages_at_their_borders` | R-TIM-1 | - |
| REQ-TIM-4 | `AC_SET_8_clock_change_at_the_right_minute` | R-TIM-1 | - |
| REQ-PLY-1 | `REQ_PLY_1_whole_wav_is_accepted_and_extra_chunks_are_skipped`, `REQ_PLY_1_damaged_wav_is_refused`, `REQ_PLY_1_note_plays_whole_scaled_only_by_volume` | R-STO-4, R-PLY-1 | - |
| REQ-ONL-1 | `AC_ONL_5_long_note_in_parts_nothing_missing_or_doubled` | R-ONL-5 | - |
| REQ-ONL-2 | `REQ_ONL_2_cuts_at_180_s_or_within_15_s_of_it` | R-ONL-5 | - |
| REQ-ONL-3 | `AC_ONL_6_cut_in_each_part_pays_no_part_twice` | R-ONL-6 | - |
| REQ-ONL-4 | `the_note_menu_has_no_manual_transcribe_or_empty_details_row` | R-ONL-7 | - |
| REQ-ONL-5 | `AC_ONL_7_manual_retry_goes_first_and_is_not_repeated` | R-ONL-7 | - |
| REQ-ONL-6 | `AC_ONL_1_success_stores_transcript_before_insights` | R-ONL-8 | - |
| REQ-ONL-7 | `AC_ONL_9_model_gone_is_permanent`; names only in `core/online/models.h` | R-ONL-9 | - |
| REQ-NET-1 | `REQ_NET_1_joins_once_at_each_wake_without_a_key` | R-NET | - |
| REQ-NET-2 | `REQ_NET_2_last_used_then_strongest` | R-NET | - |
| REQ-NET-3 | `REQ_NET_1_joins_once_at_each_wake_without_a_key` | R-NET | - |
| REQ-NET-4 | `REQ_NET_4_five_minutes_after_a_failure_and_at_once_after_a_wake` | R-NET | - |
| REQ-NET-5 | `REQ_NET_5_no_network_or_low_battery_keeps_the_radio_off` | R-NET | - |
| REQ-PWR-1 | `[AC-PWR-1-60s]`, `REQ_PWR_2_connect_stays_for_5_minutes` | R-PWR-1 | - |
| REQ-PWR-2 | `REQ_PWR_2_a_computer_keeps_it_awake_for_10_minutes`, `REQ_PWR_2_connect_stays_for_5_minutes` | R-PWR-2 | - |
| REQ-PWR-3 | `REQ_PWR_3_a_stalled_reply_is_dropped`, `REQ_PWR_3_http_request_has_10_s_to_arrive`, `REQ_PWR_3_http_reader_may_stall_for_15_s` | R-PWR-2 | - |
| REQ-PWR-4 | `[AC-PRV-6]`, scenes `scr16-…` | S4-11 | - |
| REQ-PWR-5 | `[AC-PWR-3]`, `[AC-PWR-3-hold]` | R-PWR-3 | - |
| REQ-PWR-6 | `REQ_WID_sleep_picture_is_drawn_once`, `device_sleeps_and_wakes` | R-PWR-10 | - |
| REQ-PWR-7 | `REQ_PWR_7_computer_counts_at_once`, `REQ_PWR_7_charging_needs_a_rise_of_50_mV_held_for_30_s`, `REQ_PWR_7_single_outliers_neither_start_nor_stop_charging` | R-PWR-11 | - |
| REQ-PWR-8 | `AC_PWR_5_low_battery_starts_at_10_and_ends_at_15_percent`, `[AC-PWR-5]` | R-PWR-5 | - |
| REQ-PWR-10 | by design: no such row; every page in `[scr11-settings]` | R-PWR-10 | - |
| REQ-PWR-11 | `R_PWR_8_hold_survives_sleep_timer_wake_button_wake_and_crash` | R-PWR-8, S7-06 | - |
| REQ-PWR-9 | `REQ_PWR_9_time_left_needs_six_hours_and_three_readings`, `REQ_PWR_9_no_time_left_while_charging_or_without_any_use`, `REQ_PWR_9_estimating_until_an_hour_of_readings` | R-PWR-11 | - |
| REQ-PRV-1 | `AC_PRV_1_no_connection_without_consent`, `[AC-PRV-3]` | R-PRV-3 | - |
| REQ-PRV-2 | `[AC-PRV-7]`, `[scr11-online-question]` | R-PRV-7 | - |
| REQ-PRV-7 | `[AC-PRV-7]`, `[scr11-online-question]` | R-PRV-7 | - |
| REQ-PRV-8 | `[AC-PRV-8]` | R-PRV-8 | - |
| REQ-PRV-9 | `[scr11-online-question]` | R-PRV-2 | - |
| REQ-PRV-3 | `[scr15-transcribing]`, `[scr17-transcribing-dots]` | R-PRV-2 | - |
| REQ-PRV-4 | `AC_PRV_2_stop_at_every_moment_of_the_work` | R-PRV-2 | - |
| REQ-PRV-5 | `[AC-PRV-1]` | R-PRV-1 | - |
| REQ-PRV-6 | `AC_PRV_1_no_connection_without_consent` | R-PRV-1 | - |
| REQ-SEC-1 | check `scan` | S1-04 | - |
| REQ-SEC-2 | `AC_SET_9_the_key_stays_secret`, `S1_09_release_log_shows_only_categories` | R-SET-9 | - |
| REQ-SEC-3 | `REQ_SET_4_empty_password_keeps_the_old_one` | R-PRV-4 | - |
| REQ-SEC-4 | `[AC-PRV-5-keep]`, `[AC-PRV-5-erase]` | R-PRV-5 | - |
| REQ-SEC-6 | `REQ_SEC_6_erase_removes_everything_of_ours_and_nothing_else`, `REQ_SEC_6_erase_does_not_claim_what_it_could_not_do` | R-PRV-5 | - |
| REQ-SEC-5 | not offered in the release image; in the development image only the command `NETWORK` for the checks | R-SET-10 | - |
| REQ-REP-1 | check `scan` | S1-04 | - |
| REQ-REP-2 | check `scan` | S1-11 | - |
| REQ-REP-3 | clean clone, docs/GUIDE.md chapters 2 and 3 | S1-01 | - |
| REQ-REP-4 | `git log`: the first commit is of this project | S1-11 | - |
| REQ-REP-5 | check `capture`: every note is invented | S1-11 | - |
| REQ-ENC-1 | `REQ_ENC_1_without_an_encoder_nothing_is_promised`, `REQ_ENC_1_a_standard_build_has_no_encoder` | S1-05 | - |
| REQ-ENC-2 | check `scan`, check `build-release` | S1-05 | - |
| REQ-ENC-3 | `REQ_ENC_3_a_recording_comes_first_and_a_deletion_ends_it`, `REQ_ENC_3_whole_recording_in_and_frames_out`, `REQ_ENC_3_cancel_ends_at_once` | S1-06 | - |
| REQ-ENC-4 | check `mp3` | S1-06 | - |
| REQ-ENC-5 | `REQ_ENC_5_a_failure_leaves_the_recording_and_is_not_repeated`, `REQ_ENC_5_unreadable_recording_and_full_card_are_failures` | R-REC-14 | - |
| REQ-ENC-6 | `device_starts_to_home` | S1-06 | - |
| REQ-ENC-7 | `REQ_ENC_1_without_an_encoder_nothing_is_promised`, `AC_APP_2_every_command_at_every_packet_size` | R-REC-14 | - |
| REL-1 | check `scan` | S1-04 | - |
| REL-2 | check `scan` | S1-04 | - |
| REL-3 | `NOTICES.md`, check `scan` | S1-08 | - |
| REL-4 | `NOTICES.md`, check `scan` | S1-03, S1-08 | - |
| REL-5 | `NOTICES.md`; report of the origin checker | S1-10 | - |
| REL-6 | clean clone, docs/GUIDE.md chapters 2 and 3 | S1-01 | - |
| REL-7 | docs/GUIDE.md | S8-12 | - |
| REL-8 | check `scan`, check `build-release` | S1-05 | - |
| REQ-MIG-1 | `AC_STO_6_cards_of_other_recorders_are_left_alone`, `[scr15-foreign-card]` | R-STO-6 | - |
| REQ-LOC-1 | `AC_LOC_1_sync_off_and_on`, `REQ_LOC_2_sync_off_keeps_wifi_and_connect_does_not_turn_it_on` | R-LOC-1 | - |
| REQ-LOC-2 | `REQ_LOC_2_sync_off_keeps_wifi_and_connect_does_not_turn_it_on` | R-LOC-1 | - |
| REQ-LOC-3 | `REQ_LOC_2_sync_off_keeps_wifi_and_connect_does_not_turn_it_on` | R-LOC-1 | - |
| REQ-LOC-4 | `AC_LOC_1_sync_off_and_on`, `REQ_LOC_2_sync_off_keeps_wifi_and_connect_does_not_turn_it_on` | R-LOC-1 | - |
| REQ-LOC-5 | `REQ_LOC_5_a_lost_card_also_ends_connect_and_radio` | R-LOC-2 | - |
| REQ-LOC-6 | `AC_LOC_2_unpaired_phones`, `R_LOC_2_refused_pairings_do_not_count` | R-LOC-2 | - |
| REQ-LOC-7 | `AC_LOC_2_unpaired_phones`, `R_LOC_2_refused_pairings_do_not_count` | R-LOC-2 | - |
| REQ-LOC-8 | `[scr14-waiting]`, docs/GUIDE.md chapter 7 | R-LOC-2 | - |
| REQ-WIRE-1 | `REQ_WIRE_1_a_request_opens_connect_without_a_button`, `REQ_WIRE_1_plugging_in_alone_opens_nothing` | R-LOC-3 | person, with Ideas |
| REQ-WIRE-2 | `REQ_WIRE_2_it_closes_after_5_minutes_and_a_new_request_starts_them_again`, `REQ_WIRE_2_a_press_closes_it`, `REQ_WIRE_2_connect_opened_by_hand_stays_the_hands`, `REQ_WIRE_2_a_running_join_ends_before_it_closes` | R-LOC-3 | person, with Ideas |
| REQ-WIRE-3 | `REQ_WIRE_3_a_recording_is_never_interrupted`, `REQ_WIRE_3_busy_while_playing_and_during_undo`, `REQ_WIRE_3_without_a_card_it_is_busy` | R-LOC-3 | - |
| REQ-WIRE-4 | `REQ_WIRE_4_nothing_else_gets_an_answer`, `REQ_WIRE_4_usb_answers_only_what_the_handler_knows` | R-LOC-3 | - |
| REQ-IDE-1 | a rule for the Ideas app, not part of this build; the device's side: `AC_SET_6_every_setting` | R-IDE | - |
| REQ-IDE-2 | a rule for the Ideas app, not part of this build; the device's side: `AC_SET_6_every_setting` | R-IDE | - |
| REQ-IDE-4 | a rule for the Ideas app, not part of this build; the device's side: `AC_SET_6_every_setting` | R-IDE | - |
| REQ-IDE-5 | a rule for the Ideas app, not part of this build; the device's side: `AC_SET_6_every_setting` | R-IDE | - |
| REQ-IDE-6 | a rule for the Ideas app, not part of this build; the device's side: `AC_SET_6_every_setting` | R-IDE | - |
| REQ-IDE-7 | a rule for the Ideas app, not part of this build; the device's side: `AC_SET_6_every_setting` | R-APP-15 | - |
| REQ-IDE-8 | a rule for the Ideas app; the device's side: `AC_APP_2_every_command_at_every_packet_size` | R-APP-17 | - |
| REQ-IDE-9 | `AC_APP_7_T_09_link_lost_and_resumed` | R-APP-17 | - |
| REQ-CON-1 | `AC_CON_6_opens_in_the_true_state`, check `budget` | R-CON-6 | - |
| REQ-CON-2 | `REQ_CON_2_and_7_events_in_the_middle_of_a_join` | R-CON-1 | - |
| REQ-CON-3 | `REQ_CON_3_a_radio_that_never_answers` | R-CON-1 | - |
| REQ-CON-4 | `REQ_CON_4_a_failure_costs_nothing`, `REQ_CON_4_a_store_that_fails_ends_in_failed` | R-CON-2 | - |
| REQ-CON-5 | `AC_CON_2_setup_over_bluetooth` | R-CON-6 | - |
| REQ-CON-6 | `AC_CON_4_and_two_phones` | R-CON-4 | - |
| REQ-CON-7 | `AC_CON_4_and_two_phones`, `REQ_CON_2_and_7_events_in_the_middle_of_a_join` | R-CON-3 | - |
| REQ-CON-8 | `REQ_PWR_2_connect_stays_for_5_minutes` | R-CON-6 | - |
| REQ-CON-9 | `AC_CON_4_and_two_phones` | R-CON-1 | - |
| REQ-CON-10 | `[AC-CON-5]`, check `faults` | S5-05, R-CON-5 | - |
| REQ-CON-11 | `[AC-CON-3-opening]`, `[AC-CON-3-joining]`, `[connect--select-hold]` | R-CON-3 | - |
| AC-BLD-1 | clean clone, docs/GUIDE.md chapters 2 and 3 | S1-01 | - |
| AC-BLD-2 | `dependencies.lock`, versions printed by `tools/build.sh` | S1-03 | - |
| AC-BLD-3 | check `scan` | S1-04 | - |
| AC-BLD-4 | docs/GUIDE.md | S8-12 | device checks and list below |
| AC-BLD-5 | check `scan`, check `build-release` | S1-05 | - |
| AC-BLD-6 | check `mp3` | S1-06, S8-13 | device checks and list below |
| AC-BLD-7 | `REQ_ENC_1_without_an_encoder_nothing_is_promised`, `AC_APP_2_every_command_at_every_packet_size` | R-REC-14 | device checks and list below |
| AC-BOOT-1 | `[AC-BOOT-1]` | R-BOOT-1 | device checks and list below |
| AC-BOOT-2 | `[AC-BOOT-2]` | R-BOOT-2 | device checks and list below |
| AC-BOOT-3 | `[AC-BOOT-3]` | R-BOOT-3 | device checks and list below |
| AC-OFF-1 | `[AC-OFF-1]` | R-OFF-1, G4-01 | device checks and list below |
| AC-OFF-2 | `[AC-OFF-2-radio]` | R-OFF-2 | device checks and list below |
| AC-OFF-3 | `[AC-OFF-3]` | R-OFF-3 | device checks and list below |
| AC-BOOT-4 | `[AC-BOOT-4]` | R-BOOT-4 | device checks and list below |
| AC-UI-1 | all cells in `gestures.txt` | S3-04, R-UI-1 | device checks and list below |
| AC-UI-2 | `AC_UI_2_press_and_hold_limits`, `AC_UI_2_double_tap_limits`, `AC_UI_2_double_tap_to_the_millisecond` | R-UI-2 | - |
| AC-UI-3 | `[AC-UI-3]`, `reason` | R-UI-3 | device checks and list below |
| AC-UI-4 | `[AC-UI-4]` | R-UI-4 | device checks and list below |
| AC-UI-5 | `[AC-UI-5]` | R-UI-5 | device checks and list below |
| AC-UI-6 | `[AC-UI-6]` | R-UI-6 | device checks and list below |
| AC-UI-7 | `[AC-UI-7]`, `[undo--select]` | R-UI-7 | device checks and list below |
| AC-UI-8 | `png_holds_the_picture_bit_for_bit`, `X_READ_7_screenshot_names_match_what_the_app_expects`, `[home-record--both-short]` | R-UI-8 | device checks and list below |
| AC-UI-9 | `[home-record--both-3s]` | R-UI-9 | device checks and list below |
| AC-UI-10 | `[AC-UI-10]` | R-UI-10 | device checks and list below |
| AC-UI-11 | check `compare` | S4-01 | device checks and list below |
| AC-UI-12 | `AC_UI_12_every_settings_page_in_every_setup`, `AC_UI_12_storage_legend_in_every_setup`, `AC_UI_12_battery_page_in_every_setup` | S4-04 | - |
| SCR-1 | `[scr1-empty]`, `[scr1-first-start]` | 5.3 | - |
| SCR-2 | `[scr2-first]`, `[scr2-next-page]` | 5.3 | - |
| SCR-3 | `[scr3-oldest]`, `[scr3-hint-one-note]`, `[scr3-failed-row]` and 1 more | 5.3 | - |
| SCR-4 | `[scr4-hero]`, `[scr4-hero-focused]` | 5.3 | - |
| SCR-5 | `[scr5-started]`, `[scr5-moment]`, `[scr5-one-minute]` and 1 more | 5.3 | - |
| SCR-6 | `[scr6-saved]`, `[scr6-no-audio]` | 5.3 | - |
| SCR-7 | `[scr7-picture]`, `[scr7-page-1]`, `[scr7-page-last]` | 5.3 | - |
| SCR-8 | `[scr8-menu]`, `[scr8-playing]`, `[scr8-transcribe]` | 5.3 | - |
| SCR-9 | `[scr9-details]`, `[scr9-nothing]`, `[scr9-insights]` and 1 more | 5.3 | - |
| SCR-10 | `[scr10-undo]` | 5.3 | - |
| SCR-11 | `[scr11-settings]`, `[scr11-settings-last]`, `[scr11-text]` and 11 more | 5.3 | - |
| SCR-12 | `[scr12-battery-charge]`, `[scr12-battery-day]`, `[scr12-battery-week]` and 3 more | 5.3 | - |
| SCR-13 | `[scr13-storage]`, `[scr13-card]`, `[scr13-storage-largest]` and 2 more | 5.3 | - |
| SCR-14 | `[scr14-waiting]`, `[scr14-paired]`, `[scr14-joining]` and 4 more | 5.3 | - |
| SCR-15 | `[scr15-wifi-refused]`, `[scr15-wifi-refused-help]`, `[scr15-wifi-no-answer]` and 44 more | 5.3 | - |
| SCR-16 | `[scr16-no-notes]`, `[scr16-topic]` and 7 more | 5.3 | - |
| SCR-17 | `[scr17-battery-low]`, `[scr17-computer]`, `[scr17-phone]` and 6 more | 5.3 | - |
| SCR-18 | `[scr18-long-and-strange]`, `[scr18-long-title-open]`, `[scr18-long-word-open]` and 1 more | 5.3 | - |
| AC-REC-1 | check `busy`, `SC_2_recording_is_sample_exact_while_the_card_pauses` | R-REC-1 | device checks and list below |
| AC-REC-2 | `AC_REC_2_chime_is_not_in_the_recording` | R-REC-2 | device checks and list below |
| AC-SND-1 | `AC_SND_1_every_sound_measures_as_the_tables_say`, `AC_SND_1_radio_volume_notes_measure_the_same_at_24_kHz`, `AC_SND_1_chimes_and_events_do_not_depend_on_the_theme` | R-SND-1 | - |
| AC-SND-2 | `REQ_SND_5_sound_is_whole_after_a_quiet_spell` | R-SND-2 | device checks and list below |
| AC-REC-3 | check `budget` (estimate) | R-REC-3 | device checks and list below |
| AC-REC-4 | `[AC-REC-4-short]`, `[AC-REC-4-silence]`, `AC_REC_4_speech_of_1_9_s_is_discarded_and_2_1_s_is_kept`, `AC_REC_4_silence_of_5_s_is_discarded`, `AC_REC_4_short_or_silent_recordings_leave_nothing` | R-REC-4 | device checks and list below |
| AC-REC-5 | `[AC-REC-5]`, `AC_REC_5_recording_stops_by_itself_after_60_minutes` | R-REC-5 | device checks and list below |
| AC-REC-6 | `AC_REC_6_moments_need_250_ms_between_them`, `AC_REC_6_moments_in_both_recording_modes` | R-REC-6 | - |
| AC-REC-7 | `AC_REC_7_space_needed_to_start`, `AC_REC_7_free_space_is_told_while_recording_and_a_full_card_keeps_the_note` | R-REC-7 | device checks and list below |
| AC-REC-8 | `[AC-REC-8]`, `AC_REC_8_AC_REC_9_power_cuts_some_points_of_every_scenario` | R-REC-8 | device checks and list below |
| AC-REC-9 | `AC_REC_8_AC_REC_9_power_cuts_some_points_of_every_scenario` | R-REC-9, S5-01 | device checks and list below |
| AC-REC-10 | `AC_REC_10_microphone_error_keeps_what_was_heard`, `AC_REC_10_card_errors_keep_the_readable_part_and_end_at_once`, `AC_REC_10_an_error_in_the_middle_keeps_what_was_recorded` | R-REC-10 | device checks and list below |
| AC-REC-11 | `[AC-REC-11]` | R-REC-11 | device checks and list below |
| AC-REC-12 | `AC_REC_12_no_number_is_used_twice` | R-REC-12 | device checks and list below |
| AC-STO-1 | `AC_STO_1_a_lost_list_comes_back_from_the_recordings` | R-STO-1 | device checks and list below |
| AC-STO-2 | `[AC-STO-2-locked]`, `AC_STO_2_unusable_cards_are_not_changed`, `AC_STO_2_read_only_card_can_be_read_but_not_changed`, `AC_STO_2_read_only_card_after_a_power_cut_shows_the_new_state` | R-STO-2 | device checks and list below |
| AC-STO-3 | `[AC-STO-3-idle]`, `[AC-STO-3-recording]`, `AC_STO_3_the_card_is_removed_at_any_moment`, `AC_STO_3_an_open_reader_notices_another_card` | R-STO-3 | device checks and list below |
| AC-STO-4 | `AC_STO_4_unreadable_audio_cannot_be_played`, `AC_STO_4_notes_with_damaged_sound_stay_and_can_be_deleted` | R-STO-4 | device checks and list below |
| AC-STO-5 | `AC_STO_5_opening_costs_the_same_with_1000_notes` | R-STO-5 | device checks and list below |
| AC-PWR-1 | `[AC-PWR-1-30s]`, `[AC-PWR-1-60s]` | R-PWR-1 | device checks and list below |
| AC-PWR-2 | `[AC-PWR-2-network]`, `[AC-PWR-2-computer]`, `AC_PWR_2_app_requests_delay_sleep_by_10_minutes_at_most`, `AC_PWR_2_waiting_online_work_delays_sleep_by_3_minutes_at_most` | R-PWR-2 | device checks and list below |
| AC-PWR-3 | `[AC-PWR-3]`, `[AC-PWR-3-hold]` | R-PWR-3 | device checks and list below |
| AC-PWR-4 | `[AC-PWR-4]` | R-BTN-10, R-PWR-4 | device checks and list below |
| AC-PWR-5 | `[AC-PWR-5]`, `AC_PWR_5_low_battery_starts_at_10_and_ends_at_15_percent`, `AC_PWR_5_state_survives_sleep_and_a_charger_makes_the_device_usable` | R-PWR-5 | device checks and list below |
| AC-PWR-6 | `[AC-PWR-6-connect]`, `[AC-PWR-6-online]` | S5-07, R-PWR-6 | device checks and list below |
| AC-PWR-7 | `AC_PWR_7_awake_time_of_a_day_with_10_notes`, turned into an estimate in REPORT.md | R-PWR-7 | device checks and list below |
| AC-PWR-8 | `R_PWR_8_hold_survives_sleep_timer_wake_button_wake_and_crash` | R-PWR-8 | device checks and list below |
| AC-PWR-9 | `[AC-PWR-9]` | R-PWR-9 | device checks and list below |
| AC-SET-1 | the device's side: `AC_CON_2_setup_over_bluetooth`, `X_WRITE_every_change` | R-SET-1 | device checks and list below; person, with Ideas |
| AC-SET-2 | `[AC-CON-2]` | R-SET-2 | device checks and list below; person, with Ideas |
| AC-SET-3 | `AC_SET_3_AC_SET_4_networks_over_http`, `AC_SET_3_names_and_passwords` | R-SET-3 | device checks and list below |
| AC-SET-4 | `AC_SET_3_AC_SET_4_networks_over_http`, `AC_SET_4_sixth_network` | R-SET-4 | - |
| AC-SET-5 | `AC_SET_5_no_browser` | R-SET-5 | device checks and list below |
| AC-SET-6 | `AC_SET_6_every_setting` | R-SET-6 | device checks and list below |
| AC-SET-7 | the device's side: `AC_SET_6_every_setting` | R-SET-7 | person, with the extended app |
| AC-SET-8 | `AC_SET_8_clock_change_at_the_right_minute` | R-SET-8 | device checks and list below |
| AC-SET-9 | `AC_SET_9_the_key_stays_secret` | R-SET-9 | person, with the extended app |
| AC-PRV-1 | `[AC-PRV-1]`, `AC_PRV_1_no_connection_without_consent` | R-PRV-1 | device checks and list below |
| AC-PRV-7 | `[AC-PRV-7]`, `[scr11-online-question]` | R-PRV-7 | device checks and list below; person, with Ideas |
| AC-PRV-8 | `[AC-PRV-8]` | R-PRV-8 | device checks and list below |
| AC-PRV-2 | `AC_PRV_2_cancel_within_five_seconds`, `AC_PRV_2_stop_at_every_moment_of_the_work` | R-PRV-2 | device checks and list below |
| AC-PRV-3 | `[AC-PRV-3]`, `AC_PRV_3_damaged_or_missing_choice_means_off` | R-PRV-3 | device checks and list below |
| AC-PRV-4 | `[AC-PRV-5-keep]`, `AC_SET_9_the_key_stays_secret` | R-PRV-4 | device checks and list below |
| AC-PRV-5 | `[AC-PRV-5-keep]`, `[AC-PRV-5-erase]` | R-PRV-5 | device checks and list below |
| AC-PRV-6 | `[AC-PRV-6]` | R-PRV-6 | device checks and list below |
| AC-LOC-1 | `[AC-LOC-1]`, `AC_LOC_1_sync_off_and_on` | R-LOC-1 | device checks and list below; person, with Ideas |
| AC-LOC-2 | `AC_LOC_2_unpaired_phones` | R-LOC-2 | device checks and list below; person, with Ideas |
| AC-CON-1 | `AC_CON_1_every_order_of_events`, `AC_CON_1_long_random_orders` | R-CON-1 | - |
| AC-CON-2 | `[AC-CON-2]`, `AC_CON_2_setup_over_bluetooth` | R-CON-2 | device checks and list below; person, with Ideas |
| AC-CON-3 | `[AC-CON-3-opening]`, `[AC-CON-3-joining]`, `[connect--select-hold]` | R-CON-3 | device checks and list below; person, with Ideas |
| AC-CON-4 | `AC_CON_4_and_two_phones` | R-CON-4 | device checks and list below; person, with Ideas |
| AC-CON-5 | `[AC-CON-5]`, check `faults` | S5-05, R-CON-5 | device checks and list below |
| AC-CON-6 | `[AC-CON-6]`, `AC_CON_6_opens_in_the_true_state` | R-CON-6 | device checks and list below; person, with Ideas |
| AC-ONL-1 | `[AC-ONL-1-silence]`, `[AC-ONL-1-401]`, `AC_ONL_1_success_stores_transcript_before_insights`, `AC_ONL_1_silence_is_final`, `AC_ONL_1_temporary_failures_keep_the_note_waiting` | R-ONL-1 | device checks and list below |
| AC-ONL-2 | `AC_ONL_2_retry_times_in_the_worker`, `AC_ONL_2_newest_first_with_a_minute_between_and_success_releases`, `AC_ONL_2_no_network_pauses_five_minutes` | R-ONL-2 | - |
| AC-ONL-3 | `[AC-ONL-3-open]`, `[AC-ONL-3-stay]` | R-ONL-3 | device checks and list below |
| AC-ONL-4 | `[AC-ONL-4]` | R-ONL-4 | device checks and list below |
| AC-ONL-5 | `AC_ONL_5_long_note_in_parts_nothing_missing_or_doubled`, `AC_ONL_5_parts_cover_everything_at_quiet_points` | R-ONL-5 | device checks and list below |
| AC-ONL-6 | `AC_ONL_6_cut_in_each_part_pays_no_part_twice`, `run` | R-ONL-6 | device checks and list below |
| AC-ONL-7 | `AC_ONL_7_manual_retry_goes_first_and_is_not_repeated` | R-ONL-7 | device checks and list below |
| AC-ONL-8 | `AC_ONL_8_line_breaks_are_kept`, `AC_ONL_1_success_stores_transcript_before_insights` | R-ONL-8 | device checks and list below |
| AC-ONL-9 | `AC_ONL_9_model_gone_is_permanent` | R-ONL-9 | - |
| AC-APP-1 | `AC_APP_1_lists_of_every_length`, `AC_APP_1_T_04_minimal_and_full_note` | R-APP-1 | - |
| AC-APP-2 | `AC_APP_2_every_command_at_every_packet_size`, `AC_APP_2_lists` | R-APP-2 | - |
| AC-APP-3 | the device's side: `AC_CON_2_setup_over_bluetooth`, `X_WRITE_every_change` | R-APP-3 | person, with Ideas |
| AC-APP-4 | `AC_APP_1_lists_of_every_length`, `X_READ_files` | R-APP-4 | person, with Ideas |
| AC-APP-5 | check `mp3`, `AC_APP_2_every_command_at_every_packet_size` | R-APP-5 | person, with Ideas |
| AC-APP-6 | `AC_APP_6_two_passes_over_each_link` | R-APP-6 | person, with Ideas |
| AC-APP-7 | `AC_APP_7_cut_in_the_middle_of_a_file`, `AC_APP_7_T_09_link_lost_and_resumed` | R-APP-7 | person, with Ideas |
| AC-APP-8 | `AC_APP_8_delete` | R-APP-8 | person, with Ideas |
| AC-APP-9 | the device's side: `AC_CON_2_setup_over_bluetooth`, `X_WRITE_every_change` | R-APP-9 | person, with Ideas |
| AC-APP-10 | `[AC-PRV-1]`, `AC_APP_1_T_04_minimal_and_full_note` | R-APP-10 | person, with Ideas |
| AC-APP-11 | the device's side: `AC_CON_2_setup_over_bluetooth`, `X_WRITE_every_change` | R-APP-11 | person, with Ideas |
| AC-STO-6 | `AC_STO_6_cards_of_other_recorders_are_left_alone` | R-STO-6 | device checks and list below |
| AC-APP-13 | `AC_STO_6_cards_of_other_recorders_are_left_alone` | R-APP-13 | person, with Ideas |
| AC-APP-14 | `AC_APP_6_two_passes_over_each_link` | R-APP-14 | person, with Ideas; person, with the extended app |
| AC-APP-15 | `AC_APP_15_deleting_the_only_note` | R-APP-15 | person, with the extended app |
| AC-APP-16 | `AC_LOC_2_unpaired_phones` | R-APP-16 | person, with Ideas |
| AC-APP-17 | `AC_APP_7_T_09_link_lost_and_resumed` | R-APP-17 | person, with the extended app |
| AC-APP-18 | `AC_APP_6_two_passes_over_each_link` | R-APP-18 | person, with Ideas |
| AC-APP-12 | check `busy` | R-APP-12 | person, with Ideas |
