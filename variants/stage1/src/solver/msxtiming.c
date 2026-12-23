#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#include <windows.h>
#else
#include <time.h>
#endif

#include "msxtiming.h"

#ifdef _OPENMP
#include <omp.h>
#endif

extern MSXproject MSX;

static FILE *TimingFile = NULL;
static FILE *SegmentStatsFile = NULL;
#define DATASET_BUFFER_MAX (64u * 1024u * 1024u)
static char *StepDatasetBuffer = NULL;
static size_t StepDatasetLength = 0;
static size_t StepDatasetCapacity = 0;
static int StepDatasetFailed = 0;
static int DatasetWorkloadCapture = 0;
static long long StepCount = 0;
static long long SegmentStatsStepCount = 0;
static int PipeLoopActive = 0;
static double StepStartMs = 0.0;
static double SegmentStatsOverheadMs = 0.0;
static int DatasetEnabled = 0;
static int PendingActivePipes = 0;
static long long PendingTotalSegments = 0;
static char DatasetVariant[64] = "unknown";
static char DatasetSourceTree[128] = "unknown";
static char DatasetRunId[128] = "unknown";
static MSXTiming TotalTiming;

static int appendDatasetText(const char *text, size_t length)
{
    size_t required, capacity;
    char *buffer;
    if (!DatasetEnabled || StepDatasetFailed) return 0;
    if (length > DATASET_BUFFER_MAX || StepDatasetLength > DATASET_BUFFER_MAX - length)
    {
        StepDatasetFailed = 1;
        return 0;
    }
    required = StepDatasetLength + length;
    if (required > StepDatasetCapacity)
    {
        capacity = StepDatasetCapacity ? StepDatasetCapacity : 4096u;
        while (capacity < required)
        {
            if (capacity > DATASET_BUFFER_MAX / 2u) { capacity = DATASET_BUFFER_MAX; break; }
            capacity *= 2u;
        }
        if (capacity < required || capacity > DATASET_BUFFER_MAX)
        {
            StepDatasetFailed = 1;
            return 0;
        }
        buffer = (char *)realloc(StepDatasetBuffer, capacity);
        if (!buffer)
        {
            StepDatasetFailed = 1;
            return 0;
        }
        StepDatasetBuffer = buffer;
        StepDatasetCapacity = capacity;
    }
    memcpy(StepDatasetBuffer + StepDatasetLength, text, length);
    StepDatasetLength = required;
    return 1;
}

static int appendDatasetLine(const char *line)
{
    return appendDatasetText(line, strlen(line));
}

double MSXtiming_wallTimeMs(void)
{
#ifdef _WIN32
    LARGE_INTEGER counter, frequency;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&counter);
    return 1000.0 * (double)counter.QuadPart / (double)frequency.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return 1000.0 * (double)ts.tv_sec + (double)ts.tv_nsec / 1000000.0;
#endif
}

int MSXtiming_open(void)
{
    const char *enabled;
    const char *value;
    MSXtiming_close();
    StepCount = 0;
    SegmentStatsStepCount = 0;
    SegmentStatsOverheadMs = 0.0;
    StepDatasetLength = 0;
    StepDatasetCapacity = 0;
    StepDatasetFailed = 0;
    free(StepDatasetBuffer);
    StepDatasetBuffer = NULL;
    DatasetWorkloadCapture = 0;
    memset(&TotalTiming, 0, sizeof(TotalTiming));
    TimingFile = fopen("msx_timing.csv", "wt");
    if (!TimingFile) return ERR_IO_OUT_FILE;
    SegmentStatsFile = fopen("msx_segment_stats.csv", "wt");
    if (!SegmentStatsFile)
    {
        fclose(TimingFile);
        TimingFile = NULL;
        return ERR_IO_OUT_FILE;
    }
    enabled = getenv("MSX_TIME_STEP_DATASET");
    DatasetEnabled = enabled && strcmp(enabled, "1") == 0;
    if (DatasetEnabled)
    {
        value = getenv("MSX_TIME_STEP_VARIANT");
        if (value) { strncpy(DatasetVariant, value, sizeof(DatasetVariant)-1); DatasetVariant[sizeof(DatasetVariant)-1] = '\0'; }
        value = getenv("MSX_TIME_STEP_SOURCE_TREE");
        if (value) { strncpy(DatasetSourceTree, value, sizeof(DatasetSourceTree)-1); DatasetSourceTree[sizeof(DatasetSourceTree)-1] = '\0'; }
        value = getenv("MSX_TIME_STEP_RUN_ID");
        if (value) { strncpy(DatasetRunId, value, sizeof(DatasetRunId)-1); DatasetRunId[sizeof(DatasetRunId)-1] = '\0'; }
        DatasetWorkloadCapture = getenv("MSX_MECHANISM_STATS") && strcmp(getenv("MSX_MECHANISM_STATS"), "1") == 0;
    }
    fprintf(TimingFile,
        "record,step_count,sim_time_sec,full_coupling,equil_time_embedded,total_ms,react_ms,advect_ms,"
        "advect_skip_overhead_ms,advect_newseg_ms,advect_wall_newseg_ms,advect_wall_shift_ms,"
        "mix_ms,release_ms,disperse_ms,dispersion_pipe_ms,solve_nodequal_ms,segqual_update_ms,"
        "react_pipe_tol_ms,react_pipe_loop_ms,react_tank_tol_ms,"
        "react_tank_loop_ms,react_error_check_ms,react_other_ms,error_code\n");
    fprintf(SegmentStatsFile,
        "record,quality_step,sim_time_sec,active_pipe_count,active_chunks_64,total_segment_count,"
        "mean_segments_per_active_pipe,max_segments_per_active_pipe,max_mean_ratio,stats_overhead_ms\n");
    if (DatasetEnabled)
        appendDatasetLine(
            "record,step_index,sim_time_sec,error_code,total_ms,advect_ms,advect_wall_newseg_ms,"
            "advect_wall_shift_ms,active_pipe_count,total_segment_count,variant,source_tree,run_id,workload_mode\n");
    return 0;
}

