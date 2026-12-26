CC ?= cc
CFLAGS ?= -Os -std=c99 -Wall -Wextra -Werror
SDL_CFLAGS := $(shell pkg-config --cflags sdl2)
SDL_LIBS := $(shell pkg-config --libs sdl2)

all: build/greenlink build/greenlink-catalog build/greenlink-download
build/greenlink: src/provider_order.h
build/greenlink-download: src/provider_http.h

test-providers:
	mkdir -p build
	$(CC) $(CFLAGS) tests/resolver_test.c -o build/resolver-test -lcurl -ljson-c -lcrypto
	./build/resolver-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/library_preferences_test.c -o build/library-preferences-test $(SDL_LIBS) -lSDL2_image -lcurl
	SDL_VIDEODRIVER=dummy ./build/library-preferences-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/provider_fallback_test.c -o build/provider-fallback-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/provider-fallback-test
	$(CC) $(CFLAGS) tests/provider_http_test.c -o build/provider-http-test $$(pkg-config --cflags --libs libavutil)
	./build/provider-http-test

test-native-sdl:
	mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/video_native_sdl_test.c -o build/video-native-sdl-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/video-native-sdl-test

.PHONY: test-providers test-native-sdl

test-text-cursor:
	mkdir -p build
	$(CC) $(CFLAGS) tests/text_cursor_test.c -o build/text-cursor-test
	./build/text-cursor-test

.PHONY: test-text-cursor

test-som-ai-proxy:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_ai_proxy_test.c -o build/som-ai-proxy-test -ldl -lm -lpthread
	./build/som-ai-proxy-test

.PHONY: test-som-ai-proxy

# The standalone SOM Ultimate core (scripts/build-som-core.sh), loaded by a
# minimal Libretro frontend with no FlXtR paths and no backend core.
# SOM_CORE_ROM=/path/turbo.smc also runs the supported ROM (never committed).
test-som-core:
	bash scripts/build-som-core.sh linux-x86_64
	@mkdir -p build
	$(CC) -std=gnu99 -Wall -Wextra -Werror tests/som_core_smoke.c -o build/som-core-smoke -ldl
	./build/som-core-smoke build/som-core/linux-x86_64/som_ultimate_libretro.so
	if [ -n "$(SOM_CORE_ROM)" ]; then ./build/som-core-smoke build/som-core/linux-x86_64/som_ultimate_libretro.so "$(SOM_CORE_ROM)"; fi

.PHONY: test-som-core

test-som-depth-mask:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_depth_mask_test.c -o build/som-depth-mask-test
	./build/som-depth-mask-test

.PHONY: test-som-depth-mask

test-som-graphics:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_graphics_test.c -o build/som-graphics-test
	./build/som-graphics-test
	$(CC) $(CFLAGS) tests/som_graphics_map_test.c -o build/som-graphics-map-test
	./build/som-graphics-map-test
	$(CC) $(CFLAGS) tests/som_graphics_projection_test.c -o build/som-graphics-projection-test
	./build/som-graphics-projection-test

.PHONY: test-som-graphics

test-som-throw-skin:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_throw_skin_test.c -o build/som-throw-skin-test
	./build/som-throw-skin-test

.PHONY: test-som-throw-skin

test-som-ai-player2:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_ai_player2_test.c -o build/som-ai-player2-test
	./build/som-ai-player2-test

.PHONY: test-som-ai-player2

test-som-net-pad:
	@mkdir -p build
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE tests/som_net_pad_test.c -o build/som-net-pad-test
	./build/som-net-pad-test

.PHONY: test-som-net-pad

test-som-intercept:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_intercept_test.c -o build/som-intercept-test
	./build/som-intercept-test

.PHONY: test-som-intercept

test-som-overlay:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_overlay_test.c -o build/som-overlay-test
	./build/som-overlay-test

.PHONY: test-som-overlay

test-som-arena:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_arena_test.c -o build/som-arena-test
	./build/som-arena-test
test-som-camera:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_camera_test.c -o build/som-camera-test
	./build/som-camera-test

.PHONY: test-som-camera

test-som-light:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_light_test.c -o build/som-light-test
	./build/som-light-test

.PHONY: test-som-light

test-som-stealth:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_stealth_test.c -o build/som-stealth-test
	./build/som-stealth-test

.PHONY: test-som-stealth

