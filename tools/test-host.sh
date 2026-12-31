#!/usr/bin/env bash
set -euo pipefail
base="$(cd "$(dirname "$0")/.." && pwd)"
out="$base/build/tests"
mkdir -p "$out"
src="$base/native"
cd "$src"
python3 -B supralink/test_footer_layout.py
python3 -B supralink/test_rhmi_art.py
python3 -B supralink/test_tire_menu.py
python3 -B supralink/test_limit_menu.py
python3 -B supralink/test_shift_menu.py
python3 -B supralink/test_bar_menu.py
python3 -B supralink/test_value_menu.py
python3 -B supralink/test_peak_menu.py
python3 -B supralink/test_option_order.py
python3 -B supralink/test_ignition_art.py
python3 -B supralink/test_oil_cooling_art.py
python3 -B supralink/test_g_meter_art.py
python3 -B supralink/test_footer_icons.py
python3 -B supralink/test_stats_art.py
python3 -B supralink/test_notice_art.py
python3 -B supralink/test_stats_menu.py
python3 -B supralink/test_stats_footer.py
python3 -B supralink/test_trackday_tokens.py
python3 -B supralink/test_trackday_art.py
python3 -B supralink/test_trackday_menu.py
python3 -B supralink/test_mhd_menu.py
python3 -B supralink/test_bm3_menu.py
python3 -B supralink/test_mg_menu.py
flags=(-O2 -std=c99 -Wall -Wextra -Werror)
cc "${flags[@]}" -pthread -DMOST_HOST -Isrc -Itests tests/test_dsi_stop.c tests/fake_dsi.c src/most/dsi_bind.c src/most/dsi_client.c -o "$out/test-dsi-stop"
"$out/test-dsi-stop"
collector=(supralink/collector.c supralink/factory_tire_worker.c supralink/mhd_maps_worker.c supralink/exhaust_flap_worker.c supralink/bootmod3_suite_worker.c supralink/mg_flasher_worker.c)
transport=(src/gauge_core.c src/diag_link.c src/most/*.c tests/fake_most_env.c tests/fake_dsi.c tests/fake_dme.c)
cc "${flags[@]}" -pthread -DMOST_HOST -Isrc -Itests "${collector[@]}" "${transport[@]}" -lm -o "$out/host-worker"
cc "${flags[@]}" supralink/test_factory_tires.c -o "$out/test-factory-tires"
"$out/test-factory-tires"
cc "${flags[@]}" -pthread -DMOST_HOST -Isrc -Itests tests/gateway_reader.c "${transport[@]}" -lm -o "$out/gateway-reader"
cc "${flags[@]}" -pthread -DMOST_HOST -DSUPRALINK_INSTALLER_GATEWAY -DSUPRALINK_BSD_IFADDRS -Isrc -Itests \
    "${collector[@]}" "${transport[@]}" tests/enet_offline.c \
    -Wl,--wrap=connect,--wrap=sendto,--wrap=recvfrom,--wrap=fopen,--wrap=bind,--wrap=getifaddrs,--wrap=freeifaddrs -lm -o "$out/enet-offline"
python3 -Bu supralink/test_enet_discovery.py "$out/enet-offline"
python3 -Bu supralink/test_gateway_handoff.py "$out/host-worker" "$out/gateway-reader"
python3 -Bu supralink/test_most_fallback.py "$out/host-worker"
for cost in 5 10 20 50 100 150 200 300; do
    python3 -Bu supralink/test_most_cadence.py --reply-ms "$cost"
    python3 -Bu supralink/test_most_cadence.py --single-only --reply-ms "$cost"
done
python3 -Bu supralink/test_most_ignition.py
python3 -Bu supralink/test_hsfz_ignition.py "$out/host-worker"
python3 -Bu supralink/test_mhd_worker.py "$out/host-worker"
python3 -Bu supralink/test_bm3_worker.py "$out/host-worker"
python3 -Bu supralink/test_mg_worker.py "$out/host-worker"
python3 -Bu supralink/test_replay.py "$out/host-worker"
python3 -Bu supralink/test_latency.py "$out/host-worker"
python3 -Bu supralink/test_latency.py "$out/host-worker" --single-only --reply-ms 20
python3 -Bu supralink/test_latency.py "$out/host-worker" --check-group-costs
python3 -Bu supralink/test_drive_watch.py "$out/host-worker"
cc "${flags[@]}" -I"$base/assets/generated" supralink/test_dashboard.c -o "$out/test-dashboard"
"$out/test-dashboard"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror -I"$base/assets/generated" supralink/test_tire_settings.cpp -o "$out/test-tire-settings"
"$out/test-tire-settings"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror -I"$base/assets/generated" supralink/test_tire_editor.cpp -o "$out/test-tire-editor"
"$out/test-tire-editor"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror -I"$base/assets/generated" supralink/test_limit_settings.cpp -o "$out/test-limit-settings"
"$out/test-limit-settings"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_shift_points.cpp -o "$out/test-shift-points"
"$out/test-shift-points"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_bar_colors.cpp -o "$out/test-bar-colors"
"$out/test-bar-colors"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_value_display.cpp -o "$out/test-value-display"
"$out/test-value-display"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_font_style.cpp -o "$out/test-font-style"
"$out/test-font-style"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_drive_watch.cpp -o "$out/test-drive-watch"
"$out/test-drive-watch"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_full_load.cpp -o "$out/test-full-load"
"$out/test-full-load"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror -I"$base/assets/generated" supralink/test_readout.cpp -lz -o "$out/test-readout"
"$out/test-readout"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror -I"$base/assets/generated" supralink/test_boost_arc.cpp -lz -o "$out/test-boost-arc"
"$out/test-boost-arc"
c++ -std=c++17 -Wall -Wextra -Werror -pthread supralink/test_cds_pedals.cpp -o "$out/test-cds"
"$out/test-cds"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_g_meter.cpp -o "$out/test-g-meter"
"$out/test-g-meter"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_reading_hold.cpp -o "$out/test-reading-hold"
"$out/test-reading-hold"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror -I../assets/generated supralink/test_trackday_values.cpp -o "$out/test-trackday-values"
"$out/test-trackday-values"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror -I../assets/generated supralink/test_g_trace.cpp -o "$out/test-g-trace"
"$out/test-g-trace"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_tuning.cpp -o "$out/test-tuning"
(cd "$out" && ./test-tuning)
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_mhd_view.cpp -o "$out/test-mhd-view"
"$out/test-mhd-view"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_bm3_view.cpp -o "$out/test-bm3-view"
"$out/test-bm3-view"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_mg_view.cpp -o "$out/test-mg-view"
"$out/test-mg-view"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_worker_process.cpp -o "$out/test-worker-process"
"$out/test-worker-process"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror supralink/test_head_unit_stats.cpp -o "$out/test-head-unit-stats"
"$out/test-head-unit-stats"
c++ -std=gnu++98 -O2 -Wall -Wextra -Werror -I"$base/assets/generated" supralink/test_topics.cpp -lz -o "$out/test-topics"
(cd "$out" && ./test-topics)
mkdir -p "$out/SupraLink"
cp "$base/installer/payload/SupraLink"/{SupraLink.xml,SupraLink_ALL_Images.zip} "$out/SupraLink/"
python3 -B supralink/footer_icons.py --image-database "$out/SupraLink/SupraLink_ALL_Images.zip"
python3 -B supralink/fullscreen_art.py "$out/SupraLink" "$out/fullscreen_atlas.inc"
c++ -std=c++17 -O2 -Wall -Wextra -Werror -I"$out" -I"$base/assets/generated" supralink/test_fullscreen.cpp -lz -o "$out/test-fullscreen"
"$out/test-fullscreen"
c++ -std=c++17 -O2 -Wall -Wextra -Werror -I"$out" -I"$base/assets/generated" supralink/test_peak_markers.cpp -lz -o "$out/test-peak-markers"
"$out/test-peak-markers"
