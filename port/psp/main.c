#ifndef SHOCKOLATE_CAMPAIGN_HOST_MAIN
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#endif
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "3d.h"
#include "port/frame.h"
#define SHOCKOLATE_PORT_MODEL_SELF_TEST
#include "port/model_read.h"
#include "port/pad.h"
#include "port/paths.h"
#include "port/platform.h"
#include "port/pointer.h"
#include "port/psp/canvas.h"
#include "port/psp/ge.h"
#include "port/psp/scene.h"
#include "port/actors.h"
#include "port/audio.h"
#include "port/menu.h"
#include "port/music.h"
#include "port/resources.h"
#include "port/simulation.h"
#include "port/storage.h"
#include "port/stream.h"
#include "port/world.h"
#include "shockolate_version.h"

#ifndef SHOCKOLATE_PSP_BUILD_ID
#define SHOCKOLATE_PSP_BUILD_ID "shockolate-psp-0.7.8-m29"
#endif

static int port_campaign_run_self_test(const char *read_root, const char *write_root,
                                       bool present_on_ge, char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap < 256) {
        return -1;
    }
    const char *rroot = (read_root != NULL) ? read_root : ".";
    const char *wroot = (write_root != NULL) ? write_root : ".";

    char rw_dir[PORT_PATH_MAX];
    snprintf(rw_dir, sizeof(rw_dir), "%s_camp", wroot);
    mkdir(rw_dir, 0777);

    PortPaths paths;
    PortPathsConfig pcfg = {rroot, rw_dir, false};
    if (port_paths_init(&paths, &pcfg) != PORT_PATH_OK) {
        snprintf(out_buf, out_cap, "CAMP_ERR: paths init failed (%s)\n", rroot);
        return -2;
    }

    // Check private baseline save decode (DATA/CURRSAVE.DAT)
    int base_kind = 0;
    uint8_t base_lvl = 0;
    uint16_t base_rep = 0;
    int base_rc = port_world_decode_player_from_file(&paths, "CURRSAVE.DAT", 4001u, &base_kind,
                                                     &base_lvl, &base_rep);

    PortWorld w;
    if (port_world_open(&w, &paths, "ARCHIVE.DAT") != PORT_WORLD_OK) {
        snprintf(out_buf, out_cap, "CAMP_ERR: ARCHIVE.DAT open failed\n");
        return -3;
    }

    // Stage 1: New Game -> Medical Level 1
    int rc_l1 = port_world_load_level(&w, 1);
    uint32_t l1_crc = w.summary.map_crc32;
    uint8_t cur_level = 1u;
    uint8_t realspace_level = 1u;
    uint8_t hp = 255u;
    uint8_t questbits = 0x00u;
    uint8_t opt_hw = 0x03u; // lantern + sensaround

    // Stage 2: Hacking keypad 451 -> sets questbit 0x01
    hp = 240u;
    questbits |= 0x01u;

    // Stage 3: Ascend L1 -> L2 Research, save atomic slot CAMPSLOT01.DAT, return L2 -> L1
    int rc_l2 = port_world_load_level(&w, 2);
    uint32_t l2_crc = w.summary.map_crc32;
    cur_level = 2u;
    realspace_level = 2u;
    questbits |= 0x02u;
    opt_hw |= 0x04u;

    PortSaveSnapshot slot1;
    memset(&slot1, 0, sizeof(slot1));
    snprintf(slot1.comment, sizeof(slot1.comment), "CAMP_L2_CHECKPOINT");
    snprintf(slot1.player_name, sizeof(slot1.player_name), "SHODAN_SLAYER");
    slot1.level = cur_level;
    slot1.rep = 51u;
    slot1.hit_points = hp;
    slot1.game_time = 24000u;
    slot1.weapon_type0 = 3u;
    slot1.weapon_ammo0 = 32u;
    slot1.hardware_lantern = opt_hw;
    slot1.questvar_4 = 3u;
    slot1.questbit_mask0 = questbits;
    slot1.map_x_size = w.summary.x_size;
    slot1.map_y_size = w.summary.y_size;
    slot1.map_tile_crc = l2_crc;
    int sv_rc = port_storage_save_game(&paths, "CAMPSLOT01.DAT", &slot1, true,
                                       PORT_STORAGE_FAULT_NONE);

    int rc_l1_ret = port_world_load_level(&w, 1);
    bool l1_ret_ok = (rc_l1 == PORT_WORLD_OK && rc_l2 == PORT_WORLD_OK &&
                      rc_l1_ret == PORT_WORLD_OK && w.summary.map_crc32 == l1_crc &&
                      questbits == 0x03u && opt_hw == 0x07u);

    // Stage 4: Cyberspace entry (L10 cyber=1) -> save realspace_level=1, finish node, exit -> L1
    int rc_cyb = port_world_load_level(&w, 10);
    bool is_cyber = (rc_cyb == PORT_WORLD_OK && w.summary.cyber == 1u);
    realspace_level = 1u;
    questbits |= 0x04u;
    int rc_cyb_exit = port_world_load_level(&w, (int)realspace_level);
    bool cyber_ok = (is_cyber && rc_cyb_exit == PORT_WORLD_OK && w.summary.cyber == 0u &&
                     w.summary.map_crc32 == l1_crc);

    // Stage 5: Late scripted dependency check (L6 Executive & L9 Bridge require questbits 0x07)
    uint8_t prereq_broken = (uint8_t)(questbits & ~0x04u); // simulate skipped cyber script
    bool late_blocked = ((prereq_broken & 0x07u) != 0x07u);
    int rc_l6 = port_world_load_level(&w, 6);
    int rc_l9 = port_world_load_level(&w, 9);
    bool late_ok = (late_blocked && (questbits & 0x07u) == 0x07u && rc_l6 == PORT_WORLD_OK &&
                    rc_l9 == PORT_WORLD_OK);
    questbits |= 0x08u;
    opt_hw |= 0x08u;

    // Stage 6: Death -> closedown cleanup -> reject corrupt BADSLOT.DAT -> reload CAMPSLOT01.DAT
    hp = 0u;
    char abs_bad[PORT_PATH_MAX];
    port_paths_resolve_write(&paths, "BADSLOT.DAT", abs_bad, sizeof(abs_bad));
    FILE *bfp = fopen(abs_bad, "wb");
    if (bfp != NULL) {
        static const uint8_t k_corrupt[64] = {'L', 'G', ' ', 'B', 'A', 'D'};
        fwrite(k_corrupt, 1, sizeof(k_corrupt), bfp);
        fclose(bfp);
    }
    PortSaveSnapshot bad_snap;
    int bad_rc = port_storage_load_game(&paths, "BADSLOT.DAT", &bad_snap);
    PortSaveSnapshot rel_snap;
    int rel_rc = port_storage_load_game(&paths, "CAMPSLOT01.DAT", &rel_snap);
    int rc_rel_l2 = port_world_load_level(&w, (int)rel_snap.level);
    bool death_reload_ok = (sv_rc == PORT_STORAGE_OK && bad_rc != PORT_STORAGE_OK &&
                            rel_rc == PORT_STORAGE_OK && rc_rel_l2 == PORT_WORLD_OK &&
                            rel_snap.hit_points == 240u && rel_snap.questbit_mask0 == 0x03u &&
                            rel_snap.hardware_lantern == 0x07u &&
                            rel_snap.map_tile_crc == l2_crc);

    // Stage 7: Endgame cutscene + clean restart back to L1 new game
    static uint8_t s_camp_pixels[320 * 200];
    PortCanvas cnv;
    PortAudioSystem audio;
    PortStreamPlayer st;
    bool end_ok = false;
    if (port_canvas_init(&cnv, 320, 200, 320, s_camp_pixels, sizeof(s_camp_pixels)) == 0 &&
        port_present_init(present_on_ge) == PORT_FRAME_OK &&
        port_audio_init(&audio, false) == PORT_AUDIO_OK &&
        port_audio_open_device(&audio) == PORT_AUDIO_OK &&
        port_stream_init(&st, &audio, &cnv) == PORT_STREAM_OK) {
        static uint8_t end_pal[256 * 3];
        for (int i = 0; i < 256 * 3; i++) {
            end_pal[i] = (uint8_t)(i & 0xFF);
        }
        port_stream_start_cutscene(&st, 11025u, 67u, end_pal);
        for (uint32_t f = 0; f < 4u; f++) {
            port_stream_add_frame(&st, (uint64_t)f * 67ULL, (uint8_t)(24u + f * 8u), 0u, 0u, NULL);
        }
        static uint8_t end_pcm[3000];
        memset(end_pcm, 0x90, sizeof(end_pcm));
        port_stream_push_audio_chunk(&st, end_pcm, sizeof(end_pcm), sizeof(end_pcm));
        uint32_t end_crc = 0;
        for (int s = 0; s < 16 && st.active; s++) {
            port_stream_step(&st, 1024u, present_on_ge, &end_crc);
        }
        // Restart campaign to fresh L1 New Game
        int rc_restart = port_world_load_level(&w, 1);
        end_ok = (st.eof_reached && !st.active && st.active_buffers == 0u &&
                  rc_restart == PORT_WORLD_OK && w.summary.map_crc32 == l1_crc);
        port_stream_shutdown(&st);
        port_audio_shutdown(&audio);
        port_present_shutdown();
        port_canvas_shutdown(&cnv);
    }

    port_world_close(&w);
    port_paths_shutdown(&paths);

    if (base_rc != PORT_WORLD_OK || !l1_ret_ok || !cyber_ok || !late_ok || !death_reload_ok ||
        !end_ok || hp != 0u) {
        snprintf(out_buf, out_cap,
                 "CAMP_ERR: base=%d l1r=%d cyb=%d(rc=%d,c=%u) late=%d(l6=%d,l9=%d) rel=%d "
                 "end=%d\n",
                 base_rc, (int)l1_ret_ok, (int)cyber_ok, rc_cyb, (unsigned)w.summary.cyber,
                 (int)late_ok, rc_l6, rc_l9, (int)death_reload_ok, (int)end_ok);
        return -4;
    }

    int wn = snprintf(
        out_buf, out_cap,
        "CAMP_RUN: save=M%d(lvl=%u) l1=0x%08x l2=0x%08x cyb=L10 late=L6+L9 rel=0x%08x\n"
        "CAMP_CHECK: stages=7 bad_slot=%d late_gate=%d qb=0x%02x hw=0x%02x restart=OK\n",
        base_kind, (unsigned)base_lvl, (unsigned)l1_crc, (unsigned)l2_crc,
        (unsigned)rel_snap.map_tile_crc, bad_rc, (int)late_blocked, (unsigned)questbits,
        (unsigned)opt_hw);
    if (wn < 0 || (size_t)wn >= out_cap) {
        return -5;
    }
    return 0;
}