test-som-monk-rock:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_monk_rock_test.c -o build/som-monk-rock-test
	./build/som-monk-rock-test

test-som-world-objects:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_world_objects_test.c -o build/som-world-objects-test
	./build/som-world-objects-test

test-som-object-actions:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_object_actions_test.c -o build/som-object-actions-test
	./build/som-object-actions-test

test-som-population:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_population_test.c -o build/som-population-test
	./build/som-population-test

test-som-world-e0:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_world_e0_test.c -o build/som-world-e0-test
	./build/som-world-e0-test

.PHONY: test-som-monk-rock test-som-world-objects test-som-object-actions test-som-population test-som-world-e0

test-som-songs:
	@mkdir -p build
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE tests/som_songs_test.c -o build/som-songs-test
	./build/som-songs-test

.PHONY: test-som-songs

test-som-jukebox:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_jukebox_test.c -o build/som-jukebox-test
	./build/som-jukebox-test

.PHONY: test-som-jukebox

test-som-weapon-mask:
	@mkdir -p build
	$(CC) $(CFLAGS) -Wno-unused-function -Isrc tests/som_weapon_mask_test.c -o build/som-weapon-mask-test
	./build/som-weapon-mask-test

.PHONY: test-som-weapon-mask

test-som-weapon-styles:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_weapon_styles_test.c -o build/som-weapon-styles-test
	./build/som-weapon-styles-test

.PHONY: test-som-weapon-styles

test-som-progression:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_progression_test.c -o build/som-progression-test
	./build/som-progression-test

.PHONY: test-som-progression

test-som-combo:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_combo_test.c -o build/som-combo-test
	./build/som-combo-test

.PHONY: test-som-combo

test-som-perks:
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc tests/test_perk_runtime.c -o build/test-perk-runtime
	./build/test-perk-runtime > /dev/null && echo "PASS: perk runtime"
	$(CC) $(CFLAGS) -Isrc tests/test_perk_progression.c -o build/test-perk-progression
	./build/test-perk-progression
	$(CC) $(CFLAGS) -Isrc tests/test_perk_persistence.c -o build/test-perk-persistence
	./build/test-perk-persistence
	$(CC) $(CFLAGS) -Isrc tests/test_perk_menu.c -o build/test-perk-menu
	./build/test-perk-menu
	$(CC) $(CFLAGS) -Isrc tests/test_gear_menu.c -o build/test-gear-menu -lm
	./build/test-gear-menu
	python3 -m unittest tests/test_perk_database.py

.PHONY: test-som-perks

test-som-mentalist:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_mentalist_test.c -o build/som-mentalist-test
	./build/som-mentalist-test

.PHONY: test-som-mentalist

test-som-director:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_director_test.c -o build/som-director-test
	./build/som-director-test

.PHONY: test-som-director

test-som-npc-work:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_npc_work_test.c -o build/som-npc-work-test
	./build/som-npc-work-test

.PHONY: test-som-npc-work

test-som-ecology:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_ecology_test.c -o build/som-ecology-test
	./build/som-ecology-test

.PHONY: test-som-ecology

test-som-saga:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_saga_test.c -o build/som-saga-test
	./build/som-saga-test
	python3 tools/som_saga_writer.py --check

.PHONY: test-som-saga

test-som-state-sections:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_state_sections_test.c -o build/som-state-sections-test
	./build/som-state-sections-test

.PHONY: test-som-state-sections

test-som-mapgen:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_mapgen_test.c -o build/som-mapgen-test
	./build/som-mapgen-test

.PHONY: test-som-mapgen

test-som-general:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_general_test.c -o build/som-general-test
	./build/som-general-test

.PHONY: test-som-general

test-som-enemy-tactics:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_enemy_tactics_test.c -o build/som-enemy-tactics-test
	./build/som-enemy-tactics-test

.PHONY: test-som-enemy-tactics

test-som-armour:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_armour_test.c -o build/som-armour-test
	./build/som-armour-test

.PHONY: test-som-lock-reach
test-som-lock-reach:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_lock_reach_test.c -o build/som-lock-reach-test
	./build/som-lock-reach-test

.PHONY: test-som-armour

test-som-mode-policy:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_mode_policy_test.c -o build/som-mode-policy-test
	./build/som-mode-policy-test

.PHONY: test-som-mode-policy
test-som-raid:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_raid_test.c -o build/som-raid-test
	./build/som-raid-test

