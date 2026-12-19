#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <stddef.h>
#include <stdio.h>

#include "shockolate_version.h"

#ifndef SHOCKOLATE_PSP_BUILD_ID
#define SHOCKOLATE_PSP_BUILD_ID "shockolate-psp-0.7.8-m04"
#endif

extern int shockolate_psp_abi_probe(char *out_buf, size_t out_cap);
extern int shockolate_psp_sdl_probe_nonvideo(char *out_buf, size_t out_cap);

PSP_MODULE_INFO("shockolate_psp_smoke", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);

static volatile int g_exit_requested = 0;

static int exit_callback(int arg1, int arg2, void *common) {
    (void)arg1;
    (void)arg2;
    (void)common;
    g_exit_requested = 1;
    sceKernelExitGame();
    return 0;
}

static int callback_thread(SceSize args, void *argp) {
    (void)args;
    (void)argp;
    int cbid = sceKernelCreateCallback("Exit Callback", exit_callback, NULL);
    if (cbid >= 0) {
        sceKernelRegisterExitCallback(cbid);
    }
    sceKernelSleepThreadCB();
    return 0;
}

static int setup_callbacks(void) {
    int thid = sceKernelCreateThread("update_thread", callback_thread, 0x11, 0xFA0, 0, NULL);
    if (thid < 0) {
        return thid;
    }
    int rc = sceKernelStartThread(thid, 0, NULL);
    if (rc < 0) {
        return rc;
    }
    return thid;
}

int main(void) {
    int cb_rc = setup_callbacks();
    char abi_buf[512];
    char sdl_buf[1024];
    int abi_rc = shockolate_psp_abi_probe(abi_buf, sizeof(abi_buf));
    int sdl_rc = shockolate_psp_sdl_probe_nonvideo(sdl_buf, sizeof(sdl_buf));

    pspDebugScreenInit();
    pspDebugScreenPrintf("Shockolate PSP (%s)\n", SHOCKOLATE_VERSION);
    pspDebugScreenPrintf("BUILD_ID: %s\n", SHOCKOLATE_PSP_BUILD_ID);
    pspDebugScreenPrintf("CALLBACK_THID: %d\n", cb_rc);
    pspDebugScreenPrintf("%sABI_PROBE: %s (%d)\n", abi_buf, abi_rc == 0 ? "PASS" : "FAIL", abi_rc);
    pspDebugScreenPrintf("%sSDL_NONVIDEO_PROBE: %s (%d)\n", sdl_buf, sdl_rc == 0 ? "PASS" : "FAIL", sdl_rc);

    printf("BUILD_ID: %s\n", SHOCKOLATE_PSP_BUILD_ID);
    printf("CALLBACK_THID: %d\n", cb_rc);
    printf("%sABI_PROBE: %s (%d)\n", abi_buf, abi_rc == 0 ? "PASS" : "FAIL", abi_rc);
    printf("%sSDL_NONVIDEO_PROBE: %s (%d)\n", sdl_buf, sdl_rc == 0 ? "PASS" : "FAIL", sdl_rc);
    fflush(stdout);

    for (int i = 0; i < 6 && !g_exit_requested; i++) {
        sceDisplayWaitVblankStart();
    }

    sceKernelExitGame();
    return (abi_rc == 0 && sdl_rc == 0) ? 0 : 1;
}