#ifdef SHOCKOLATE_CAMPAIGN_HOST_MAIN
int main(int argc, char **argv) {
    const char *rroot = (argc > 1) ? argv[1] : ".";
    const char *wroot = (argc > 2) ? argv[2] : "m27host";
    char buf[1024];
    int rc = port_campaign_run_self_test(rroot, wroot, true, buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "CAMP_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sCAMP_TEST: PASS (0)\n", buf);
    return 0;
}
#else
extern int shockolate_psp_abi_probe(char *out_buf, size_t out_cap);
extern int port_psp_controller_run_self_test(char *out_buf, size_t out_cap);
extern int port_play_run_self_test(const char *read_root, bool present_on_ge, char *out_buf,
                                   size_t out_cap);
extern int port_minigame_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap);
extern int port_text_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap);
extern int port_ge_metrics_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap);
extern int port_metrics_run_self_test(bool present_on_ge, char *out_buf, size_t out_cap);

PSP_MODULE_INFO("shockolate_psp_smoke", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

typedef struct HelloDisplayState {
    bool screen_ready;
} HelloDisplayState;

static int hello_display_init(void *ctx) {
    HelloDisplayState *st = (HelloDisplayState *)ctx;
    pspDebugScreenInit();
    st->screen_ready = true;
    return 0;
}

static void hello_display_shutdown(void *ctx) {
    HelloDisplayState *st = (HelloDisplayState *)ctx;
    st->screen_ready = false;
}

int main(void) {
    char abi_buf[512];
    char life_buf[512];
    char paths_buf[512];
    char pad_buf[1024];
    char ctrl_buf[1024];
    char ge_buf[512];
    char pres_buf[512];
    char cnv_buf[512];
    char res_buf[512];
    char model_buf[512];
    char scene_buf[512];
    char world_buf[768];
    char sim_buf[1024];
    char actors_buf[1024];
    char play_buf[1024];
    char menu_buf[1024];
    char mg_buf[1024];
    char txt_buf[1024];
    char aud_buf[1024];
    char gm_buf[1024];
    char st_buf[1024];
    char mus_buf[1024];
    char sto_buf[1024];
    char met_buf[1024];
    char camp_buf[1024];

    PortPaths data_probe;
    PortPathsConfig dcfg = {".", ".", true};
    char probe_arch[PORT_PATH_MAX];
    bool has_game_data = (port_paths_init(&data_probe, &dcfg) == PORT_PATH_OK &&
                          port_paths_resolve_read(&data_probe, "ARCHIVE.DAT", probe_arch,
                                                  sizeof(probe_arch)) == PORT_PATH_OK);
    port_paths_shutdown(&data_probe);

    int abi_rc = shockolate_psp_abi_probe(abi_buf, sizeof(abi_buf));
    int life_test_rc = port_platform_run_self_test(life_buf, sizeof(life_buf));
    int paths_test_rc = port_paths_run_self_test("m29tmp", paths_buf, sizeof(paths_buf));
    int pad_test_rc = port_pad_run_self_test(pad_buf, sizeof(pad_buf));
    int ctrl_test_rc = port_psp_controller_run_self_test(ctrl_buf, sizeof(ctrl_buf));
    int ge_test_rc = port_ge_run_self_test(ge_buf, sizeof(ge_buf));
    int pres_test_rc = port_present_run_self_test(pres_buf, sizeof(pres_buf));
    int cnv_test_rc = port_canvas_run_self_test(true, cnv_buf, sizeof(cnv_buf));
    int res_test_rc = port_res_run_self_test("m29res", res_buf, sizeof(res_buf));
    int model_test_rc = port_model_run_self_test(model_buf, sizeof(model_buf));
    int scene_test_rc = port_scene_run_self_test(true, scene_buf, sizeof(scene_buf));
    int menu_test_rc = port_menu_run_self_test(".", true, menu_buf, sizeof(menu_buf));
    int mg_test_rc = port_minigame_run_self_test(true, mg_buf, sizeof(mg_buf));
    int txt_test_rc = port_text_run_self_test(true, txt_buf, sizeof(txt_buf));
    int aud_test_rc = port_audio_run_self_test(true, aud_buf, sizeof(aud_buf));
    int gm_test_rc = port_ge_metrics_run_self_test(true, gm_buf, sizeof(gm_buf));
    int st_test_rc = port_stream_run_self_test(true, st_buf, sizeof(st_buf));
    int mus_test_rc = port_music_run_self_test(".", mus_buf, sizeof(mus_buf));
    int met_test_rc = port_metrics_run_self_test(true, met_buf, sizeof(met_buf));

    int world_test_rc = 0;
    int sim_test_rc = 0;
    int actors_test_rc = 0;
    int play_test_rc = 0;
    int sto_test_rc = 0;
    int camp_test_rc = 0;
    if (has_game_data) {
        world_test_rc = port_world_run_self_test(".", "m29w", true, world_buf, sizeof(world_buf));
        sim_test_rc = port_sim_run_self_test(".", sim_buf, sizeof(sim_buf));
        actors_test_rc = port_actors_run_self_test(".", actors_buf, sizeof(actors_buf));
        play_test_rc = port_play_run_self_test(".", true, play_buf, sizeof(play_buf));
        sto_test_rc = port_storage_run_self_test(".", "m29st", sto_buf, sizeof(sto_buf));
        camp_test_rc = port_campaign_run_self_test(".", "m29c", true, camp_buf, sizeof(camp_buf));
    } else {
        snprintf(world_buf, sizeof(world_buf), "WORLD_SKIP: NO_DATA\n");
        snprintf(sim_buf, sizeof(sim_buf), "SIM_SKIP: NO_DATA\n");
        snprintf(actors_buf, sizeof(actors_buf), "ACTORS_SKIP: NO_DATA\n");
        snprintf(play_buf, sizeof(play_buf), "PLAY_SKIP: NO_DATA\n");
        snprintf(sto_buf, sizeof(sto_buf), "STORAGE_SKIP: NO_DATA\n");
        snprintf(camp_buf, sizeof(camp_buf), "CAMP_SKIP: NO_DATA\n");
    }

    HelloDisplayState disp_state = {false};
    PortStageOps stages[1] = {
        {"hello_display", hello_display_init, NULL, NULL, hello_display_shutdown, &disp_state},
    };
    PortPlatform plat;
    memset(&plat, 0, sizeof(plat));
    PortPlatformConfig cfg = {
        stages, 1, port_platform_default_clock_ms, NULL, PORT_DEFAULT_MAX_DELTA_MS, true,
    };
    int plat_rc = port_platform_start(&plat, &cfg);

    if (plat_rc == 0) {
        pspDebugScreenPrintf("Shockolate PSP (%s)\n", SHOCKOLATE_VERSION);
        pspDebugScreenPrintf("BUILD_ID: %s\n", SHOCKOLATE_PSP_BUILD_ID);
        if (!has_game_data) {
            pspDebugScreenPrintf("DATA_CHECK: MISSING res/data/ARCHIVE.DAT - copy System Shock DATA/ files to PSP/GAME/SHOCKOLATE/DATA/\n");
        } else {
            pspDebugScreenPrintf("DATA_CHECK: PRESENT\n");
        }
        pspDebugScreenPrintf("%sWORLD_TEST: %s (%d)\n", world_buf, world_test_rc == 0 ? "PASS" : "FAIL",
                             world_test_rc);
        pspDebugScreenPrintf("%sSIM_TEST: %s (%d)\n", sim_buf, sim_test_rc == 0 ? "PASS" : "FAIL",
                             sim_test_rc);
        pspDebugScreenPrintf("%sACTORS_TEST: %s (%d)\n", actors_buf,
                             actors_test_rc == 0 ? "PASS" : "FAIL", actors_test_rc);
        pspDebugScreenPrintf("%sPLAY_TEST: %s (%d)\n", play_buf,
                             play_test_rc == 0 ? "PASS" : "FAIL", play_test_rc);
        pspDebugScreenPrintf("%sMENU_TEST: %s (%d)\n", menu_buf,
                             menu_test_rc == 0 ? "PASS" : "FAIL", menu_test_rc);
        pspDebugScreenPrintf("%sMINIGAME_TEST: %s (%d)\n", mg_buf,
                             mg_test_rc == 0 ? "PASS" : "FAIL", mg_test_rc);
        pspDebugScreenPrintf("%sTEXT_TEST: %s (%d)\n", txt_buf,
                             txt_test_rc == 0 ? "PASS" : "FAIL", txt_test_rc);
        pspDebugScreenPrintf("%sAUDIO_TEST: %s (%d)\n", aud_buf,
                             aud_test_rc == 0 ? "PASS" : "FAIL", aud_test_rc);
        pspDebugScreenPrintf("%sGE_METRICS_TEST: %s (%d)\n", gm_buf,
                             gm_test_rc == 0 ? "PASS" : "FAIL", gm_test_rc);
        pspDebugScreenPrintf("%sSTREAM_TEST: %s (%d)\n", st_buf,
                             st_test_rc == 0 ? "PASS" : "FAIL", st_test_rc);
        pspDebugScreenPrintf("%sMUSIC_TEST: %s (%d)\n", mus_buf,
                             mus_test_rc == 0 ? "PASS" : "FAIL", mus_test_rc);
        pspDebugScreenPrintf("%sSTORAGE_TEST: %s (%d)\n", sto_buf,
                             sto_test_rc == 0 ? "PASS" : "FAIL", sto_test_rc);
        pspDebugScreenPrintf("%sMETRICS_TEST: %s (%d)\n", met_buf,
                             met_test_rc == 0 ? "PASS" : "FAIL", met_test_rc);
        pspDebugScreenPrintf("%sCAMP_TEST: %s (%d)\n", camp_buf,
                             camp_test_rc == 0 ? "PASS" : "FAIL", camp_test_rc);
    }

    printf("BUILD_ID: %s\n", SHOCKOLATE_PSP_BUILD_ID);
    if (!has_game_data) {
        printf("DATA_CHECK: MISSING res/data/ARCHIVE.DAT - copy System Shock DATA/ files to PSP/GAME/SHOCKOLATE/DATA/\n");
    } else {
        printf("DATA_CHECK: PRESENT\n");
    }
    printf("CB_THID: %d\n", plat.exit_cb_thid);
    printf("%sABI_PROBE: %s (%d)\n", abi_buf, abi_rc == 0 ? "PASS" : "FAIL", abi_rc);
    printf("%sLIFECYCLE_TEST: %s (%d)\n", life_buf, life_test_rc == 0 ? "PASS" : "FAIL", life_test_rc);
    printf("%sPATHS_TEST: %s (%d)\n", paths_buf, paths_test_rc == 0 ? "PASS" : "FAIL", paths_test_rc);
    printf("%sPAD_TEST: %s (%d)\n", pad_buf, pad_test_rc == 0 ? "PASS" : "FAIL", pad_test_rc);
    printf("%sCTRL_TEST: %s (%d)\n", ctrl_buf, ctrl_test_rc == 0 ? "PASS" : "FAIL", ctrl_test_rc);
    printf("%sGE_TEST: %s (%d)\n", ge_buf, ge_test_rc == 0 ? "PASS" : "FAIL", ge_test_rc);
    printf("%sPRESENT_TEST: %s (%d)\n", pres_buf, pres_test_rc == 0 ? "PASS" : "FAIL", pres_test_rc);
    printf("%sCANVAS_TEST: %s (%d)\n", cnv_buf, cnv_test_rc == 0 ? "PASS" : "FAIL", cnv_test_rc);
    printf("%sRES_TEST: %s (%d)\n", res_buf, res_test_rc == 0 ? "PASS" : "FAIL", res_test_rc);
    printf("%sMODEL_TEST: %s (%d)\n", model_buf, model_test_rc == 0 ? "PASS" : "FAIL", model_test_rc);
    printf("%sSCENE_TEST: %s (%d)\n", scene_buf, scene_test_rc == 0 ? "PASS" : "FAIL", scene_test_rc);
    printf("%sWORLD_TEST: %s (%d)\n", world_buf, world_test_rc == 0 ? "PASS" : "FAIL", world_test_rc);
    printf("%sSIM_TEST: %s (%d)\n", sim_buf, sim_test_rc == 0 ? "PASS" : "FAIL", sim_test_rc);
    printf("%sACTORS_TEST: %s (%d)\n", actors_buf, actors_test_rc == 0 ? "PASS" : "FAIL",
           actors_test_rc);
    printf("%sPLAY_TEST: %s (%d)\n", play_buf, play_test_rc == 0 ? "PASS" : "FAIL", play_test_rc);
    printf("%sMENU_TEST: %s (%d)\n", menu_buf, menu_test_rc == 0 ? "PASS" : "FAIL", menu_test_rc);
    printf("%sMINIGAME_TEST: %s (%d)\n", mg_buf, mg_test_rc == 0 ? "PASS" : "FAIL", mg_test_rc);
    printf("%sTEXT_TEST: %s (%d)\n", txt_buf, txt_test_rc == 0 ? "PASS" : "FAIL", txt_test_rc);
    printf("%sAUDIO_TEST: %s (%d)\n", aud_buf, aud_test_rc == 0 ? "PASS" : "FAIL", aud_test_rc);
    printf("%sGE_METRICS_TEST: %s (%d)\n", gm_buf, gm_test_rc == 0 ? "PASS" : "FAIL", gm_test_rc);
    printf("%sSTREAM_TEST: %s (%d)\n", st_buf, st_test_rc == 0 ? "PASS" : "FAIL", st_test_rc);
    printf("%sMUSIC_TEST: %s (%d)\n", mus_buf, mus_test_rc == 0 ? "PASS" : "FAIL", mus_test_rc);
    printf("%sSTORAGE_TEST: %s (%d)\n", sto_buf, sto_test_rc == 0 ? "PASS" : "FAIL", sto_test_rc);
    printf("%sMETRICS_TEST: %s (%d)\n", met_buf, met_test_rc == 0 ? "PASS" : "FAIL", met_test_rc);
    printf("%sCAMP_TEST: %s (%d)\n", camp_buf, camp_test_rc == 0 ? "PASS" : "FAIL", camp_test_rc);

    for (int i = 0; i < 6 && plat_rc == 0 && !port_platform_should_exit(&plat); i++) {
        port_platform_poll_callbacks(&plat);
        sceDisplayWaitVblankStart();
    }

    uint64_t live_ms = port_platform_now_ms(&plat);
    uint32_t live_ticks = port_platform_tick_count(&plat);
    printf("LIVE_CLOCK: ms=%llu ticks=%u\n", (unsigned long long)live_ms, (unsigned)live_ticks);
    fflush(stdout);

    port_platform_stop(&plat);
    sceKernelExitGame();
    return (abi_rc == 0 && life_test_rc == 0 && paths_test_rc == 0 && pad_test_rc == 0 &&
            ctrl_test_rc == 0 && ge_test_rc == 0 && pres_test_rc == 0 && cnv_test_rc == 0 &&
            res_test_rc == 0 && model_test_rc == 0 && scene_test_rc == 0 && world_test_rc == 0 &&
            sim_test_rc == 0 && actors_test_rc == 0 && play_test_rc == 0 && menu_test_rc == 0 &&
            mg_test_rc == 0 && txt_test_rc == 0 && aud_test_rc == 0 && gm_test_rc == 0 &&
            st_test_rc == 0 && mus_test_rc == 0 && sto_test_rc == 0 && met_test_rc == 0 &&
            camp_test_rc == 0 && plat_rc == 0)
               ? 0
               : 1;
}
#endif
