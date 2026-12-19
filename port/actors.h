#ifndef SHOCKOLATE_PORT_ACTORS_H
#define SHOCKOLATE_PORT_ACTORS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PortActorStatus {
    PORT_ACTORS_OK = 0,
    PORT_ACTORS_ERR_INVALID = -1,
    PORT_ACTORS_ERR_FULL = -2,
    PORT_ACTORS_ERR_BLOCKED = -3,
    PORT_ACTORS_ERR_STATE = -4,
    PORT_ACTORS_ERR_WORLD = -5
} PortActorStatus;

#define PORT_ACTORS_MAX_SLOTS 16
#define PORT_ACTORS_MAX_TRACE 128

typedef struct PortActorTickRecord {
    uint16_t tick;
    uint16_t collision_events;
    int32_t x_fix;
    int32_t y_fix;
    int32_t z_fix;
    int32_t hp;
    uint32_t state_hash;
} PortActorTickRecord;

typedef struct PortActorTrace {
    uint32_t count;
    uint32_t dropped;
    PortActorTickRecord records[PORT_ACTORS_MAX_TRACE];
} PortActorTrace;

int port_actors_init(void);
void port_actors_shutdown(void);

int port_actors_spawn_robot(uint16_t obj_id, int32_t x_fix, int32_t y_fix, int32_t z_fix,
                            int32_t mass_fix, int32_t radius_fix, int32_t hp, bool antisocial);
int port_actors_remove_actor(uint16_t obj_id);

int port_actors_step_ai_and_physics(uint16_t obj_id, int32_t target_x_fix, int32_t target_y_fix,
                                    int32_t max_speed_fix, int32_t urgency_fix,
                                    uint32_t dt_ticks, int32_t *out_are_we_there,
                                    uint32_t *out_state_hash);

int port_actors_request_route(uint8_t sx, uint8_t sy, uint8_t dx, uint8_t dy,
                              uint8_t start_z, uint8_t dest_z, bool priority,
                              bool *out_found, uint8_t *out_steps);

int port_actors_fire_beam(int32_t ox_fix, int32_t oy_fix, int32_t oz_fix,
                          int32_t dx_fix, int32_t dy_fix, int32_t dz_fix,
                          int32_t range_fix, int32_t base_damage, uint16_t shooter_obj,
                          uint16_t *out_hit_obj, int32_t *out_hit_x_fix, int32_t *out_damage);

uint32_t port_actors_collision_count(void);
int port_actors_get_actor_state(uint16_t obj_id, int32_t *out_x_fix, int32_t *out_y_fix,
                                int32_t *out_z_fix, int32_t *out_hp);
uint32_t port_actors_trace_crc32(const PortActorTrace *trace);

int port_actors_run_self_test(const char *read_root, char *out_buf, size_t out_cap);

#ifdef __cplusplus
}
#endif

#endif // SHOCKOLATE_PORT_ACTORS_H
