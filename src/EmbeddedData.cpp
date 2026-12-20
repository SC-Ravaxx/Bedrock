#include "EmbeddedData.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace SCMiner {

bool embeddedResource(const std::string& name, const unsigned char** data, size_t* size) {
    const std::wstring wide(name.begin(), name.end());   // the names are plain ASCII
    HRSRC res = FindResourceW(nullptr, wide.c_str(), MAKEINTRESOURCEW(10) /*RT_RCDATA*/);
    if (!res) return false;
    HGLOBAL handle = LoadResource(nullptr, res);
    if (!handle) return false;
    *data = static_cast<const unsigned char*>(LockResource(handle));
    *size = SizeofResource(nullptr, res);
    return *data != nullptr && *size > 0;
}

}  // namespace SCMiner

#else

// The files are assembled straight into the binary. BEDROCK_RES_DIR and
// BEDROCK_TESTS_DIR come from CMake as absolute paths, so the assembler
// finds them whatever the build directory is; the list mirrors
// resources/bedrock.rc entry for entry, so both platforms carry the same.
#include <cstring>

#define BEDROCK_BLOB(sym, file)                                            \
    __asm__(".pushsection .rodata, \"a\", @progbits\n"                    \
            ".balign 16\n"                                                \
            ".global " #sym "_start\n" #sym "_start:\n"                    \
            ".incbin \"" file "\"\n"                                       \
            ".global " #sym "_end\n" #sym "_end:\n"                        \
            ".byte 0\n"                                                    \
            ".popsection\n");                                              \
    extern "C" const unsigned char sym##_start[], sym##_end[];

