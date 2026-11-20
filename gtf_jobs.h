#pragma once

#include "gtf.h"

const char* gtf_job_name(JobType type);
const char* gtf_job_needs(JobType type);
void gtf_job_start(GTFGame* game, JobType type);
void gtf_job_end(GTFGame* game, const char* reason);
void gtf_job_tick(GTFGame* game);
bool gtf_job_target(GTFGame* game, float* x, float* y);
void gtf_job_npc_killed(GTFGame* game, NpcRole role);