.PHONY: test-som-raid

test-som-telekinesis:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_telekinesis_test.c -o build/som-telekinesis-test
	./build/som-telekinesis-test

.PHONY: test-som-telekinesis

test-som-familiar-art:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_familiar_art_test.c -o build/som-familiar-art-test
	./build/som-familiar-art-test

.PHONY: test-som-familiar-art

test-rom-core-category:
	mkdir -p build
	$(CC) $(CFLAGS) tests/rom_core_category_test.c -o build/rom-core-category-test
	./build/rom-core-category-test

.PHONY: test-rom-core-category

test-global-audio:
	mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/global_audio_output_test.c -o build/global-audio-output-test $(SDL_LIBS)
	SDL_AUDIODRIVER=dummy ./build/global-audio-output-test

.PHONY: test-global-audio

test-tv-fantasy:
	mkdir -p build
	$(CC) $(CFLAGS) tests/tv_fantasy_test.c -o build/tv-fantasy-test
	./build/tv-fantasy-test

.PHONY: test-tv-fantasy

test-grouped-tabs:
	mkdir -p build
	$(CC) $(CFLAGS) tests/grouped_library_tabs_test.c -o build/grouped-library-tabs-test
	./build/grouped-library-tabs-test

.PHONY: test-grouped-tabs

test-media-recents:
	mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/media_recents_test.c -o build/media-recents-test $(SDL_LIBS) -lSDL2_image -lcurl
	SDL_VIDEODRIVER=dummy ./build/media-recents-test

.PHONY: test-media-recents

test-music-home:
	mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/music_home_test.c -o build/music-home-test $(SDL_LIBS) -lSDL2_image -lcurl
	SDL_VIDEODRIVER=dummy ./build/music-home-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/music_queue_test.c -o build/music-queue-test $(SDL_LIBS) -lSDL2_image -lcurl
	SDL_VIDEODRIVER=dummy ./build/music-queue-test
	python3 tests/music_test.py

.PHONY: test-music-home
build/greenlink: src/video_download_ui.h src/phone_media.h
build/greenlink: src/favorite_art.h src/favorite_art_ui.h
build/greenlink-catalog: src/favorite_art.h src/favorite_art_worker.h
build/greenlink-download: src/video_download.c src/video_quality.h
	mkdir -p build
	$(CC) $(CFLAGS) src/video_download.c -o $@ $$(pkg-config --cflags --libs libavformat libavcodec libavutil)

test-video-downloads: build/greenlink-download
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/video_download_ui_test.c -o build/video-download-ui-test $(SDL_LIBS) -lSDL2_image -lcurl
	SDL_VIDEODRIVER=dummy ./build/video-download-ui-test
	python3 tests/video_download_test.py

.PHONY: test-video-downloads

test-favorites-art:
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/favorite_art_test.c -o build/favorite-art-test $(SDL_LIBS) -lSDL2_image -lcurl -ljson-c -lcrypto
	./build/favorite-art-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/favorite_art_ui_test.c -o build/favorite-art-ui-test $(SDL_LIBS) -lSDL2_image -lcurl
	SDL_VIDEODRIVER=dummy ./build/favorite-art-ui-test

.PHONY: test-favorites-art
build/greenlink: src/power_activity.h src/usb_setup_ui.h src/mtv_weights_ui.h src/mtv_weights.h
build/greenlink-catalog: src/rom_state_preferences.h src/rom_state_runtime.h
build/greenlink-catalog: src/catalog.c src/rom_cover_preferences.h src/rom_cheat_runtime.h src/series_navigation.h src/response_cache.h src/romsgames.h src/games.h src/game_scaling.h src/rom_core_preferences.h src/core_geometry.h src/vendor/libretro.h src/kissanime.h src/nineanime.h src/animekai.h src/hianime.h src/anime_alternatives.h src/megaplay.h src/archive.h src/tv_catalog.h src/tv_schedule.h src/watch_discovery.h src/tv_runtime.h src/series_label.h src/tv_progress.h src/tv_history.h src/tv_play_history.h src/game_output.h src/browse_filters.h
	mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) src/catalog.c -o $@ $(SDL_LIBS) -lSDL2_image -lcurl -ljson-c -lcrypto
