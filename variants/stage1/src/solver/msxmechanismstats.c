#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "msxmechanismstats.h"

static int Enabled = 0, LinkCount = 0, MaxThreads = 0, Step = 0;
static FILE *StepFile = NULL, *ThreadFile = NULL;
static uint64_t TotalOld, TotalNew, WorkQuadratic, WorkLinear, ActivePipes, MaxNew;
static uint64_t OriginalCandidates, OriginalComparisons, Stage1OldSegments;
static uint64_t Stage1NewSegments, OverlapPairs, WallScalarAccumulations, Stage1UsefulWork;
static uint64_t WallSpeciesCount;
static int CounterOverflow = 0, InputInvalid = 0;
static long double SumNewSquared;
static uint64_t *NewByPipe = NULL, *WorkerChunks = NULL, *WorkerPipes = NULL;
static uint64_t *WorkerOld = NULL, *WorkerNew = NULL;

static int compareUint64(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

void MSXmechanismStats_open(int linkCount, int maxThreads)
{
    const char *enabled = getenv("MSX_MECHANISM_STATS");
    Enabled = (enabled != NULL && strcmp(enabled, "1") == 0);
    if (!Enabled) return;
    LinkCount = linkCount;
    MaxThreads = maxThreads < 1 ? 1 : maxThreads;
    NewByPipe = (uint64_t *)calloc((size_t)LinkCount + 1, sizeof(uint64_t));
    WorkerChunks = (uint64_t *)calloc((size_t)MaxThreads, sizeof(uint64_t));
    WorkerPipes = (uint64_t *)calloc((size_t)MaxThreads, sizeof(uint64_t));
    WorkerOld = (uint64_t *)calloc((size_t)MaxThreads, sizeof(uint64_t));
    WorkerNew = (uint64_t *)calloc((size_t)MaxThreads, sizeof(uint64_t));
    StepFile = fopen("msx_mechanism_step_stats.csv", "w");
    ThreadFile = fopen("msx_mechanism_thread_stats.csv", "w");
    if (!NewByPipe || !WorkerChunks || !WorkerPipes || !WorkerOld || !WorkerNew ||
        !StepFile || !ThreadFile)
    {
        MSXmechanismStats_close();
        return;
    }
    fprintf(StepFile, "step_index,active_pipe_count,total_old_segments,total_new_segments,work_quadratic,work_linear,original_restart_candidates,original_restart_comparisons,stage1_old_segments,stage1_new_segments,overlap_pairs,wall_species_count,wall_scalar_accumulations,stage1_useful_work,mean_new_segments_per_active_pipe,nnew_cv,p95_new_segments_per_active_pipe,max_new_segments_per_active_pipe,longest_pipe_new_segment_share,wall_shift_threads,chunk_size,target_chunk_count,chunk_mode,counter_overflow,input_invalid\n");
    fprintf(ThreadFile, "step_index,thread_id,active,chunk_count,pipe_count,old_segments,new_segments,new_segment_share\n");
}

void MSXmechanismStats_close(void)
{
    if (StepFile) fclose(StepFile);
    if (ThreadFile) fclose(ThreadFile);
    StepFile = ThreadFile = NULL;
    free(NewByPipe); free(WorkerChunks); free(WorkerPipes); free(WorkerOld); free(WorkerNew);
    NewByPipe = WorkerChunks = WorkerPipes = WorkerOld = WorkerNew = NULL;
    Enabled = 0;
}

int MSXmechanismStats_isEnabled(void) { return Enabled; }

void MSXmechanismStats_markInvalidInput(void)
{
    if (Enabled) InputInvalid = 1;
}

void MSXmechanismStats_beginStep(void)
{
    if (!Enabled) return;
    TotalOld = TotalNew = WorkQuadratic = WorkLinear = ActivePipes = MaxNew = 0;
    OriginalCandidates = OriginalComparisons = Stage1OldSegments = 0;
    Stage1NewSegments = OverlapPairs = WallScalarAccumulations = Stage1UsefulWork = 0;
    WallSpeciesCount = 0;
    CounterOverflow = InputInvalid = 0;
    SumNewSquared = 0.0;
    memset(NewByPipe, 0, ((size_t)LinkCount + 1) * sizeof(uint64_t));
    memset(WorkerChunks, 0, (size_t)MaxThreads * sizeof(uint64_t));
    memset(WorkerPipes, 0, (size_t)MaxThreads * sizeof(uint64_t));
    memset(WorkerOld, 0, (size_t)MaxThreads * sizeof(uint64_t));
    memset(WorkerNew, 0, (size_t)MaxThreads * sizeof(uint64_t));
}

static void addChecked(uint64_t *target, uint64_t value)
{
    if (UINT64_MAX - *target < value) CounterOverflow = 1;
    else *target += value;
}

void MSXmechanismStats_recordPipe(uint64_t oldSegments, uint64_t newSegments,
    uint64_t originalCandidates, uint64_t originalComparisons,
    uint64_t stage1OldSegments, uint64_t stage1NewSegments,
    uint64_t overlapPairs, uint64_t wallSpecies)
{
    if (!Enabled || ActivePipes >= (uint64_t)LinkCount) return;
    NewByPipe[ActivePipes++] = newSegments;
    addChecked(&TotalOld, oldSegments); addChecked(&TotalNew, newSegments);
    SumNewSquared += (long double)newSegments * (long double)newSegments;
    if (newSegments != 0 && oldSegments > UINT64_MAX / newSegments) CounterOverflow = 1;
    else addChecked(&WorkQuadratic, oldSegments * newSegments);
    if (UINT64_MAX - oldSegments < newSegments) CounterOverflow = 1;
    else addChecked(&WorkLinear, oldSegments + newSegments);
    addChecked(&OriginalCandidates, originalCandidates);
    addChecked(&OriginalComparisons, originalComparisons);
    addChecked(&Stage1OldSegments, stage1OldSegments);
    addChecked(&Stage1NewSegments, stage1NewSegments);
    addChecked(&OverlapPairs, overlapPairs);
    if (WallSpeciesCount == 0) WallSpeciesCount = wallSpecies;
    else if (WallSpeciesCount != wallSpecies) InputInvalid = 1;
    if (wallSpecies != 0 && overlapPairs > UINT64_MAX / wallSpecies) CounterOverflow = 1;
    else addChecked(&WallScalarAccumulations, overlapPairs * wallSpecies);
    if (UINT64_MAX - stage1OldSegments < stage1NewSegments ||
        UINT64_MAX - stage1OldSegments - stage1NewSegments < overlapPairs * wallSpecies)
        CounterOverflow = 1;
    else addChecked(&Stage1UsefulWork, stage1OldSegments + stage1NewSegments + overlapPairs * wallSpecies);
    if (newSegments > MaxNew) MaxNew = newSegments;
}

void MSXmechanismStats_recordWorker(int threadId, uint64_t chunkCount,
    uint64_t pipeCount, uint64_t oldSegments, uint64_t newSegments)
{
    if (!Enabled || threadId < 0 || threadId >= MaxThreads) return;
    WorkerChunks[threadId] = chunkCount; WorkerPipes[threadId] = pipeCount;
    WorkerOld[threadId] = oldSegments; WorkerNew[threadId] = newSegments;
}

void MSXmechanismStats_endStep(int wallThreads, int chunkSize,
    int targetChunkCount, int fixed64, int emitWorkerRows)
{
    uint64_t p95 = 0;
    double mean = 0.0, cv = 0.0;
    int i;
    if (!Enabled) return;
    if (ActivePipes > 0)
    {
        uint64_t rank = (95 * ActivePipes + 99) / 100;
        qsort(NewByPipe, (size_t)ActivePipes, sizeof(uint64_t), compareUint64);
        p95 = NewByPipe[rank - 1];
        mean = (double)TotalNew / ActivePipes;
        if (mean > 0.0)
        {
            double variance = (double)(SumNewSquared / ActivePipes) - mean * mean;
            if (variance < 0.0) variance = 0.0;
            cv = sqrt(variance) / mean;
        }
    }
    fprintf(StepFile, "%d,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%.9g,%.9g,%llu,%llu,%.9g,%d,%d,%d,%s,%d,%d\n",
        Step++, (unsigned long long)ActivePipes, (unsigned long long)TotalOld,
        (unsigned long long)TotalNew, (unsigned long long)WorkQuadratic,
        (unsigned long long)WorkLinear, (unsigned long long)OriginalCandidates,
        (unsigned long long)OriginalComparisons, (unsigned long long)Stage1OldSegments,
        (unsigned long long)Stage1NewSegments, (unsigned long long)OverlapPairs,
        (unsigned long long)WallSpeciesCount,
        (unsigned long long)WallScalarAccumulations, (unsigned long long)Stage1UsefulWork,
        mean, cv,
        (unsigned long long)p95, (unsigned long long)MaxNew,
        TotalNew ? (double)MaxNew / TotalNew : 0.0, wallThreads, chunkSize,
        targetChunkCount, fixed64 ? "fixed64" : "adaptive", CounterOverflow, InputInvalid);
    if (emitWorkerRows)
    {
        for (i=0; i<wallThreads && i<MaxThreads; i++)
            fprintf(ThreadFile, "%d,%d,%d,%llu,%llu,%llu,%llu,%.9g\n", Step-1, i,
                WorkerPipes[i] > 0 ? 1 : 0, (unsigned long long)WorkerChunks[i],
                (unsigned long long)WorkerPipes[i], (unsigned long long)WorkerOld[i],
                (unsigned long long)WorkerNew[i], TotalNew ? (double)WorkerNew[i] / TotalNew : 0.0);
    }
    fflush(StepFile); fflush(ThreadFile);
}