void MSXtiming_close(void)
{
    if (TimingFile)
    {
        double reactKnown = TotalTiming.react_pipe_tol_ms + TotalTiming.react_pipe_loop_ms +
            TotalTiming.react_tank_tol_ms + TotalTiming.react_tank_loop_ms +
            TotalTiming.react_error_check_ms + TotalTiming.react_other_ms;
        double reactDiff = TotalTiming.react_ms - reactKnown;
        double workTotal = TotalTiming.pipe_hydvar_work_ms + TotalTiming.pipe_rateode_work_ms +
            TotalTiming.pipe_equilnewton_work_ms + TotalTiming.pipe_formula_work_ms +
            TotalTiming.pipe_massbalance_work_ms;
        double hydvarShare = 0.0, rateOdeShare = 0.0, equilShare = 0.0;
        double formulaShare = 0.0, massBalanceShare = 0.0, shareSum = 0.0;
        if (workTotal > 0.0)
        {
            hydvarShare = TotalTiming.react_pipe_loop_ms * TotalTiming.pipe_hydvar_work_ms / workTotal;
            rateOdeShare = TotalTiming.react_pipe_loop_ms * TotalTiming.pipe_rateode_work_ms / workTotal;
            equilShare = TotalTiming.react_pipe_loop_ms * TotalTiming.pipe_equilnewton_work_ms / workTotal;
            formulaShare = TotalTiming.react_pipe_loop_ms * TotalTiming.pipe_formula_work_ms / workTotal;
            massBalanceShare = TotalTiming.react_pipe_loop_ms * TotalTiming.pipe_massbalance_work_ms / workTotal;
        }
        shareSum = hydvarShare + rateOdeShare + equilShare + formulaShare + massBalanceShare;
        fprintf(TimingFile,
            "TOTAL,%lld,%.6f,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%d\n",
            TotalTiming.step_count, TotalTiming.sim_time_sec,
            TotalTiming.full_coupling, TotalTiming.equil_time_embedded,
            TotalTiming.total_ms, TotalTiming.react_ms, TotalTiming.advect_ms,
            TotalTiming.advect_skip_overhead_ms, TotalTiming.advect_newseg_ms,
            TotalTiming.advect_wall_newseg_ms, TotalTiming.advect_wall_shift_ms,
            TotalTiming.mix_ms, TotalTiming.release_ms, TotalTiming.disperse_ms,
            TotalTiming.dispersion_pipe_ms, TotalTiming.solve_nodequal_ms,
            TotalTiming.segqual_update_ms,
            TotalTiming.react_pipe_tol_ms, TotalTiming.react_pipe_loop_ms,
            TotalTiming.react_tank_tol_ms, TotalTiming.react_tank_loop_ms,
            TotalTiming.react_error_check_ms, TotalTiming.react_other_ms,
            TotalTiming.error_code);
        fprintf(TimingFile,
            "react_detail_record,react_total_ms,react_pipe_tol_ms,react_pipe_loop_ms,react_tank_tol_ms,react_tank_loop_ms,react_error_check_ms,react_other_ms,check_sum_ms,check_diff_ms\n");
        fprintf(TimingFile,
            "REACT_MAIN_WALL_MS,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.9f\n",
            TotalTiming.react_ms, TotalTiming.react_pipe_tol_ms, TotalTiming.react_pipe_loop_ms,
            TotalTiming.react_tank_tol_ms, TotalTiming.react_tank_loop_ms,
            TotalTiming.react_error_check_ms, TotalTiming.react_other_ms, reactKnown, reactDiff);
        fprintf(TimingFile,
            "react_pipe_loop_detail_record,pipe_loop_wall_ms,work_total_ms,work_hydvar_ms,work_rateode_ms,work_equilnewton_ms,work_formula_ms,work_massbalance_ms,wallshare_hydvar_ms,wallshare_rateode_ms,wallshare_equilnewton_ms,wallshare_formula_ms,wallshare_massbalance_ms,wallshare_sum_ms,wallshare_diff_ms\n");
        fprintf(TimingFile,
            "REACT_PIPELOOP_WALL_SHARE_MS,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.9f\n",
            TotalTiming.react_pipe_loop_ms, workTotal,
            TotalTiming.pipe_hydvar_work_ms, TotalTiming.pipe_rateode_work_ms,
            TotalTiming.pipe_equilnewton_work_ms, TotalTiming.pipe_formula_work_ms,
            TotalTiming.pipe_massbalance_work_ms,
            hydvarShare, rateOdeShare, equilShare, formulaShare, massBalanceShare, shareSum,
            TotalTiming.react_pipe_loop_ms - shareSum);
        fclose(TimingFile);
    }
    TimingFile = NULL;
    if (SegmentStatsFile)
    {
        fprintf(SegmentStatsFile, "SUMMARY,%lld,,,,,,,,%.6f\n",
            SegmentStatsStepCount, SegmentStatsOverheadMs);
        fclose(SegmentStatsFile);
    }
    SegmentStatsFile = NULL;
    if (DatasetEnabled && !StepDatasetFailed && StepDatasetBuffer)
    {
        FILE *datasetFile = fopen("msx_time_step_workload.csv", "wt");
        if (datasetFile)
        {
            fwrite(StepDatasetBuffer, 1, StepDatasetLength, datasetFile);
            fclose(datasetFile);
        }
    }
    free(StepDatasetBuffer);
    StepDatasetBuffer = NULL;
    StepDatasetLength = StepDatasetCapacity = 0;
    StepDatasetFailed = 0;
    DatasetWorkloadCapture = 0;
    DatasetEnabled = 0;
}