build/greenlink: src/shell.c src/rom_assets_ui.h src/desktop_theme.h src/youtube_video.h src/music_ui.h src/child_process.h src/platform_process.h src/platform_files.h src/platform_paths.h src/platform_net.h src/platform_pipe.h src/api_setup.h src/karaoke_guide.h src/guest_karaoke.h src/phone_features.h src/server_preferences.h src/mtv_preferences.h src/preview_inset.h src/party_questions.h src/wifi_pairing.h src/vendor/qrcodegen.c src/vendor/qrcodegen.h src/font.h src/video_layout.h src/tv_schedule.h src/watch_discovery.h src/tv_runtime.h src/series_label.h src/tv_airing.h src/tv_progress.h src/tv_history.h src/tv_play_history.h src/game_output.h src/settings_tabs.h src/settings_services.h src/rom_core_preferences.h src/game_scaling.h src/browse_filters.h
	mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) src/shell.c -o $@ $(SDL_LIBS) -lSDL2_image -lcurl

test: all
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/tv_test.c -o build/tv-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/tv-test
	$(CC) $(CFLAGS) tests/tv_channel_test.c -o build/tv-channel-test -ljson-c
	./build/tv-channel-test
	$(CC) $(CFLAGS) tests/series_label_test.c -o build/series-label-test
	./build/series-label-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/archive_test.c -o build/archive-test $(SDL_LIBS) -lSDL2_image -lcurl -ljson-c -lcrypto
	./build/archive-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/playback_menu_test.c -o build/playback-menu-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/playback-menu-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/shell_test.c -o build/shell-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/shell-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/auto_server_test.c -o build/auto-server-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/auto-server-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/tv_source_failure_test.c -o build/tv-source-failure-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/tv-source-failure-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/refused_source_test.c -o build/refused-source-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/refused-source-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/library_preferences_test.c -o build/library-preferences-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/library-preferences-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/preview_settings_test.c -o build/preview-settings-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/preview-settings-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/rom_settings_test.c -o build/rom-settings-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/rom-settings-test
	python3 tests/rom_launch_preferences_test.py
	python3 tests/rom_assets_test.py
	python3 tests/state_guard_test.py
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/rom_assets_ui_test.c -o build/rom-assets-ui-test $(SDL_LIBS) -lSDL2_image -lcurl
	SDL_VIDEODRIVER=dummy ./build/rom-assets-ui-test
	$(CC) $(CFLAGS) tests/disk_buffer_test.c -o build/disk-buffer-test $$(pkg-config --cflags --libs libavformat libavcodec libavutil) -lpthread
	./build/disk-buffer-test
	$(CC) $(CFLAGS) tests/subtitle_text_test.c -o build/subtitle-text-test
	./build/subtitle-text-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/kissanime_test.c -o build/kissanime-test $(SDL_LIBS) -lSDL2_image -lcurl -ljson-c -lcrypto
	./build/kissanime-test
	python3 tests/games_test.py
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/rom_routes_test.c -o build/rom-routes-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/rom-routes-test
	python3 tests/rom_library_test.py
	python3 tests/psp_core_test.py
	python3 tests/rom_helper_upgrade_test.py
	python3 tests/playstation_iso_test.py
	python3 tests/catalog_test.py
	python3 tests/update_test.py
	python3 tests/update_package_test.py
	python3 tests/api_setup_test.py
	$(CC) $(CFLAGS) tests/phone_state_test.c -o build/phone-state-test
	./build/phone-state-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/guest_karaoke_test.c -o build/guest-karaoke-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/guest-karaoke-test
	$(CC) $(CFLAGS) tests/karaoke_guide_test.c -o build/karaoke-guide-test
	./build/karaoke-guide-test
	python3 tests/karaoke_guides_test.py
	python3 tests/karaoke_fetch_test.py
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/phone_playback_test.c -o build/phone-playback-test $(SDL_LIBS)
	./build/phone-playback-test
	$(CC) $(CFLAGS) tests/resolver_test.c -o build/resolver-test -lcurl -ljson-c -lcrypto
	./build/resolver-test
	SDL_VIDEODRIVER=dummy ./build/greenlink --screenshot build/preview.bmp

.PHONY: all test

linux:
	bash scripts/build-linux.sh

test-linux:
	python3 tests/linux_update_test.py

.PHONY: linux test-linux

psp:
	bash scripts/build-psp.sh

test-psp:
	bash scripts/test-psp-host.sh

