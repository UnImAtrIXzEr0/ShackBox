# Rename: Open705 modes to ShackBox

On 2026-12-16 this library was renamed from open705-modes to ShackBox modes.
The firmware (our Open705 fork, now the ShackBox firmware) must switch every
name below in the same change that picks up the new library: the old names
are gone, there are no aliases. Signatures, struct layouts, constant values
and behaviour did not change.

Counts: 246 exported functions, 12 C types and callback typedefs,
25 macros, 26 headers (and their include guards), 4 Rust-side
`repr(C)` type names, plus the crate, library and path names.

## Library, crate and paths

| Old | New |
|---|---|
| repository `open705-modes` | repository `ShackBox` (github.com/bwattendorf/ShackBox; the old address redirects) |
| crate (package) `open705-ffi` | crate (package) `shackbox-ffi` |
| library name `open705_modes` | library name `shackbox_modes` |
| `crates/open705-ffi/` | `crates/shackbox-ffi/` |
| `crates/open705-ffi/include/open705_*.h` | `crates/shackbox-ffi/include/shackbox_*.h` |
| `target/armv7a-none-eabihf/release/libopen705_modes.a` | `target/armv7a-none-eabihf/release/libshackbox_modes.a` |
| `target/release/libopen705_modes.a` (host, C tests) | `target/release/libshackbox_modes.a` |
| `cargo build --release -p open705-ffi --target armv7a-none-eabihf` | `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf` |
| C symbol prefix `o705_` | `sbx_` |
| C macro prefix `O705_` | `SBX_` |
| include guards `OPEN705_*_H` | `SHACKBOX_*_H` |
| test variable `OPEN705_AUDIO_DIR` (ignored real-audio survey) | `SHACKBOX_AUDIO_DIR` |
| ADIF header line `Open705 log`, `PROGRAMID` `open705-modes` | `ShackBox log`, `shackbox-modes` |

If the firmware links the library from a checkout at a fixed path (for
example `.../open705-modes/target/armv7a-none-eabihf/release/libopen705_modes.a`),
change both the directory and the file name.

