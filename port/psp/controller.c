#include "port/pad.h"
#include "port/pointer.h"

#include <stdio.h>
#include <string.h>

#ifdef __PSP__
#include <pspctrl.h>
#endif

typedef struct PortPspController {
    bool initialized;
    bool disconnected;
    uint32_t samples_read;
    uint32_t samples_dropped;
    uint32_t pump_generations;
    uint64_t last_sample_ms;
} PortPspController;

#ifdef __PSP__
static uint32_t map_psp_buttons(unsigned int psp_buttons) {
    uint32_t out = 0;
    if (psp_buttons & PSP_CTRL_UP) out |= PORT_PAD_UP;
    if (psp_buttons & PSP_CTRL_DOWN) out |= PORT_PAD_DOWN;
    if (psp_buttons & PSP_CTRL_LEFT) out |= PORT_PAD_LEFT;
    if (psp_buttons & PSP_CTRL_RIGHT) out |= PORT_PAD_RIGHT;
    if (psp_buttons & PSP_CTRL_CROSS) out |= PORT_PAD_CROSS;
    if (psp_buttons & PSP_CTRL_CIRCLE) out |= PORT_PAD_CIRCLE;
    if (psp_buttons & PSP_CTRL_SQUARE) out |= PORT_PAD_SQUARE;
    if (psp_buttons & PSP_CTRL_TRIANGLE) out |= PORT_PAD_TRIANGLE;
    if (psp_buttons & PSP_CTRL_LTRIGGER) out |= PORT_PAD_L;
    if (psp_buttons & PSP_CTRL_RTRIGGER) out |= PORT_PAD_R;
    if (psp_buttons & PSP_CTRL_START) out |= PORT_PAD_START;
    if (psp_buttons & PSP_CTRL_SELECT) out |= PORT_PAD_SELECT;
    return out;
}
#endif

int port_psp_controller_init(PortPspController *ctrl) {
    if (ctrl == NULL) {
        return -1;
    }
    memset(ctrl, 0, sizeof(*ctrl));
#ifdef __PSP__
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
#endif
    ctrl->initialized = true;
    return 0;
}

int port_psp_controller_sample(PortPspController *ctrl, PortPad *pad, uint64_t now_ms, bool inject_disconnect) {
    if (ctrl == NULL || !ctrl->initialized || pad == NULL) {
        return -1;
    }
    if (now_ms <= ctrl->last_sample_ms && ctrl->samples_read > 0) {
        now_ms = ctrl->last_sample_ms + 1;
    }

    PortPadSample sample;
    memset(&sample, 0, sizeof(sample));
    sample.timestamp_ms = now_ms;
    sample.lx = 128;
    sample.ly = 128;

#ifdef __PSP__
    SceCtrlData raw;
    memset(&raw, 0, sizeof(raw));
    int peek_rc = inject_disconnect ? -1 : sceCtrlPeekBufferPositive(&raw, 1);
    if (peek_rc < 0) {
        ctrl->disconnected = true;
        sample.buttons = 0;
        sample.lx = 128;
        sample.ly = 128;
    } else {
        ctrl->disconnected = false;
        sample.buttons = map_psp_buttons(raw.Buttons);
        sample.lx = raw.Lx;
        sample.ly = raw.Ly;
    }
#else
    if (inject_disconnect) {
        ctrl->disconnected = true;
    } else {
        ctrl->disconnected = false;
    }
#endif

    ctrl->samples_read++;
    ctrl->last_sample_ms = now_ms;
    int push_rc = port_pad_push_sample(pad, &sample);
    if (push_rc < 0) {
        ctrl->samples_dropped++;
    }
    return push_rc;
}

int port_psp_controller_run_self_test(char *out_buf, size_t out_cap) {
    if (out_buf == NULL || out_cap == 0) {
        return -1;
    }

    char ptr_buf[512];
    int ptr_rc = port_pointer_run_self_test(ptr_buf, sizeof(ptr_buf));
    if (ptr_rc != 0) {
        snprintf(out_buf, out_cap, "%s", ptr_buf);
        return ptr_rc;
    }

    PortPspController ctrl;
    PortPad pad;
    PortPointer ptr;
    PortPointerSink sink;
    memset(&sink, 0, sizeof(sink));
    port_psp_controller_init(&ctrl);
    port_pad_init(&pad, NULL);
    port_pointer_init(&ptr, 320, 200);

    // Live sample + simulated disconnect recovery + sample-loss instrumentation
    int live_rc = port_psp_controller_sample(&ctrl, &pad, 10, false);
    int disc_rc = port_psp_controller_sample(&ctrl, &pad, 20, true);
    bool disc_flag = ctrl.disconnected;
    int rec_rc = port_psp_controller_sample(&ctrl, &pad, 30, false);
    bool rec_flag = !ctrl.disconnected;

    PortPadAction gp_acts[16];
    size_t gp_count = 0;
    port_pointer_pump_generation(&ptr, &pad, 1, 30, &sink, gp_acts, 16, &gp_count);
    ctrl.pump_generations++;

    if (live_rc < 0 || disc_rc < 0 || !disc_flag || rec_rc < 0 || !rec_flag) {
        snprintf(out_buf, out_cap, "CTRL_ERR: live=%d disc=(%d,%d) rec=(%d,%d)\n",
                 live_rc, disc_rc, (int)disc_flag, rec_rc, (int)rec_flag);
        return -6;
    }

    int written = snprintf(out_buf, out_cap,
                           "%sCTRL_LIVE: samples=%u dropped=%u gens=%u disc_rec=OK\n",
                           ptr_buf, (unsigned)ctrl.samples_read, (unsigned)ctrl.samples_dropped,
                           (unsigned)ctrl.pump_generations);
    if (written < 0 || (size_t)written >= out_cap) {
        return -7;
    }
    return 0;
}

#ifdef SHOCKOLATE_CTRL_HOST_MAIN
int main(void) {
    char buf[1024];
    int rc = port_psp_controller_run_self_test(buf, sizeof(buf));
    if (rc != 0) {
        fprintf(stderr, "CTRL_TEST: FAIL (%d)\n%s", rc, buf);
        return 1;
    }
    printf("%sCTRL_TEST: PASS (0)\n", buf);
    return 0;
}
#endif