.PHONY: psp test-psp

# Focused launch/performance tests, independent of legacy playback UI fixtures.
test-games: all
	$(CC) $(CFLAGS) tests/child_exec_test.c -o build/child-exec-test
	./build/child-exec-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/shutdown_test.c -o build/shutdown-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/shutdown-test
	python3 tests/games_test.py
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/rom_routes_test.c -o build/rom-routes-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/rom-routes-test
	python3 tests/rom_library_test.py
	python3 tests/psp_core_test.py
	python3 tests/rom_helper_upgrade_test.py
	python3 tests/game_watchdog_test.py
.PHONY: test-games

test-romsgames: all
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/romsgames_test.c -o build/romsgames-test $(SDL_LIBS) -lSDL2_image -lcurl -ljson-c -lcrypto
	./build/romsgames-test
	node --check assets/phone.js
	node tests/romsgames_phone_test.js

.PHONY: test-romsgames

test-response-cache: all
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/response_cache_test.c -o build/response-cache-test $(SDL_LIBS) -lSDL2_image -lcurl -ljson-c -lcrypto
	./build/response-cache-test

.PHONY: test-response-cache

test-series: all
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/series_navigation_test.c -o build/series-navigation-test $(SDL_LIBS) -lSDL2_image -lcurl -ljson-c -lcrypto
	./build/series-navigation-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/next_episode_test.c -o build/next-episode-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/next-episode-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/series_settings_test.c -o build/series-settings-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/series-settings-test

.PHONY: test-series

# Native display scaling and bounded music metadata/worker tests.
test-music-layout: all
	$(CC) $(CFLAGS) tests/hardware_layout_test.c -ldl -o build/hardware-layout-test
	./build/hardware-layout-test
	python3 tests/music_test.py

.PHONY: test-music-layout

# Portable platform foundation and native Windows application.
test-platform:
	bash scripts/test-platform.sh

windows-platform:
	bash scripts/build-windows.sh

test-platform-shell: all
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/platform_shell_test.c -o build/platform-shell-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/platform-shell-test

.PHONY: test-platform windows-platform test-platform-shell

test-desktop-ipc:
	python3 tests/desktop_player_ipc_test.py

.PHONY: test-desktop-ipc

windows:
	python3 scripts/build-windows-app.py

.PHONY: windows

test-som-core-update:
	python3 tests/som_core_test.py

.PHONY: test-som-core-update

test-desktop-cores: all test-som-core-update
	python3 tests/core_manager_test.py
	$(CC) $(CFLAGS) -DFLXTR_DESKTOP $(SDL_CFLAGS) src/catalog.c -o build/desktop-core-catalog $(SDL_LIBS) -lSDL2_image -lcurl -ljson-c -lcrypto
	$(CC) $(CFLAGS) tests/retroarch_fixture.c -o build/retroarch-fixture
	python3 tests/desktop_games_test.py --catalog build/desktop-core-catalog --retroarch build/retroarch-fixture --tools tools

.PHONY: test-desktop-cores

test-rom-menu: all
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/rom_menu_test.c -o build/rom-menu-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/rom-menu-test
	python3 tests/games_test.py
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/rom_routes_test.c -o build/rom-routes-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/rom-routes-test
	python3 tests/rom_library_test.py
	python3 tests/psp_core_test.py
	python3 tests/rom_helper_upgrade_test.py

.PHONY: test-rom-menu

test-settings: all
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/handoff_video_settings_test.c -o build/handoff-video-settings-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/handoff-video-settings-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/settings_tabs_test.c -o build/settings-tabs-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/settings-tabs-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/karaoke_settings_test.c -o build/karaoke-settings-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/karaoke-settings-test
	python3 tests/karaoke_launch_test.py
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/samba_service_test.c -o build/samba-service-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/samba-service-test
	python3 tests/samba_install_test.py

.PHONY: test-settings

test-mtv:
	mkdir -p build
	$(CC) $(CFLAGS) -Isrc tests/mtv_weights_test.c -o build/mtv-weights-test
	./build/mtv-weights-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/mtv_query_test.c -o build/mtv-query-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/mtv-query-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/mtv_weights_ui_test.c -o build/mtv-weights-ui-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/mtv-weights-ui-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/mtv_preload_test.c -o build/mtv-preload-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/mtv-preload-test
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/youtube_recovery_test.c -o build/youtube-recovery-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/youtube-recovery-test