void MSXtiming_recordSegments(double simTimeSec)
{
    int k, activePipes = 0, maxSegments = 0;
    long long totalSegments = 0;
    double startMs = MSXtiming_wallTimeMs();
    Pseg seg;

    if (!SegmentStatsFile && !DatasetEnabled) return;
    for (k = 1; k <= MSX.Nobjects[LINK]; k++)
    {
        int segmentCount = 0;
        if (MSX.Link[k].len == 0.0 || MSX.Q[k] == 0.0) continue;
        activePipes++;
        for (seg = MSX.FirstSeg[k]; seg != NULL; seg = seg->prev) segmentCount++;
        totalSegments += segmentCount;
        if (segmentCount > maxSegments) maxSegments = segmentCount;
    }
    SegmentStatsStepCount++;
    PendingActivePipes = activePipes;
    PendingTotalSegments = totalSegments;
    {
        double meanSegments = activePipes > 0 ? (double)totalSegments / activePipes : 0.0;
        double maxMeanRatio = meanSegments > 0.0 ? maxSegments / meanSegments : 0.0;
        fprintf(SegmentStatsFile, "STEP,%lld,%.6f,%d,%d,%lld,%.9f,%d,%.9f,\n",
            SegmentStatsStepCount, simTimeSec, activePipes, (activePipes + 63) / 64,
            totalSegments, meanSegments, maxSegments, maxMeanRatio);
    }
    SegmentStatsOverheadMs += MSXtiming_wallTimeMs() - startMs;
}

void MSXtiming_beginStep(double simTimeSec)
{
    MSXTiming *t = &MSX.TimingRecord;
    memset(t, 0, sizeof(*t));
    StepCount++;
    t->step_count = StepCount;
    t->sim_time_sec = simTimeSec;
    t->full_coupling = (MSX.Coupling == FULL_COUPLING);
    t->equil_time_embedded = t->full_coupling;
    t->active_pipe_count = PendingActivePipes;
    t->total_segment_count = PendingTotalSegments;
    StepStartMs = MSXtiming_wallTimeMs();
}