BEDROCK_BLOB(bedrock_blob_glyphs, BEDROCK_RES_DIR "/glyphs.bin")
BEDROCK_BLOB(bedrock_blob_glyphs_mfd, BEDROCK_RES_DIR "/glyphs_mfd.bin")
BEDROCK_BLOB(bedrock_blob_textline_model, BEDROCK_RES_DIR "/textline.onnx")
BEDROCK_BLOB(bedrock_blob_textline_keys, BEDROCK_RES_DIR "/textline_keys.txt")
BEDROCK_BLOB(bedrock_blob_textline_model_five, BEDROCK_RES_DIR "/textline_five.onnx")
BEDROCK_BLOB(bedrock_blob_panel_finder_model, BEDROCK_RES_DIR "/panel_finder.onnx")
BEDROCK_BLOB(bedrock_blob_selftest_prospector, BEDROCK_TESTS_DIR "/scanpanel/panel_prospector_1440.png")
BEDROCK_BLOB(bedrock_blob_selftest_mole, BEDROCK_TESTS_DIR "/scanpanel/panel_mole_cockpit_1440.png")
BEDROCK_BLOB(bedrock_blob_selftest_panel_1080, BEDROCK_TESTS_DIR "/scanpanel/scan_panel_1080_region.png")
BEDROCK_BLOB(bedrock_blob_selftest_turret, BEDROCK_TESTS_DIR "/scanpanel/panel_turret_stileron.png")
BEDROCK_BLOB(bedrock_blob_selftest_turret_volume, BEDROCK_TESTS_DIR "/scanpanel/panel_turret_copper.png")
BEDROCK_BLOB(bedrock_blob_selftest_turret_milli, BEDROCK_TESTS_DIR "/scanpanel/panel_turret_milli.png")
BEDROCK_BLOB(bedrock_blob_selftest_turret_4103, BEDROCK_TESTS_DIR "/scanpanel/panel_turret_4103.png")
BEDROCK_BLOB(bedrock_blob_selftest_prospector_4103, BEDROCK_TESTS_DIR "/scanpanel/panel_prospector_4103.png")
BEDROCK_BLOB(bedrock_blob_selftest_pilot_4103, BEDROCK_TESTS_DIR "/scanpanel/panel_pilot_4103.png")
BEDROCK_BLOB(bedrock_blob_selftest_pilot_4103_hdr, BEDROCK_TESTS_DIR "/scanpanel/panel_pilot_4103_hdr.png")
BEDROCK_BLOB(bedrock_blob_selftest_golem_hdr, BEDROCK_TESTS_DIR "/scanpanel/panel_golem_hdr.png")
BEDROCK_BLOB(bedrock_blob_selftest_prospector_short, BEDROCK_TESTS_DIR "/scanpanel/panel_prospector_short_hdr.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_golem, BEDROCK_TESTS_DIR "/scanpanel/panel5_golem.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_mole, BEDROCK_TESTS_DIR "/scanpanel/panel5_mole_pilot.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_turret, BEDROCK_TESTS_DIR "/scanpanel/panel5_turret.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_turret_1218, BEDROCK_TESTS_DIR "/scanpanel/panel5_turret_1218.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_turret_short, BEDROCK_TESTS_DIR "/scanpanel/panel5_turret_short.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_torite, BEDROCK_TESTS_DIR "/scanpanel/panel5_torite.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_golem_app, BEDROCK_TESTS_DIR "/scanpanel/panel5_golem_app.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_mole_811, BEDROCK_TESTS_DIR "/scanpanel/panel5_mole_075811.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_mole_812, BEDROCK_TESTS_DIR "/scanpanel/panel5_mole_075812.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_hyun, BEDROCK_TESTS_DIR "/scanpanel/panel5_hyun_ground.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_hyun_bright, BEDROCK_TESTS_DIR "/scanpanel/panel5_hyun_bright.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_prospector_sand, BEDROCK_TESTS_DIR "/scanpanel/panel5_prospector_sand.png")
BEDROCK_BLOB(bedrock_blob_selftest_golem, BEDROCK_TESTS_DIR "/scanpanel/panel_golem_long_1440.png")
BEDROCK_BLOB(bedrock_blob_selftest_loadout, BEDROCK_TESTS_DIR "/scanpanel/loadout_prospector_1440.jpg")
BEDROCK_BLOB(bedrock_blob_selftest_loadout_4103, BEDROCK_TESTS_DIR "/scanpanel/loadout_prospector_4103.png")
BEDROCK_BLOB(bedrock_blob_selftest_loadout_golem_4103, BEDROCK_TESTS_DIR "/scanpanel/loadout_golem_4103.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge_prospector, BEDROCK_TESTS_DIR "/scanpanel/gauge_prospector_27.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge_prospector_43, BEDROCK_TESTS_DIR "/scanpanel/gauge_prospector_43.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge_prospector_live, BEDROCK_TESTS_DIR "/scanpanel/gauge_prospector_live12.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge_turret, BEDROCK_TESTS_DIR "/scanpanel/gauge_turret_16.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge_golem, BEDROCK_TESTS_DIR "/scanpanel/gauge_golem_33.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge_golem_78, BEDROCK_TESTS_DIR "/scanpanel/gauge_golem_78.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge_golem_118, BEDROCK_TESTS_DIR "/scanpanel/gauge_golem_118.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge5_golem_260, BEDROCK_TESTS_DIR "/scanpanel/gauge5_golem_260_hdr.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge5_golem_279, BEDROCK_TESTS_DIR "/scanpanel/gauge5_golem_279.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge5_golem_288, BEDROCK_TESTS_DIR "/scanpanel/gauge5_golem_288_unsure.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge5_turret_250, BEDROCK_TESTS_DIR "/scanpanel/gauge5_turret_250_hdr.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge5_turret_41, BEDROCK_TESTS_DIR "/scanpanel/gauge5_turret_41.png")
BEDROCK_BLOB(bedrock_blob_selftest_gauge5_turret_365, BEDROCK_TESTS_DIR "/scanpanel/gauge5_turret_365.png")
BEDROCK_BLOB(bedrock_blob_selftest_turret_hofstede, BEDROCK_TESTS_DIR "/scanpanel/turret_laser_hofstede.png")
BEDROCK_BLOB(bedrock_blob_selftest_turret_helix, BEDROCK_TESTS_DIR "/scanpanel/turret_laser_helix.png")
BEDROCK_BLOB(bedrock_blob_selftest_turret_helix_sand, BEDROCK_TESTS_DIR "/scanpanel/turret_laser_helix_sand.jpg")
BEDROCK_BLOB(bedrock_blob_selftest_turret_five_high, BEDROCK_TESTS_DIR "/scanpanel/turret_laser_five_high.png")
BEDROCK_BLOB(bedrock_blob_selftest_turret_five_low, BEDROCK_TESTS_DIR "/scanpanel/turret_laser_five_low.png")
BEDROCK_BLOB(bedrock_blob_selftest_loadout_turret_five, BEDROCK_TESTS_DIR "/scanpanel/loadout_turret_five.png")
BEDROCK_BLOB(bedrock_blob_selftest_loadout_golem_five, BEDROCK_TESTS_DIR "/scanpanel/loadout_golem_five.png")
BEDROCK_BLOB(bedrock_blob_selftest_loadout_prospector_five, BEDROCK_TESTS_DIR "/scanpanel/loadout_prospector_five.png")
BEDROCK_BLOB(bedrock_blob_selftest_loadout_golem_five_rocks, BEDROCK_TESTS_DIR "/scanpanel/loadout_golem_five_rocks.png")
BEDROCK_BLOB(bedrock_blob_selftest_marker_lamp, BEDROCK_TESTS_DIR "/lamp_marker_3170.png")
BEDROCK_BLOB(bedrock_blob_selftest_marker_mfd, BEDROCK_TESTS_DIR "/mfd_marker_15420.png")
BEDROCK_BLOB(bedrock_blob_selftest_marker_canopy, BEDROCK_TESTS_DIR "/canopy_marker_60000.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_queue, BEDROCK_TESTS_DIR "/five_queue_100000.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_tag, BEDROCK_TESTS_DIR "/five_tag_290m.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_marker_22000, BEDROCK_TESTS_DIR "/five_marker_22000.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_marker_6000, BEDROCK_TESTS_DIR "/five_marker_6000.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_queue_cut, BEDROCK_TESTS_DIR "/five_queue_cut_100000.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_marker_7200, BEDROCK_TESTS_DIR "/five_marker_7200_stop.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_marker_17080, BEDROCK_TESTS_DIR "/five_marker_17080_stop.png")
BEDROCK_BLOB(bedrock_blob_selftest_label_far_reading, BEDROCK_TESTS_DIR "/label_far_1920_reading.png")
BEDROCK_BLOB(bedrock_blob_selftest_label_far_ridge, BEDROCK_TESTS_DIR "/label_far_1920_ridge.png")
BEDROCK_BLOB(bedrock_blob_selftest_label_far_gone, BEDROCK_TESTS_DIR "/label_far_1920_gone.png")
BEDROCK_BLOB(bedrock_blob_selftest_label_far_figures_reading, BEDROCK_TESTS_DIR "/label_far_1920_figures_reading.png")
BEDROCK_BLOB(bedrock_blob_selftest_label_far_figures_slope, BEDROCK_TESTS_DIR "/label_far_1920_figures_slope.png")
BEDROCK_BLOB(bedrock_blob_selftest_readouts_nav, BEDROCK_TESTS_DIR "/ship_readouts_nav.png")
BEDROCK_BLOB(bedrock_blob_selftest_readouts_radar, BEDROCK_TESTS_DIR "/ship_readouts_radar.png")
BEDROCK_BLOB(bedrock_blob_selftest_readouts_marker_2000, BEDROCK_TESTS_DIR "/ship_readouts_marker_2000.png")
BEDROCK_BLOB(bedrock_blob_selftest_readouts_marker_specks, BEDROCK_TESTS_DIR "/ship_readouts_marker_specks.png")
BEDROCK_BLOB(bedrock_blob_selftest_readouts_marker_tape, BEDROCK_TESTS_DIR "/ship_readouts_marker_tape.png")
BEDROCK_BLOB(bedrock_blob_selftest_ui_text_tooltip, BEDROCK_TESTS_DIR "/ui_text_tooltip_150000.png")
BEDROCK_BLOB(bedrock_blob_selftest_ui_text_counter, BEDROCK_TESTS_DIR "/ui_text_counter_8000.png")
BEDROCK_BLOB(bedrock_blob_selftest_ui_text_price, BEDROCK_TESTS_DIR "/ui_text_price_248.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_thin_one_mass51, BEDROCK_TESTS_DIR "/five_thin_one_mass51.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_thin_one_inst1060, BEDROCK_TESTS_DIR "/five_thin_one_inst1060.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_thin_one_inst1131, BEDROCK_TESTS_DIR "/five_thin_one_inst1131.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_thin_one_mass171, BEDROCK_TESTS_DIR "/five_thin_one_mass171.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_thin_one_mass171_glint, BEDROCK_TESTS_DIR "/five_thin_one_mass171_glint.png")
BEDROCK_BLOB(bedrock_blob_selftest_five_thin_one_mass166, BEDROCK_TESTS_DIR "/five_thin_one_mass166.png")
BEDROCK_BLOB(bedrock_blob_selftest_datarunner_buy, BEDROCK_TESTS_DIR "/datarunner/buy_cards_1080.png")
BEDROCK_BLOB(bedrock_blob_selftest_datarunner_buy_two_lines, BEDROCK_TESTS_DIR "/datarunner/buy_card_two_lines_1080.png")
BEDROCK_BLOB(bedrock_blob_selftest_datarunner_lmv_long_name, BEDROCK_TESTS_DIR "/datarunner/lmv_long_name_1440.png")
BEDROCK_BLOB(bedrock_blob_selftest_datarunner_buy_compact, BEDROCK_TESTS_DIR "/datarunner/buy_compact_1440.png")
BEDROCK_BLOB(bedrock_blob_selftest_fabricator_ptu, BEDROCK_TESTS_DIR "/fabricator/ptu_tooltips.png")
BEDROCK_BLOB(bedrock_blob_selftest_fabricator_live, BEDROCK_TESTS_DIR "/fabricator/live_tooltips.png")
BEDROCK_BLOB(bedrock_blob_selftest_fabricator_lists, BEDROCK_TESTS_DIR "/fabricator/lists.png")
BEDROCK_BLOB(bedrock_blob_selftest_fabricator_transplants, BEDROCK_TESTS_DIR "/fabricator/transplants.png")
BEDROCK_BLOB(bedrock_blob_selftest_fabricator_dark, BEDROCK_TESTS_DIR "/fabricator/dark_room.png")
BEDROCK_BLOB(bedrock_blob_selftest_fabricator_tiles, BEDROCK_TESTS_DIR "/fabricator/ptu_tiles.png")
BEDROCK_BLOB(bedrock_blob_selftest_fabricator_ships, BEDROCK_TESTS_DIR "/fabricator/ships.png")
// ...and the one thing bedrock.rc carries as an ICON rather than RCDATA:
// the window's icon, which Windows loads through LoadImage and the Linux
// window asks for by this name
BEDROCK_BLOB(bedrock_blob_appicon, BEDROCK_RES_DIR "/icon_256.png")
BEDROCK_BLOB(bedrock_blob_news_2_5, BEDROCK_RES_DIR "/news_2_5.jpg")
BEDROCK_BLOB(bedrock_blob_uex_powered, BEDROCK_RES_DIR "/uex_powered.png")
BEDROCK_BLOB(bedrock_blob_tour_telemetry, BEDROCK_RES_DIR "/tour_telemetry.png")
BEDROCK_BLOB(bedrock_blob_tour_launcher, BEDROCK_RES_DIR "/tour_launcher.png")
BEDROCK_BLOB(bedrock_blob_tour_wallet, BEDROCK_RES_DIR "/tour_wallet.png")
BEDROCK_BLOB(bedrock_blob_tour_missions, BEDROCK_RES_DIR "/tour_missions.png")
BEDROCK_BLOB(bedrock_blob_tour_hauling, BEDROCK_RES_DIR "/tour_hauling.png")
BEDROCK_BLOB(bedrock_blob_tour_sidebar, BEDROCK_RES_DIR "/tour_sidebar.png")
BEDROCK_BLOB(bedrock_blob_tour_uex, BEDROCK_RES_DIR "/tour_uex.png")
BEDROCK_BLOB(bedrock_blob_tour_community, BEDROCK_RES_DIR "/tour_community.png")
BEDROCK_BLOB(bedrock_blob_tour_fabricator, BEDROCK_RES_DIR "/tour_fabricator.png")
BEDROCK_BLOB(bedrock_blob_tour_languages, BEDROCK_RES_DIR "/tour_languages.png")
BEDROCK_BLOB(bedrock_blob_intro_terminal, BEDROCK_RES_DIR "/intro_terminal.jpg")
BEDROCK_BLOB(bedrock_blob_intro_row, BEDROCK_RES_DIR "/intro_row.png")
// ...and the faces the layout was measured in, or their metric twins: the
// window is laid out in Segoe UI and sets its figures in Bahnschrift, and
// neither is on a Linux machine. Selawik is Microsoft's own open Segoe UI
// stand-in (same metrics, SIL OFL); D-DIN is the DIN face Bahnschrift is
// (Datto, SIL OFL). Registered at start by the shim - see
// bedrock_shim::registerFonts - so the 61 MeasureString layouts come out
// where they do on Windows. Licences beside them in resources/fonts.
BEDROCK_BLOB(bedrock_blob_font_selawik, BEDROCK_RES_DIR "/fonts/selawk.ttf")
BEDROCK_BLOB(bedrock_blob_font_selawik_bold, BEDROCK_RES_DIR "/fonts/selawkb.ttf")
BEDROCK_BLOB(bedrock_blob_font_selawik_semibold, BEDROCK_RES_DIR "/fonts/selawksb.ttf")
BEDROCK_BLOB(bedrock_blob_font_selawik_light, BEDROCK_RES_DIR "/fonts/selawkl.ttf")
BEDROCK_BLOB(bedrock_blob_font_ddin, BEDROCK_RES_DIR "/fonts/D-DIN.ttf")
BEDROCK_BLOB(bedrock_blob_font_ddin_bold, BEDROCK_RES_DIR "/fonts/D-DIN-Bold.ttf")
BEDROCK_BLOB(bedrock_blob_font_ddin_condensed, BEDROCK_RES_DIR "/fonts/D-DINCondensed.ttf")
BEDROCK_BLOB(bedrock_blob_font_ddin_condensed_bold, BEDROCK_RES_DIR "/fonts/D-DINCondensed-Bold.ttf")

namespace SCMiner {

bool embeddedResource(const std::string& name, const unsigned char** data, size_t* size) {
    struct Entry { const char* name; const unsigned char* start; const unsigned char* end; };
    static const Entry table[] = {
        {"GLYPHS", bedrock_blob_glyphs_start, bedrock_blob_glyphs_end},
        {"GLYPHS_MFD", bedrock_blob_glyphs_mfd_start, bedrock_blob_glyphs_mfd_end},
        {"TEXTLINE_MODEL", bedrock_blob_textline_model_start, bedrock_blob_textline_model_end},
        {"TEXTLINE_KEYS", bedrock_blob_textline_keys_start, bedrock_blob_textline_keys_end},
        {"TEXTLINE_MODEL_FIVE", bedrock_blob_textline_model_five_start, bedrock_blob_textline_model_five_end},
        {"PANEL_FINDER_MODEL", bedrock_blob_panel_finder_model_start, bedrock_blob_panel_finder_model_end},
        {"SELFTEST_PROSPECTOR", bedrock_blob_selftest_prospector_start, bedrock_blob_selftest_prospector_end},
        {"SELFTEST_MOLE", bedrock_blob_selftest_mole_start, bedrock_blob_selftest_mole_end},
        {"SELFTEST_PANEL_1080", bedrock_blob_selftest_panel_1080_start, bedrock_blob_selftest_panel_1080_end},
        {"SELFTEST_TURRET", bedrock_blob_selftest_turret_start, bedrock_blob_selftest_turret_end},
        {"SELFTEST_TURRET_VOLUME", bedrock_blob_selftest_turret_volume_start,
         bedrock_blob_selftest_turret_volume_end},
        {"SELFTEST_TURRET_MILLI", bedrock_blob_selftest_turret_milli_start,
         bedrock_blob_selftest_turret_milli_end},
        {"SELFTEST_TURRET_4103", bedrock_blob_selftest_turret_4103_start, bedrock_blob_selftest_turret_4103_end},
        {"SELFTEST_PROSPECTOR_4103", bedrock_blob_selftest_prospector_4103_start,
         bedrock_blob_selftest_prospector_4103_end},
        {"SELFTEST_PILOT_4103", bedrock_blob_selftest_pilot_4103_start, bedrock_blob_selftest_pilot_4103_end},
        {"SELFTEST_PILOT_4103_HDR", bedrock_blob_selftest_pilot_4103_hdr_start, bedrock_blob_selftest_pilot_4103_hdr_end},
        {"SELFTEST_GOLEM_HDR", bedrock_blob_selftest_golem_hdr_start, bedrock_blob_selftest_golem_hdr_end},
        {"SELFTEST_PROSPECTOR_SHORT", bedrock_blob_selftest_prospector_short_start,
         bedrock_blob_selftest_prospector_short_end},
        {"SELFTEST_FIVE_GOLEM", bedrock_blob_selftest_five_golem_start, bedrock_blob_selftest_five_golem_end},
        {"SELFTEST_FIVE_MOLE", bedrock_blob_selftest_five_mole_start, bedrock_blob_selftest_five_mole_end},
        {"SELFTEST_FIVE_TURRET", bedrock_blob_selftest_five_turret_start, bedrock_blob_selftest_five_turret_end},
        {"SELFTEST_FIVE_TURRET_1218", bedrock_blob_selftest_five_turret_1218_start,
         bedrock_blob_selftest_five_turret_1218_end},
        {"SELFTEST_FIVE_TURRET_SHORT", bedrock_blob_selftest_five_turret_short_start,
         bedrock_blob_selftest_five_turret_short_end},
        {"SELFTEST_FIVE_TORITE", bedrock_blob_selftest_five_torite_start, bedrock_blob_selftest_five_torite_end},
        {"SELFTEST_FIVE_GOLEM_APP", bedrock_blob_selftest_five_golem_app_start,
         bedrock_blob_selftest_five_golem_app_end},
        {"SELFTEST_FIVE_MOLE_811", bedrock_blob_selftest_five_mole_811_start, bedrock_blob_selftest_five_mole_811_end},
        {"SELFTEST_FIVE_MOLE_812", bedrock_blob_selftest_five_mole_812_start, bedrock_blob_selftest_five_mole_812_end},
        {"SELFTEST_FIVE_HYUN", bedrock_blob_selftest_five_hyun_start, bedrock_blob_selftest_five_hyun_end},
        {"SELFTEST_FIVE_HYUN_BRIGHT", bedrock_blob_selftest_five_hyun_bright_start,
         bedrock_blob_selftest_five_hyun_bright_end},
        {"SELFTEST_FIVE_PROSPECTOR_SAND", bedrock_blob_selftest_five_prospector_sand_start,
         bedrock_blob_selftest_five_prospector_sand_end},
        {"SELFTEST_GOLEM", bedrock_blob_selftest_golem_start, bedrock_blob_selftest_golem_end},
        {"SELFTEST_LOADOUT", bedrock_blob_selftest_loadout_start, bedrock_blob_selftest_loadout_end},
        {"SELFTEST_LOADOUT_4103", bedrock_blob_selftest_loadout_4103_start, bedrock_blob_selftest_loadout_4103_end},
        {"SELFTEST_LOADOUT_GOLEM_4103", bedrock_blob_selftest_loadout_golem_4103_start,
         bedrock_blob_selftest_loadout_golem_4103_end},
        {"SELFTEST_GAUGE_PROSPECTOR", bedrock_blob_selftest_gauge_prospector_start,
         bedrock_blob_selftest_gauge_prospector_end},
        {"SELFTEST_GAUGE_PROSPECTOR_43", bedrock_blob_selftest_gauge_prospector_43_start,
         bedrock_blob_selftest_gauge_prospector_43_end},
        {"SELFTEST_GAUGE_PROSPECTOR_LIVE", bedrock_blob_selftest_gauge_prospector_live_start,
         bedrock_blob_selftest_gauge_prospector_live_end},
        {"SELFTEST_GAUGE_TURRET", bedrock_blob_selftest_gauge_turret_start, bedrock_blob_selftest_gauge_turret_end},
        {"SELFTEST_GAUGE_GOLEM", bedrock_blob_selftest_gauge_golem_start, bedrock_blob_selftest_gauge_golem_end},
        {"SELFTEST_GAUGE_GOLEM_78", bedrock_blob_selftest_gauge_golem_78_start,
         bedrock_blob_selftest_gauge_golem_78_end},
        {"SELFTEST_GAUGE_GOLEM_118", bedrock_blob_selftest_gauge_golem_118_start,
         bedrock_blob_selftest_gauge_golem_118_end},
        {"SELFTEST_GAUGE5_GOLEM_260", bedrock_blob_selftest_gauge5_golem_260_start,
         bedrock_blob_selftest_gauge5_golem_260_end},
        {"SELFTEST_GAUGE5_GOLEM_279", bedrock_blob_selftest_gauge5_golem_279_start,
         bedrock_blob_selftest_gauge5_golem_279_end},
        {"SELFTEST_GAUGE5_GOLEM_288", bedrock_blob_selftest_gauge5_golem_288_start,
         bedrock_blob_selftest_gauge5_golem_288_end},
        {"SELFTEST_GAUGE5_TURRET_250", bedrock_blob_selftest_gauge5_turret_250_start,
         bedrock_blob_selftest_gauge5_turret_250_end},
        {"SELFTEST_GAUGE5_TURRET_41", bedrock_blob_selftest_gauge5_turret_41_start,
         bedrock_blob_selftest_gauge5_turret_41_end},
        {"SELFTEST_GAUGE5_TURRET_365", bedrock_blob_selftest_gauge5_turret_365_start,
         bedrock_blob_selftest_gauge5_turret_365_end},
        {"SELFTEST_TURRET_HOFSTEDE", bedrock_blob_selftest_turret_hofstede_start,
         bedrock_blob_selftest_turret_hofstede_end},
        {"SELFTEST_TURRET_HELIX", bedrock_blob_selftest_turret_helix_start, bedrock_blob_selftest_turret_helix_end},
        {"SELFTEST_TURRET_HELIX_SAND", bedrock_blob_selftest_turret_helix_sand_start,
         bedrock_blob_selftest_turret_helix_sand_end},
        {"SELFTEST_TURRET_FIVE_HIGH", bedrock_blob_selftest_turret_five_high_start,
         bedrock_blob_selftest_turret_five_high_end},
        {"SELFTEST_TURRET_FIVE_LOW", bedrock_blob_selftest_turret_five_low_start,
         bedrock_blob_selftest_turret_five_low_end},
        {"SELFTEST_LOADOUT_TURRET_FIVE", bedrock_blob_selftest_loadout_turret_five_start,
         bedrock_blob_selftest_loadout_turret_five_end},
        {"SELFTEST_LOADOUT_GOLEM_FIVE", bedrock_blob_selftest_loadout_golem_five_start,
         bedrock_blob_selftest_loadout_golem_five_end},
        {"SELFTEST_LOADOUT_PROSPECTOR_FIVE", bedrock_blob_selftest_loadout_prospector_five_start,
         bedrock_blob_selftest_loadout_prospector_five_end},
        {"SELFTEST_LOADOUT_GOLEM_FIVE_ROCKS", bedrock_blob_selftest_loadout_golem_five_rocks_start,
         bedrock_blob_selftest_loadout_golem_five_rocks_end},
        {"SELFTEST_MARKER_LAMP", bedrock_blob_selftest_marker_lamp_start, bedrock_blob_selftest_marker_lamp_end},
        {"SELFTEST_MARKER_MFD", bedrock_blob_selftest_marker_mfd_start, bedrock_blob_selftest_marker_mfd_end},
        {"SELFTEST_MARKER_CANOPY", bedrock_blob_selftest_marker_canopy_start, bedrock_blob_selftest_marker_canopy_end},
        {"SELFTEST_FIVE_QUEUE", bedrock_blob_selftest_five_queue_start, bedrock_blob_selftest_five_queue_end},
        {"SELFTEST_FIVE_TAG", bedrock_blob_selftest_five_tag_start, bedrock_blob_selftest_five_tag_end},
        {"SELFTEST_FIVE_MARKER_22000", bedrock_blob_selftest_five_marker_22000_start,
         bedrock_blob_selftest_five_marker_22000_end},
        {"SELFTEST_FIVE_MARKER_6000", bedrock_blob_selftest_five_marker_6000_start,
         bedrock_blob_selftest_five_marker_6000_end},
        {"SELFTEST_FIVE_QUEUE_CUT", bedrock_blob_selftest_five_queue_cut_start,
         bedrock_blob_selftest_five_queue_cut_end},
        {"SELFTEST_FIVE_MARKER_7200", bedrock_blob_selftest_five_marker_7200_start,
         bedrock_blob_selftest_five_marker_7200_end},
        {"SELFTEST_FIVE_MARKER_17080", bedrock_blob_selftest_five_marker_17080_start,
         bedrock_blob_selftest_five_marker_17080_end},
        {"SELFTEST_LABEL_FAR_READING", bedrock_blob_selftest_label_far_reading_start,
         bedrock_blob_selftest_label_far_reading_end},
        {"SELFTEST_LABEL_FAR_RIDGE", bedrock_blob_selftest_label_far_ridge_start,
         bedrock_blob_selftest_label_far_ridge_end},
        {"SELFTEST_LABEL_FAR_GONE", bedrock_blob_selftest_label_far_gone_start,
         bedrock_blob_selftest_label_far_gone_end},
        {"SELFTEST_LABEL_FAR_FIGURES_READING", bedrock_blob_selftest_label_far_figures_reading_start,
         bedrock_blob_selftest_label_far_figures_reading_end},
        {"SELFTEST_LABEL_FAR_FIGURES_SLOPE", bedrock_blob_selftest_label_far_figures_slope_start,
         bedrock_blob_selftest_label_far_figures_slope_end},
        {"SELFTEST_READOUTS_NAV", bedrock_blob_selftest_readouts_nav_start, bedrock_blob_selftest_readouts_nav_end},
        {"SELFTEST_READOUTS_RADAR", bedrock_blob_selftest_readouts_radar_start,
         bedrock_blob_selftest_readouts_radar_end},
        {"SELFTEST_READOUTS_MARKER_2000", bedrock_blob_selftest_readouts_marker_2000_start,
         bedrock_blob_selftest_readouts_marker_2000_end},
        {"SELFTEST_READOUTS_MARKER_SPECKS", bedrock_blob_selftest_readouts_marker_specks_start,
         bedrock_blob_selftest_readouts_marker_specks_end},
        {"SELFTEST_READOUTS_MARKER_TAPE", bedrock_blob_selftest_readouts_marker_tape_start,
         bedrock_blob_selftest_readouts_marker_tape_end},
        {"SELFTEST_UI_TEXT_TOOLTIP", bedrock_blob_selftest_ui_text_tooltip_start,
         bedrock_blob_selftest_ui_text_tooltip_end},
        {"SELFTEST_UI_TEXT_COUNTER", bedrock_blob_selftest_ui_text_counter_start,
         bedrock_blob_selftest_ui_text_counter_end},
        {"SELFTEST_UI_TEXT_PRICE", bedrock_blob_selftest_ui_text_price_start, bedrock_blob_selftest_ui_text_price_end},
        {"SELFTEST_FIVE_THIN_ONE_MASS51", bedrock_blob_selftest_five_thin_one_mass51_start,
         bedrock_blob_selftest_five_thin_one_mass51_end},
        {"SELFTEST_FIVE_THIN_ONE_INST1060", bedrock_blob_selftest_five_thin_one_inst1060_start,
         bedrock_blob_selftest_five_thin_one_inst1060_end},
        {"SELFTEST_FIVE_THIN_ONE_INST1131", bedrock_blob_selftest_five_thin_one_inst1131_start,
         bedrock_blob_selftest_five_thin_one_inst1131_end},
        {"SELFTEST_FIVE_THIN_ONE_MASS171", bedrock_blob_selftest_five_thin_one_mass171_start,
         bedrock_blob_selftest_five_thin_one_mass171_end},
        {"SELFTEST_FIVE_THIN_ONE_MASS171_GLINT", bedrock_blob_selftest_five_thin_one_mass171_glint_start,
         bedrock_blob_selftest_five_thin_one_mass171_glint_end},
        {"SELFTEST_FIVE_THIN_ONE_MASS166", bedrock_blob_selftest_five_thin_one_mass166_start,
         bedrock_blob_selftest_five_thin_one_mass166_end},
        {"SELFTEST_DATARUNNER_BUY", bedrock_blob_selftest_datarunner_buy_start, bedrock_blob_selftest_datarunner_buy_end},
        {"SELFTEST_DATARUNNER_BUY_TWO_LINES", bedrock_blob_selftest_datarunner_buy_two_lines_start,
         bedrock_blob_selftest_datarunner_buy_two_lines_end},
        {"SELFTEST_DATARUNNER_LMV_LONG_NAME", bedrock_blob_selftest_datarunner_lmv_long_name_start,
         bedrock_blob_selftest_datarunner_lmv_long_name_end},
        {"SELFTEST_DATARUNNER_BUY_COMPACT", bedrock_blob_selftest_datarunner_buy_compact_start,
         bedrock_blob_selftest_datarunner_buy_compact_end},
        {"SELFTEST_FABRICATOR_PTU", bedrock_blob_selftest_fabricator_ptu_start, bedrock_blob_selftest_fabricator_ptu_end},
        {"SELFTEST_FABRICATOR_LIVE", bedrock_blob_selftest_fabricator_live_start,
         bedrock_blob_selftest_fabricator_live_end},
        {"SELFTEST_FABRICATOR_LISTS", bedrock_blob_selftest_fabricator_lists_start,
         bedrock_blob_selftest_fabricator_lists_end},
        {"SELFTEST_FABRICATOR_TRANSPLANTS", bedrock_blob_selftest_fabricator_transplants_start,
         bedrock_blob_selftest_fabricator_transplants_end},
        {"SELFTEST_FABRICATOR_DARK", bedrock_blob_selftest_fabricator_dark_start,
         bedrock_blob_selftest_fabricator_dark_end},
        {"SELFTEST_FABRICATOR_TILES", bedrock_blob_selftest_fabricator_tiles_start,
         bedrock_blob_selftest_fabricator_tiles_end},
        {"SELFTEST_FABRICATOR_SHIPS", bedrock_blob_selftest_fabricator_ships_start,
         bedrock_blob_selftest_fabricator_ships_end},
        {"NEWS_2_5", bedrock_blob_news_2_5_start, bedrock_blob_news_2_5_end},
        {"UEX_POWERED", bedrock_blob_uex_powered_start, bedrock_blob_uex_powered_end},
        {"TOUR_TELEMETRY", bedrock_blob_tour_telemetry_start, bedrock_blob_tour_telemetry_end},
        {"TOUR_LAUNCHER", bedrock_blob_tour_launcher_start, bedrock_blob_tour_launcher_end},
        {"TOUR_WALLET", bedrock_blob_tour_wallet_start, bedrock_blob_tour_wallet_end},
        {"TOUR_MISSIONS", bedrock_blob_tour_missions_start, bedrock_blob_tour_missions_end},
        {"TOUR_HAULING", bedrock_blob_tour_hauling_start, bedrock_blob_tour_hauling_end},
        {"TOUR_SIDEBAR", bedrock_blob_tour_sidebar_start, bedrock_blob_tour_sidebar_end},
        {"TOUR_UEX", bedrock_blob_tour_uex_start, bedrock_blob_tour_uex_end},
        {"TOUR_COMMUNITY", bedrock_blob_tour_community_start, bedrock_blob_tour_community_end},
        {"TOUR_FABRICATOR", bedrock_blob_tour_fabricator_start, bedrock_blob_tour_fabricator_end},
        {"TOUR_LANGUAGES", bedrock_blob_tour_languages_start, bedrock_blob_tour_languages_end},
        {"INTRO_TERMINAL", bedrock_blob_intro_terminal_start, bedrock_blob_intro_terminal_end},
        {"INTRO_ROW", bedrock_blob_intro_row_start, bedrock_blob_intro_row_end},
        {"APPICON", bedrock_blob_appicon_start, bedrock_blob_appicon_end},
        {"FONT_SELAWIK", bedrock_blob_font_selawik_start, bedrock_blob_font_selawik_end},
        {"FONT_SELAWIK_BOLD", bedrock_blob_font_selawik_bold_start, bedrock_blob_font_selawik_bold_end},
        {"FONT_SELAWIK_SEMIBOLD", bedrock_blob_font_selawik_semibold_start, bedrock_blob_font_selawik_semibold_end},
        {"FONT_SELAWIK_LIGHT", bedrock_blob_font_selawik_light_start, bedrock_blob_font_selawik_light_end},
        {"FONT_DDIN", bedrock_blob_font_ddin_start, bedrock_blob_font_ddin_end},
        {"FONT_DDIN_BOLD", bedrock_blob_font_ddin_bold_start, bedrock_blob_font_ddin_bold_end},
        {"FONT_DDIN_CONDENSED", bedrock_blob_font_ddin_condensed_start, bedrock_blob_font_ddin_condensed_end},
        {"FONT_DDIN_CONDENSED_BOLD", bedrock_blob_font_ddin_condensed_bold_start, bedrock_blob_font_ddin_condensed_bold_end},
    };
    for (const Entry& e : table) {
        if (name == e.name) {
            *data = e.start;
            *size = static_cast<size_t>(e.end - e.start);
            return *size > 0;
        }
    }
    return false;
}

}  // namespace SCMiner

#endif