.PHONY: test-mtv

test-power:
	mkdir -p build
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/power_activity_test.c -o build/power-activity-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/power-activity-test
	python3 tests/power_activity_test.py

.PHONY: test-power

test-usb:
	mkdir -p build
	python3 tests/usb_setup_test.py
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/usb_setup_ui_test.c -o build/usb-setup-ui-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/usb-setup-ui-test

.PHONY: test-usb

.PHONY: test-bios-download
test-bios-download: all
	$(CC) $(CFLAGS) $(SDL_CFLAGS) tests/bios_download_test.c -o build/bios-download-test $(SDL_LIBS) -lSDL2_image -lcurl
	./build/bios-download-test
	python3 tests/update_package_test.py

.PHONY: test-som-sprite-atlas
test-som-sprite-atlas:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_sprite_atlas_test.c -o build/som-sprite-atlas-test
	./build/som-sprite-atlas-test

.PHONY: test-som-anatomy
test-som-anatomy:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_anatomy_test.c -o build/som-anatomy-test
	./build/som-anatomy-test

.PHONY: test-som-paths
test-som-paths:
	mkdir -p build
	$(CC) $(CFLAGS) -D_GNU_SOURCE tests/som_paths_test.c -o build/som-paths-test
	./build/som-paths-test

.PHONY: test-som-look
test-som-look:
	mkdir -p build
	python3 tools/som_characters.py compile --check
	python3 tools/som_world.py compile --check
	$(CC) $(CFLAGS) tests/som_look_test.c -o build/som-look-test -lm
	./build/som-look-test

.PHONY: test-som-found-gear test-som-worn test-som-item-menu test-som-online
test-som-item-menu:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_item_menu_test.c -o build/som-item-menu-test
	./build/som-item-menu-test

test-som-online:
	@mkdir -p build
	$(CC) $(CFLAGS) -fsanitize=address,undefined tests/som_online_test.c -o build/som-online-test
	./build/som-online-test

test-som-worn:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_worn_test.c -o build/som-worn-test
	./build/som-worn-test

test-som-found-gear:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_found_gear_test.c -o build/som-found-gear-test -lm
	./build/som-found-gear-test

.PHONY: test-som-creator
test-som-creator:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_creator_test.c -o build/som-creator-test
	./build/som-creator-test


test-som-environment:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_environment_test.c -o build/som-environment-test
	./build/som-environment-test

.PHONY: test-som-environment

test-som-map-clone:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_map_clone_test.c -o build/som-map-clone-test
	./build/som-map-clone-test

.PHONY: test-som-map-clone

test-som-bunshin-deceive:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_bunshin_deceive_test.c -o build/som-bunshin-deceive-test
	./build/som-bunshin-deceive-test

.PHONY: test-som-bunshin-deceive

test-som-enemy-intent:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_enemy_intent_test.c -o build/som-enemy-intent-test
	./build/som-enemy-intent-test

.PHONY: test-som-enemy-intent

test-som-lineage:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_lineage_test.c -o build/som-lineage-test
	./build/som-lineage-test

test-som-gather:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_gather_test.c -o build/som-gather-test
	./build/som-gather-test

test-som-general-discipline:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_general_discipline_test.c -o build/som-general-discipline-test
	./build/som-general-discipline-test

.PHONY: test-som-general-discipline

test-som-enemy-tells:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_enemy_tells_test.c -o build/som-enemy-tells-test
	./build/som-enemy-tells-test

.PHONY: test-som-enemy-tells

test-som-combat-events:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_combat_events_test.c -o build/som-combat-events-test
	./build/som-combat-events-test

.PHONY: test-som-combat-events

test-som-substitution:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_substitution_test.c -o build/som-substitution-test
	./build/som-substitution-test

.PHONY: test-som-substitution

test-som-twin-arsenal:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_twin_arsenal_test.c -o build/som-twin-arsenal-test
	./build/som-twin-arsenal-test

.PHONY: test-som-twin-arsenal

test-som-fencing:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_fencing_test.c -o build/som-fencing-test
	./build/som-fencing-test

.PHONY: test-som-fencing

.PHONY: test-som-render-policy
test-som-render-policy:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_render_policy_test.c -o build/som-render-policy-test
	./build/som-render-policy-test

