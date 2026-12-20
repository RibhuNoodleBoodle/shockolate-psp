#pragma once

#include <stdbool.h>
#include <stdint.h>

enum ProfileStage { PROF_RENDER, PROF_PHYSICS, PROF_SUBMIT, PROF_FENCE, PROF_SWAP, PROF_STAGES };
uint32_t profile_now(void);
void profile_add(enum ProfileStage stage, uint32_t start);
void profile_frame(bool playing);
void profile_overlay(void);