Not renamed: the map file magic `O7MP` and extension `.o7m`, the web reader
`web/o7map.js` (named after the format), the dv_mode structs `dv_aprs`,
`dv_wspr`, `dv_ft8`, `dv_rtty`, `dv_fmhell` (Open705's naming), the APRS
destination `APZ705`, and the BBS greeting `[Open705-BBS]`, which is sent on
air (left for a separate decision).

## Headers

| Old | New | Old guard | New guard |
|---|---|---|---|
| `open705_antenna.h` | `shackbox_antenna.h` | `OPEN705_ANTENNA_H` | `SHACKBOX_ANTENNA_H` |
| `open705_aprs.h` | `shackbox_aprs.h` | `OPEN705_APRS_H` | `SHACKBOX_APRS_H` |
| `open705_audio.h` | `shackbox_audio.h` | `OPEN705_AUDIO_H` | `SHACKBOX_AUDIO_H` |
| `open705_ax25.h` | `shackbox_ax25.h` | `OPEN705_AX25_H` | `SHACKBOX_AX25_H` |
| `open705_axsw.h` | `shackbox_axsw.h` | `OPEN705_AXSW_H` | `SHACKBOX_AXSW_H` |
| `open705_bbs.h` | `shackbox_bbs.h` | `OPEN705_BBS_H` | `SHACKBOX_BBS_H` |
| `open705_cw.h` | `shackbox_cw.h` | `OPEN705_CW_H` | `SHACKBOX_CW_H` |
| `open705_detect.h` | `shackbox_detect.h` | `OPEN705_DETECT_H` | `SHACKBOX_DETECT_H` |
| `open705_digi.h` | `shackbox_digi.h` | `OPEN705_DIGI_H` | `SHACKBOX_DIGI_H` |
| `open705_fmhell.h` | `shackbox_fmhell.h` | `OPEN705_FMHELL_H` | `SHACKBOX_FMHELL_H` |
| `open705_ft4.h` | `shackbox_ft4.h` | `OPEN705_FT4_H` | `SHACKBOX_FT4_H` |
| `open705_ft8.h` | `shackbox_ft8.h` | `OPEN705_FT8_H` | `SHACKBOX_FT8_H` |
| `open705_ft8q.h` | `shackbox_ft8q.h` | `OPEN705_FT8Q_H` | `SHACKBOX_FT8Q_H` |
| `open705_hell.h` | `shackbox_hell.h` | `OPEN705_HELL_H` | `SHACKBOX_HELL_H` |
| `open705_hellt.h` | `shackbox_hellt.h` | `OPEN705_HELLT_H` | `SHACKBOX_HELLT_H` |
| `open705_log.h` | `shackbox_log.h` | `OPEN705_LOG_H` | `SHACKBOX_LOG_H` |
| `open705_map.h` | `shackbox_map.h` | `OPEN705_MAP_H` | `SHACKBOX_MAP_H` |
| `open705_mapfile.h` | `shackbox_mapfile.h` | `OPEN705_MAPFILE_H` | `SHACKBOX_MAPFILE_H` |
| `open705_radar.h` | `shackbox_radar.h` | `OPEN705_RADAR_H` | `SHACKBOX_RADAR_H` |
| `open705_rtty.h` | `shackbox_rtty.h` | `OPEN705_RTTY_H` | `SHACKBOX_RTTY_H` |
| `open705_rxmode.h` | `shackbox_rxmode.h` | `OPEN705_RXMODE_H` | `SHACKBOX_RXMODE_H` |
| `open705_smartbeacon.h` | `shackbox_smartbeacon.h` | `OPEN705_SMARTBEACON_H` | `SHACKBOX_SMARTBEACON_H` |
| `open705_sstv.h` | `shackbox_sstv.h` | `OPEN705_SSTV_H` | `SHACKBOX_SSTV_H` |
| `open705_webmap.h` | `shackbox_webmap.h` | `OPEN705_WEBMAP_H` | `SHACKBOX_WEBMAP_H` |
| `open705_wspr.h` | `shackbox_wspr.h` | `OPEN705_WSPR_H` | `SHACKBOX_WSPR_H` |
| `open705_wsprrx.h` | `shackbox_wsprrx.h` | `OPEN705_WSPRRX_H` | `SHACKBOX_WSPRRX_H` |

## Types and callback typedefs

| Old | New |
|---|---|
| `o705_ant_summary_t` | `sbx_ant_summary_t` |
| `o705_aprs_frame_cb` | `sbx_aprs_frame_cb` |
| `o705_aprs_station` | `sbx_aprs_station` |
| `o705_bbs_msg` | `sbx_bbs_msg` |
| `o705_bbs_store_ops` | `sbx_bbs_store_ops` |
| `o705_cw_text_cb` | `sbx_cw_text_cb` |
| `o705_log_entry` | `sbx_log_entry` |
| `o705_map_placed` | `sbx_map_placed` |
| `o705_mapinfo` | `sbx_mapinfo` |
| `o705_mapsrc` | `sbx_mapsrc` |
| `o705_radar_item` | `sbx_radar_item` |
| `o705_radar_ring` | `sbx_radar_ring` |

Rust side (not seen by C, listed for completeness):

| Old | New |
|---|---|
| `O705AntSummary` | `SbxAntSummary` |
| `O705AprsStation` | `SbxAprsStation` |
| `O705BbsMsg` | `SbxBbsMsg` |
| `O705BbsStoreOps` | `SbxBbsStoreOps` |

## Macros and constants

| Old | New |
|---|---|
| `O705_DET_AFSK1200` | `SBX_DET_AFSK1200` |
| `O705_DET_CARRIER` | `SBX_DET_CARRIER` |
| `O705_DET_CW` | `SBX_DET_CW` |
| `O705_DET_FT8` | `SBX_DET_FT8` |
| `O705_DET_HELL` | `SBX_DET_HELL` |
| `O705_DET_NOISE` | `SBX_DET_NOISE` |
| `O705_DET_PSK31` | `SBX_DET_PSK31` |
| `O705_DET_PSK63` | `SBX_DET_PSK63` |
| `O705_DET_RTTY` | `SBX_DET_RTTY` |
| `O705_DET_SSTV` | `SBX_DET_SSTV` |
| `O705_DET_UNKNOWN` | `SBX_DET_UNKNOWN` |
| `O705_DET_WSPR` | `SBX_DET_WSPR` |
| `O705_FT4_MAX_SPOTS` | `SBX_FT4_MAX_SPOTS` |
| `O705_FT8_MAX_SPOTS` | `SBX_FT8_MAX_SPOTS` |
| `O705_MAP_HIGHWAY` | `SBX_MAP_HIGHWAY` |
| `O705_MAP_ROAD_MAJOR` | `SBX_MAP_ROAD_MAJOR` |
| `O705_MAP_ROAD_MINOR` | `SBX_MAP_ROAD_MINOR` |
| `O705_MAP_WATER` | `SBX_MAP_WATER` |
| `O705_RXMODE_BAD` | `SBX_RXMODE_BAD` |
| `O705_RXMODE_BUSY` | `SBX_RXMODE_BUSY` |
| `O705_RXMODE_FT4` | `SBX_RXMODE_FT4` |
| `O705_RXMODE_FT8` | `SBX_RXMODE_FT8` |
| `O705_RXMODE_NONE` | `SBX_RXMODE_NONE` |
| `O705_RXMODE_WSPR` | `SBX_RXMODE_WSPR` |
| `O705_WSPRRX_MAX_SPOTS` | `SBX_WSPRRX_MAX_SPOTS` |

## Exported functions

Every function the static library exports (from `arm-none-eabi-nm` on the
old and new `armv7a-none-eabihf` builds).

| Old | New |
|---|---|
| `o705_ant_abort` | `sbx_ant_abort` |
| `o705_ant_allow_add` | `sbx_ant_allow_add` |
| `o705_ant_allow_clear` | `sbx_ant_allow_clear` |
| `o705_ant_count` | `sbx_ant_count` |
| `o705_ant_freq_hz` | `sbx_ant_freq_hz` |
| `o705_ant_max_points` | `sbx_ant_max_points` |
| `o705_ant_plan` | `sbx_ant_plan` |
| `o705_ant_point_hz` | `sbx_ant_point_hz` |
| `o705_ant_reading` | `sbx_ant_reading` |
| `o705_ant_set_trip` | `sbx_ant_set_trip` |
| `o705_ant_start` | `sbx_ant_start` |
| `o705_ant_state` | `sbx_ant_state` |
| `o705_ant_summary` | `sbx_ant_summary` |
| `o705_ant_tick` | `sbx_ant_tick` |
| `o705_aprs_frames_ok` | `sbx_aprs_frames_ok` |
| `o705_aprs_on_frame` | `sbx_aprs_on_frame` |
| `o705_aprs_rx_samples` | `sbx_aprs_rx_samples` |
| `o705_aprs_rx_start` | `sbx_aprs_rx_start` |
| `o705_aprs_seconds` | `sbx_aprs_seconds` |
| `o705_aprs_send_message` | `sbx_aprs_send_message` |
| `o705_aprs_send_position` | `sbx_aprs_send_position` |
| `o705_aprs_set_call` | `sbx_aprs_set_call` |
| `o705_aprs_set_deviation` | `sbx_aprs_set_deviation` |
| `o705_aprs_set_path` | `sbx_aprs_set_path` |
| `o705_aprs_set_txdelay` | `sbx_aprs_set_txdelay` |
| `o705_aprs_station_comment` | `sbx_aprs_station_comment` |
| `o705_aprs_station_count` | `sbx_aprs_station_count` |
| `o705_aprs_station_get` | `sbx_aprs_station_get` |
| `o705_aprs_stations_clear` | `sbx_aprs_stations_clear` |
| `o705_aprs_tx_pending` | `sbx_aprs_tx_pending` |
| `o705_aprs_tx_sample` | `sbx_aprs_tx_sample` |
| `o705_aprs_tx_start` | `sbx_aprs_tx_start` |
| `o705_aprs_tx_stop` | `sbx_aprs_tx_stop` |
| `o705_audio_add` | `sbx_audio_add` |
| `o705_audio_feed` | `sbx_audio_feed` |
| `o705_audio_remove` | `sbx_audio_remove` |
| `o705_audio_set_rate` | `sbx_audio_set_rate` |
| `o705_ax25_available` | `sbx_ax25_available` |
| `o705_ax25_connect` | `sbx_ax25_connect` |
| `o705_ax25_disconnect` | `sbx_ax25_disconnect` |
| `o705_ax25_extended` | `sbx_ax25_extended` |
| `o705_ax25_has_tx` | `sbx_ax25_has_tx` |
| `o705_ax25_idle` | `sbx_ax25_idle` |
| `o705_ax25_listen` | `sbx_ax25_listen` |
| `o705_ax25_peer` | `sbx_ax25_peer` |
| `o705_ax25_poll_event` | `sbx_ax25_poll_event` |
| `o705_ax25_read` | `sbx_ax25_read` |
| `o705_ax25_send` | `sbx_ax25_send` |
| `o705_ax25_send_room` | `sbx_ax25_send_room` |
| `o705_ax25_set_call` | `sbx_ax25_set_call` |
| `o705_ax25_set_channel_busy` | `sbx_ax25_set_channel_busy` |
| `o705_ax25_set_extended` | `sbx_ax25_set_extended` |
| `o705_ax25_set_params` | `sbx_ax25_set_params` |
| `o705_ax25_state` | `sbx_ax25_state` |
| `o705_ax25_tick` | `sbx_ax25_tick` |
| `o705_axsw_available` | `sbx_axsw_available` |
| `o705_axsw_connect` | `sbx_axsw_connect` |
| `o705_axsw_disconnect` | `sbx_axsw_disconnect` |
| `o705_axsw_has_tx` | `sbx_axsw_has_tx` |
| `o705_axsw_idle` | `sbx_axsw_idle` |
| `o705_axsw_in_use` | `sbx_axsw_in_use` |
| `o705_axsw_links` | `sbx_axsw_links` |
| `o705_axsw_listen` | `sbx_axsw_listen` |
| `o705_axsw_peer` | `sbx_axsw_peer` |
| `o705_axsw_poll_event` | `sbx_axsw_poll_event` |
| `o705_axsw_read` | `sbx_axsw_read` |
| `o705_axsw_send` | `sbx_axsw_send` |
| `o705_axsw_send_room` | `sbx_axsw_send_room` |
| `o705_axsw_set_call` | `sbx_axsw_set_call` |
| `o705_axsw_set_channel_busy` | `sbx_axsw_set_channel_busy` |
| `o705_axsw_set_extended` | `sbx_axsw_set_extended` |
| `o705_axsw_set_params` | `sbx_axsw_set_params` |
| `o705_axsw_state` | `sbx_axsw_state` |
| `o705_axsw_tick` | `sbx_axsw_tick` |
| `o705_bbs_allow_add` | `sbx_bbs_allow_add` |
| `o705_bbs_allow_clear` | `sbx_bbs_allow_clear` |
| `o705_bbs_allow_hf_automatic` | `sbx_bbs_allow_hf_automatic` |
| `o705_bbs_allowed` | `sbx_bbs_allowed` |
| `o705_bbs_busy` | `sbx_bbs_busy` |
| `o705_bbs_disable` | `sbx_bbs_disable` |
| `o705_bbs_enable` | `sbx_bbs_enable` |
| `o705_bbs_poll` | `sbx_bbs_poll` |
| `o705_bbs_set_frequency` | `sbx_bbs_set_frequency` |
| `o705_bbs_set_store` | `sbx_bbs_set_store` |
| `o705_bbs_use_switch` | `sbx_bbs_use_switch` |
| `o705_cw_abort` | `sbx_cw_abort` |
| `o705_cw_busy` | `sbx_cw_busy` |
| `o705_cw_on_text` | `sbx_cw_on_text` |
| `o705_cw_ptt` | `sbx_cw_ptt` |
| `o705_cw_rx_samples` | `sbx_cw_rx_samples` |
| `o705_cw_rx_start` | `sbx_cw_rx_start` |
| `o705_cw_rx_wpm` | `sbx_cw_rx_wpm` |
| `o705_cw_send` | `sbx_cw_send` |
| `o705_cw_set_hang_ms` | `sbx_cw_set_hang_ms` |
| `o705_cw_set_speed` | `sbx_cw_set_speed` |
| `o705_cw_tick` | `sbx_cw_tick` |
| `o705_detect_push` | `sbx_detect_push` |
| `o705_detect_reset` | `sbx_detect_reset` |
| `o705_detect_result` | `sbx_detect_result` |
| `o705_digi_allow_add` | `sbx_digi_allow_add` |
| `o705_digi_allow_clear` | `sbx_digi_allow_clear` |
| `o705_digi_allow_hf_automatic` | `sbx_digi_allow_hf_automatic` |
| `o705_digi_disable` | `sbx_digi_disable` |
| `o705_digi_enable` | `sbx_digi_enable` |
| `o705_digi_pending` | `sbx_digi_pending` |
| `o705_digi_set_frequency` | `sbx_digi_set_frequency` |
| `o705_fmhell_rx_allow` | `sbx_fmhell_rx_allow` |
| `o705_fmhell_rx_init` | `sbx_fmhell_rx_init` |
| `o705_fmhell_rx_lost` | `sbx_fmhell_rx_lost` |
| `o705_fmhell_rx_read` | `sbx_fmhell_rx_read` |
| `o705_fmhell_rx_samples` | `sbx_fmhell_rx_samples` |
| `o705_fmhell_rx_signal` | `sbx_fmhell_rx_signal` |
| `o705_fmhell_rx_slip` | `sbx_fmhell_rx_slip` |
| `o705_fmhell_rx_start` | `sbx_fmhell_rx_start` |
| `o705_fmhell_tx_config` | `sbx_fmhell_tx_config` |
| `o705_fmhell_tx_polarity` | `sbx_fmhell_tx_polarity` |
| `o705_fmhell_tx_queued` | `sbx_fmhell_tx_queued` |
| `o705_fmhell_tx_sample` | `sbx_fmhell_tx_sample` |
| `o705_fmhell_tx_send` | `sbx_fmhell_tx_send` |
| `o705_fmhell_tx_start` | `sbx_fmhell_tx_start` |
| `o705_fmhell_tx_stop` | `sbx_fmhell_tx_stop` |
| `o705_ft4_finish` | `sbx_ft4_finish` |
| `o705_ft4_finish_fast` | `sbx_ft4_finish_fast` |
| `o705_ft4_ms` | `sbx_ft4_ms` |
| `o705_ft4_push` | `sbx_ft4_push` |
| `o705_ft4_spot` | `sbx_ft4_spot` |
| `o705_ft4_start` | `sbx_ft4_start` |
| `o705_ft8_encode` | `sbx_ft8_encode` |
| `o705_ft8_finish` | `sbx_ft8_finish` |
| `o705_ft8_finish_fast` | `sbx_ft8_finish_fast` |
| `o705_ft8_ms` | `sbx_ft8_ms` |
| `o705_ft8_push` | `sbx_ft8_push` |
| `o705_ft8_seconds_to_slot` | `sbx_ft8_seconds_to_slot` |
| `o705_ft8_set_message` | `sbx_ft8_set_message` |
| `o705_ft8_set_offset_hz` | `sbx_ft8_set_offset_hz` |
| `o705_ft8_spot` | `sbx_ft8_spot` |
| `o705_ft8_start` | `sbx_ft8_start` |
| `o705_ft8_symbols_sent` | `sbx_ft8_symbols_sent` |
| `o705_ft8_tx_pending` | `sbx_ft8_tx_pending` |
| `o705_ft8_tx_sample` | `sbx_ft8_tx_sample` |
| `o705_ft8_tx_start` | `sbx_ft8_tx_start` |
| `o705_ft8_tx_stop` | `sbx_ft8_tx_stop` |
| `o705_ft8q_abort` | `sbx_ft8q_abort` |
| `o705_ft8q_answer` | `sbx_ft8q_answer` |
| `o705_ft8q_call_cq` | `sbx_ft8q_call_cq` |
| `o705_ft8q_done_waiting` | `sbx_ft8q_done_waiting` |
| `o705_ft8q_hear` | `sbx_ft8q_hear` |
| `o705_ft8q_init` | `sbx_ft8q_init` |
| `o705_ft8q_log_done` | `sbx_ft8q_log_done` |
| `o705_ft8q_next_tx` | `sbx_ft8q_next_tx` |
| `o705_ft8q_state` | `sbx_ft8q_state` |
| `o705_hell_rx_init` | `sbx_hell_rx_init` |
| `o705_hell_rx_lost` | `sbx_hell_rx_lost` |
| `o705_hell_rx_push` | `sbx_hell_rx_push` |
| `o705_hell_rx_read` | `sbx_hell_rx_read` |
| `o705_hell_rx_signal` | `sbx_hell_rx_signal` |
| `o705_hell_rx_slip` | `sbx_hell_rx_slip` |
| `o705_hell_tx_audio` | `sbx_hell_tx_audio` |
| `o705_hell_tx_config` | `sbx_hell_tx_config` |
| `o705_hell_tx_queued` | `sbx_hell_tx_queued` |
| `o705_hell_tx_send` | `sbx_hell_tx_send` |
| `o705_hell_tx_start` | `sbx_hell_tx_start` |
| `o705_hell_tx_stop` | `sbx_hell_tx_stop` |
| `o705_hellt_rx_init` | `sbx_hellt_rx_init` |
| `o705_hellt_rx_lost` | `sbx_hellt_rx_lost` |
| `o705_hellt_rx_push` | `sbx_hellt_rx_push` |
| `o705_hellt_rx_read` | `sbx_hellt_rx_read` |
| `o705_hellt_rx_signal` | `sbx_hellt_rx_signal` |
| `o705_hellt_rx_slip` | `sbx_hellt_rx_slip` |
| `o705_log_add` | `sbx_log_add` |
| `o705_log_clear` | `sbx_log_clear` |
| `o705_log_count` | `sbx_log_count` |
| `o705_log_header` | `sbx_log_header` |
| `o705_log_is_dupe` | `sbx_log_is_dupe` |
| `o705_log_load` | `sbx_log_load` |
| `o705_log_record` | `sbx_log_record` |
| `o705_log_set_call` | `sbx_log_set_call` |
| `o705_log_unique` | `sbx_log_unique` |
| `o705_map_distance_m` | `sbx_map_distance_m` |
| `o705_map_from_screen` | `sbx_map_from_screen` |
| `o705_map_get_view` | `sbx_map_get_view` |
| `o705_map_pan` | `sbx_map_pan` |
| `o705_map_scale_bar` | `sbx_map_scale_bar` |
| `o705_map_set_view` | `sbx_map_set_view` |
| `o705_map_stations` | `sbx_map_stations` |
| `o705_map_to_screen` | `sbx_map_to_screen` |
| `o705_map_zoom_in` | `sbx_map_zoom_in` |
| `o705_map_zoom_out` | `sbx_map_zoom_out` |
| `o705_mapfile_draw` | `sbx_mapfile_draw` |
| `o705_mapfile_open` | `sbx_mapfile_open` |
| `o705_mapfile_pick` | `sbx_mapfile_pick` |
| `o705_radar_format_distance` | `sbx_radar_format_distance` |
| `o705_radar_hit` | `sbx_radar_hit` |
| `o705_radar_items` | `sbx_radar_items` |
| `o705_radar_rings` | `sbx_radar_rings` |
| `o705_radar_scale` | `sbx_radar_scale` |
| `o705_radar_set` | `sbx_radar_set` |
| `o705_radar_set_own` | `sbx_radar_set_own` |
| `o705_radar_zoom_in` | `sbx_radar_zoom_in` |
| `o705_radar_zoom_out` | `sbx_radar_zoom_out` |
| `o705_rtty_default_squelch` | `sbx_rtty_default_squelch` |
| `o705_rtty_rx_init` | `sbx_rtty_rx_init` |
| `o705_rtty_rx_lost` | `sbx_rtty_rx_lost` |
| `o705_rtty_rx_push` | `sbx_rtty_rx_push` |
| `o705_rtty_rx_read` | `sbx_rtty_rx_read` |
| `o705_rtty_rx_set_squelch` | `sbx_rtty_rx_set_squelch` |
| `o705_rtty_rx_set_usos` | `sbx_rtty_rx_set_usos` |
| `o705_rtty_rx_signal` | `sbx_rtty_rx_signal` |
| `o705_rtty_tx_config` | `sbx_rtty_tx_config` |
| `o705_rtty_tx_keep_open` | `sbx_rtty_tx_keep_open` |
| `o705_rtty_tx_queued` | `sbx_rtty_tx_queued` |
| `o705_rtty_tx_sample` | `sbx_rtty_tx_sample` |
| `o705_rtty_tx_send` | `sbx_rtty_tx_send` |
| `o705_rtty_tx_start` | `sbx_rtty_tx_start` |
| `o705_rtty_tx_stop` | `sbx_rtty_tx_stop` |
| `o705_rxmode_bytes` | `sbx_rxmode_bytes` |
| `o705_rxmode_claim` | `sbx_rxmode_claim` |
| `o705_rxmode_owner` | `sbx_rxmode_owner` |
| `o705_rxmode_release` | `sbx_rxmode_release` |
| `o705_sb_reset` | `sbx_sb_reset` |
| `o705_sb_set_params` | `sbx_sb_set_params` |
| `o705_sb_update` | `sbx_sb_update` |
| `o705_sstv_rx_busy` | `sbx_sstv_rx_busy` |
| `o705_sstv_rx_push` | `sbx_sstv_rx_push` |
| `o705_sstv_rx_reset` | `sbx_sstv_rx_reset` |
| `o705_sstv_rx_set` | `sbx_sstv_rx_set` |
| `o705_sstv_seconds` | `sbx_sstv_seconds` |
| `o705_sstv_tx_read` | `sbx_sstv_tx_read` |
| `o705_sstv_tx_start` | `sbx_sstv_tx_start` |
| `o705_webmap_stations_json` | `sbx_webmap_stations_json` |
| `o705_wspr_rx_samples` | `sbx_wspr_rx_samples` |
| `o705_wspr_rx_start` | `sbx_wspr_rx_start` |
| `o705_wspr_seconds_to_start` | `sbx_wspr_seconds_to_start` |
| `o705_wspr_set_message` | `sbx_wspr_set_message` |
| `o705_wspr_set_offset_hz` | `sbx_wspr_set_offset_hz` |
| `o705_wspr_symbol` | `sbx_wspr_symbol` |
| `o705_wspr_symbols_sent` | `sbx_wspr_symbols_sent` |
| `o705_wspr_tx_pending` | `sbx_wspr_tx_pending` |
| `o705_wspr_tx_sample` | `sbx_wspr_tx_sample` |
| `o705_wspr_tx_start` | `sbx_wspr_tx_start` |
| `o705_wspr_tx_stop` | `sbx_wspr_tx_stop` |
| `o705_wsprrx_finish` | `sbx_wsprrx_finish` |
| `o705_wsprrx_push` | `sbx_wsprrx_push` |
| `o705_wsprrx_seconds` | `sbx_wsprrx_seconds` |
| `o705_wsprrx_spot` | `sbx_wsprrx_spot` |
| `o705_wsprrx_start` | `sbx_wsprrx_start` |

## Firmware side, in short

1. Link `libshackbox_modes.a` (new directory and file name) instead of `libopen705_modes.a`.
2. Copy or include `shackbox_*.h` instead of `open705_*.h`.
3. Replace `o705_` with `sbx_` and `O705_` with `SBX_` in every caller,
   including the copied `c/*_mode.c` files.
4. Rebuild the library from this repository (`-p shackbox-ffi`).