void MSXtiming_endStep(int errorCode)
{
    MSXTiming *t = &MSX.TimingRecord;
    t->total_ms = MSXtiming_wallTimeMs() - StepStartMs;
    t->error_code = errorCode;
    if (DatasetEnabled)
    {
        char line[1024];
        int length = snprintf(line, sizeof(line),
            "STEP,%lld,%.6f,%d,%.9f,%.9f,%.9f,%.9f,%d,%lld,%s,%s,%s,%s\n",
            t->step_count, t->sim_time_sec, t->error_code, t->total_ms,
            t->advect_ms, t->advect_wall_newseg_ms, t->advect_wall_shift_ms,
            t->active_pipe_count, t->total_segment_count, DatasetVariant,
            DatasetSourceTree, DatasetRunId,
            DatasetWorkloadCapture ? "workload_capture" : "runtime_only");
        if (length < 0 || (size_t)length >= sizeof(line)) StepDatasetFailed = 1;
        else appendDatasetLine(line);
    }
    TotalTiming.step_count = StepCount;
    TotalTiming.sim_time_sec = t->sim_time_sec;
    TotalTiming.full_coupling |= t->full_coupling;
    TotalTiming.equil_time_embedded |= t->equil_time_embedded;
    TotalTiming.total_ms += t->total_ms;
    TotalTiming.react_ms += t->react_ms;
    TotalTiming.advect_ms += t->advect_ms;
    TotalTiming.advect_skip_overhead_ms += t->advect_skip_overhead_ms;
    TotalTiming.advect_newseg_ms += t->advect_newseg_ms;
    TotalTiming.advect_wall_newseg_ms += t->advect_wall_newseg_ms;
    TotalTiming.advect_wall_shift_ms += t->advect_wall_shift_ms;
    TotalTiming.mix_ms += t->mix_ms;
    TotalTiming.release_ms += t->release_ms;
    TotalTiming.disperse_ms += t->disperse_ms;
    TotalTiming.dispersion_pipe_ms += t->dispersion_pipe_ms;
    TotalTiming.solve_nodequal_ms += t->solve_nodequal_ms;
    TotalTiming.segqual_update_ms += t->segqual_update_ms;
    TotalTiming.react_pipe_tol_ms += t->react_pipe_tol_ms;
    TotalTiming.react_pipe_loop_ms += t->react_pipe_loop_ms;
    TotalTiming.react_tank_tol_ms += t->react_tank_tol_ms;
    TotalTiming.react_tank_loop_ms += t->react_tank_loop_ms;
    TotalTiming.react_error_check_ms += t->react_error_check_ms;
    TotalTiming.react_other_ms += t->react_other_ms;
    TotalTiming.pipe_hydvar_work_ms += t->pipe_hydvar_work_ms;
    TotalTiming.pipe_rateode_work_ms += t->pipe_rateode_work_ms;
    TotalTiming.pipe_equilnewton_work_ms += t->pipe_equilnewton_work_ms;
    TotalTiming.pipe_formula_work_ms += t->pipe_formula_work_ms;
    TotalTiming.pipe_massbalance_work_ms += t->pipe_massbalance_work_ms;
    if (!TotalTiming.error_code && errorCode) TotalTiming.error_code = errorCode;
}

void MSXtiming_pipeLoopBegin(void) { PipeLoopActive = 1; }
void MSXtiming_pipeLoopEnd(void) { PipeLoopActive = 0; }

static void addTime(double *field, double ms)
{
    if (!PipeLoopActive) return;
#ifdef _OPENMP
#pragma omp atomic
#endif
    *field += ms;
}

void MSXtiming_addPipeHydvarWork(double ms) { addTime(&MSX.TimingRecord.pipe_hydvar_work_ms, ms); }
void MSXtiming_addPipeRateOdeWork(double ms) { addTime(&MSX.TimingRecord.pipe_rateode_work_ms, ms); }
void MSXtiming_addPipeEquilNewtonWork(double ms) { addTime(&MSX.TimingRecord.pipe_equilnewton_work_ms, ms); }
void MSXtiming_addPipeFormulaWork(double ms) { addTime(&MSX.TimingRecord.pipe_formula_work_ms, ms); }
void MSXtiming_addPipeMassBalanceWork(double ms) { addTime(&MSX.TimingRecord.pipe_massbalance_work_ms, ms); }