.PHONY: test-som-shadow-record
test-som-shadow-record:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_shadow_record_test.c -o build/som-shadow-record-test -lm
	./build/som-shadow-record-test

.PHONY: test-som-parley
test-som-parley:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_parley_test.c -o build/som-parley-test
	./build/som-parley-test

.PHONY: test-som-native-hud
test-som-native-hud:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_native_hud_test.c -o build/som-native-hud-test
	./build/som-native-hud-test

.PHONY: test-som-expedition
test-som-expedition:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_expedition_test.c -o build/som-expedition-test
	./build/som-expedition-test

.PHONY: test-som-arena-hub
test-som-arena-hub:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_arena_hub_test.c -o build/som-arena-hub-test
	./build/som-arena-hub-test

.PHONY: test-som-folk
test-som-folk:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_folk_test.c -o build/som-folk-test -lm
	./build/som-folk-test

.PHONY: test-som-society
test-som-npc-look:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_character_test.c -o build/som-character-test -lm
	./build/som-character-test
.PHONY: test-som-npc-look
test-som-society:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_society_test.c -o build/som-society-test -lm
	./build/som-society-test

.PHONY: test-som-second-wind
test-som-second-wind:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_second_wind_test.c -o build/som-second-wind-test
	./build/som-second-wind-test

.PHONY: test-som-cleric
test-som-cleric:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_cleric_test.c -o build/som-cleric-test
	./build/som-cleric-test

.PHONY: test-som-lab-pilot
test-som-lab-pilot:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_lab_pilot_test.c -o build/som-lab-pilot-test
	./build/som-lab-pilot-test

.PHONY: test-som-spy
test-som-spy:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_spy_test.c -o build/som-spy-test
	./build/som-spy-test

.PHONY: test-som-intrigue
test-som-intrigue:
	mkdir -p build
	$(CC) $(CFLAGS) -O2 -D_POSIX_C_SOURCE=200809L -Isrc tests/som_intrigue_test.c -o build/som-intrigue-test -lm
	./build/som-intrigue-test 60

.PHONY: test-som-grand-arena bench-som-grand-arena
test-som-grand-arena:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_grand_arena_test.c -o build/som-grand-arena-test
	./build/som-grand-arena-test
bench-som-grand-arena: test-som-grand-arena
	./build/som-grand-arena-test bench

.PHONY: test-som-biome
test-som-biome:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_biome_test.c -o build/som-biome-test
	./build/som-biome-test

.PHONY: test-som-text-box
test-som-text-box:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_text_box_test.c -o build/som-text-box-test
	./build/som-text-box-test

.PHONY: test-som-shadow-town
test-som-shadow-town:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_shadow_town_test.c -o build/som-shadow-town-test -lm
	./build/som-shadow-town-test

.PHONY: test-som-shadow-agents
test-som-shadow-agents:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_shadow_agents_test.c -o build/som-shadow-agents-test
	./build/som-shadow-agents-test

test-som-manaplay:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_manaplay_test.c -o build/som-manaplay-test -lm
	./build/som-manaplay-test

.PHONY: test-som-manaplay

.PHONY: test-som-banter
test-som-banter:
	mkdir -p build
	$(CC) $(CFLAGS) tests/som_banter_test.c -o build/som-banter-test
	./build/som-banter-test

.PHONY: test-som-native-town
test-som-native-town:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_native_town_test.c -o build/som-native-town-test
	./build/som-native-town-test

.PHONY: test-som-goods test-som-tandem test-som-fast-tiles
test-som-fast-tiles:
	@mkdir -p build
	sed -n '/^+++ b\/source\/flxtr_fast_tiles.h/,/^--- /{/^+[^+]/s/^+//p;/^+$$/s/^+//p}' patches/snes9x2005-flxtr-*-fast-tiles.patch > build/flxtr_fast_tiles.h
	$(CC) $(CFLAGS) -O2 tests/som_fast_tiles_test.c -o build/som-fast-tiles-test -lm
	./build/som-fast-tiles-test

test-som-goods:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_goods_test.c -o build/som-goods-test
	./build/som-goods-test

test-som-tandem:
	@mkdir -p build
	$(CC) $(CFLAGS) tests/som_tandem_test.c -o build/som-tandem-test
	./build/som-tandem-test
	$(CC) $(CFLAGS) tests/som_scene_test.c -o build/som-scene-test
	./build/som-scene-test
