#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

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
#define SHOCKOLATE_PSP_BUILD_ID "shockolate-psp-0.7.8-m26"
#endif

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
    int abi_rc = shockolate_psp_abi_probe(abi_buf, sizeof(abi_buf));
    int life_test_rc = port_platform_run_self_test(life_buf, sizeof(life_buf));
    int paths_test_rc = port_paths_run_self_test("m26tmp", paths_buf, sizeof(paths_buf));
    int pad_test_rc = port_pad_run_self_test(pad_buf, sizeof(pad_buf));
    int ctrl_test_rc = port_psp_controller_run_self_test(ctrl_buf, sizeof(ctrl_buf));
    int ge_test_rc = port_ge_run_self_test(ge_buf, sizeof(ge_buf));
    int pres_test_rc = port_present_run_self_test(pres_buf, sizeof(pres_buf));
    int cnv_test_rc = port_canvas_run_self_test(true, cnv_buf, sizeof(cnv_buf));
    int res_test_rc = port_res_run_self_test("m26res", res_buf, sizeof(res_buf));
    int model_test_rc = port_model_run_self_test(model_buf, sizeof(model_buf));
    int scene_test_rc = port_scene_run_self_test(true, scene_buf, sizeof(scene_buf));
    int world_test_rc = port_world_run_self_test(".", "m26w", true, world_buf, sizeof(world_buf));
    int sim_test_rc = port_sim_run_self_test(".", sim_buf, sizeof(sim_buf));
    int actors_test_rc = port_actors_run_self_test(".", actors_buf, sizeof(actors_buf));
    int play_test_rc = port_play_run_self_test(".", true, play_buf, sizeof(play_buf));
    int menu_test_rc = port_menu_run_self_test(".", true, menu_buf, sizeof(menu_buf));
    int mg_test_rc = port_minigame_run_self_test(true, mg_buf, sizeof(mg_buf));
    int txt_test_rc = port_text_run_self_test(true, txt_buf, sizeof(txt_buf));
    int aud_test_rc = port_audio_run_self_test(true, aud_buf, sizeof(aud_buf));
    int gm_test_rc = port_ge_metrics_run_self_test(true, gm_buf, sizeof(gm_buf));
    int st_test_rc = port_stream_run_self_test(true, st_buf, sizeof(st_buf));
    int mus_test_rc = port_music_run_self_test(".", mus_buf, sizeof(mus_buf));
    int sto_test_rc = port_storage_run_self_test(".", "m26st", sto_buf, sizeof(sto_buf));
    int met_test_rc = port_metrics_run_self_test(true, met_buf, sizeof(met_buf));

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
    }

    printf("BUILD_ID: %s\n", SHOCKOLATE_PSP_BUILD_ID);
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
            plat_rc == 0)
               ? 0
               : 1;
}
