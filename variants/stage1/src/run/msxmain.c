/*******************************************************************************
**  MODULE:        MSXMAIN.C
**  PROJECT:       EPANET-MSX
**  DESCRIPTION:   Main module of the EPANET Multi-Species Extension toolkit.
**  AUTHORS:       see AUTHORS
**  Copyright:     see AUTHORS
**  License:       see LICENSE
**  VERSION:       2.0.00
**  LAST UPDATE:   08/30/2022
**
**  EPANET-MSX is an extension of the EPANET program for modeling the fate
**  and transport of multiple interacting chemical species within a water
**  distribution system over an extended period of operation. This module
**  provides a main function for producing a stand-alone console
**  application version of EPANET-MSX. It is not needed when compiling
**  EPANET-MSX into a dynamic link library (DLL) of callable functions.
**
**  To use either the console version or the DLL a user must prepare a
**  regular EPANET input file that describes the pipe network layout
**  and its hydraulic properties as well as a special EPANET-MSX input file
**  that names the chemical species being modeled and specifies the reaction
**  rate and equilbrium expressions that define their chemical behavior. The
**  format of these files is described in the EPANET and EPANET-MSX Users
**  Manuals, respectively.
*******************************************************************************/

#include <stdlib.h>
#include <stdio.h>
#include <float.h>
#include <time.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#include <windows.h>
#endif
#include "epanet2.h"                   // EPANET toolkit header file
#include "epanetmsx.h"                 // EPANET-MSX toolkit header file
#include <math.h>

static double wall_time_ms(void)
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

static void strip_eol(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r')) s[--n] = '\0';
}

static void finalize_timing_csv(
    const char *filename, double startup_ms, double epanet_open_ms,
    double msx_open_ms, double hydraulics_ms, double initialization_ms,
    double quality_step_ms, double report_ms, double binary_write_ms,
    double cleanup_ms, double process_total_ms)
{
    char header[4096];
    char total[4096];
    char extra[4][4096];
    int extraCount = 0;
    int i;
    FILE *f = fopen(filename, "rt");
    if (!f) return;
    if (!fgets(header, sizeof(header), f) || !fgets(total, sizeof(total), f))
    {
        fclose(f);
        return;
    }
    while (extraCount < 4 && fgets(extra[extraCount], sizeof(extra[extraCount]), f))
    {
        strip_eol(extra[extraCount]);
        extraCount++;
    }
    fclose(f);
    strip_eol(header);
    strip_eol(total);
    f = fopen(filename, "wt");
    if (!f) return;
    fprintf(f, "%s,startup_ms,epanet_open_ms,msx_open_ms,hydraulics_ms,initialization_ms,quality_step_ms,report_ms,binary_write_ms,cleanup_ms,process_total_ms\n", header);
    fprintf(f, "%s,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f\n",
        total, startup_ms, epanet_open_ms, msx_open_ms, hydraulics_ms,
        initialization_ms, quality_step_ms, report_ms, binary_write_ms,
        cleanup_ms, process_total_ms);
    fprintf(f, "UNIT,count,s,flag,flag,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms,code,ms,ms,ms,ms,ms,ms,ms,ms,ms,ms\n");
    fprintf(f, "TITLE,水质输运子步累计数,最终模拟时间秒,是否采用全耦合,平衡计算是否嵌入ODE,输运子步累计墙钟时间,React总墙钟时间,Advect阶段墙钟时间,Advect跳过和循环固定开销,Advect新入口segment分配时间,Advect新入口WALL浓度计算时间,Advect已有segment WALL平移更新时间,Mix阶段墙钟时间,Release阶段墙钟时间,Disperse阶段墙钟时间,dispersion_pipe墙钟时间,solve_nodequal墙钟时间,segqual_update墙钟时间,React管段RATE容差准备时间,React管段循环墙钟时间,React水池RATE容差准备时间,React水池循环墙钟时间,React错误检查时间,React无法归类剩余时间,首个错误码,程序入口至EPANET打开前,EPANET输入打开,MSX输入打开,水力计算及结果保存,MSX水质初始化,全部MSXstep调用,MSX报告生成,二进制结果写盘,MSX和EPANET清理,程序入口至清理完成\n");
#if 0
    fprintf(f, "TITLE,水质输运子步累计数,最终模拟时间_秒,是否采用全耦合,平衡计算是否嵌入ODE,输运子步累计墙钟时间,React总墙钟时间,Advect阶段墙钟时间,Mix阶段墙钟时间,Release阶段墙钟时间,Disperse阶段墙钟时间,React管段RATE容差准备时间,React管段并行循环墙钟时间,React水池RATE容差准备时间,React水池循环墙钟时间,React错误检查时间,React无法归类剩余时间,首个错误码,程序入口至EPANET打开前,EPANET输入打开,MSX输入打开,水力计算及结果保存,MSX水质初始化,全部MSXstep调用,MSX报告生成,二进制结果写盘,MSX和EPANET清理,程序入口至清理完成\n");
#endif
    for (i = 0; i < extraCount; i++)
    {
        fprintf(f, "%s\n", extra[i]);
    }
    fclose(f);
}

int main(int argc, char* argv[])
/*
**  Purpose:
**    main function for the console version of EPANET-MSX.
**
**  Input:
**    argc = number of command line arguments
**    argv = array of command line arguments.
**
**  Returns:
**    an error code (or 0 for no error).
**
**  Notes:
**    The command line arguments are:
**     - the name of the regular EPANET input data file
**     - the name of the EPANET-MSX input file
**     - the name of a report file that will contain status
**       messages and output results
**     - optionally, the name of an output file that will
**       contain water quality results in binary format.
*/
{
    int    err, done = 1;
    double t, tleft;
    long   oldHour, newHour;
    char* inpFile, * repFile, * outFile;
    double totalStartMs = wall_time_ms();
    double stageStartMs;
    double startupMs = 0.0, epanetOpenMs = 0.0, msxOpenMs = 0.0;
    double hydraulicsMs = 0.0, initializationMs = 0.0, qualityStepMs = 0.0;
    double reportMs = 0.0, binaryWriteMs = 0.0, cleanupMs = 0.0;
    double processTotalMs = 0.0;

    // --- check command line arguments

    if (argc < 4 || argc > 5)
    {
        printf("\nInvalid command line arguments:\n\n");
        printf("usage: runepanetmsx <inp_file> <msx_file> <report_file> [binary_output_file]\n");
        return 0;
    }
    inpFile = argv[1];
    repFile = argv[3];
    if (argc == 5) {
        outFile = argv[4];
    }
    else {
        outFile = "";
    }

    // --- open EPANET file

    printf("\n... EPANET-MSX Version 2.0.0\n");                                  
    printf("\n  o Processing EPANET input file");
    startupMs = wall_time_ms() - totalStartMs;
    stageStartMs = wall_time_ms();
    err = ENopen(inpFile, repFile, outFile);
    epanetOpenMs = wall_time_ms() - stageStartMs;
    printf("\nTIMING,module=ENopen,seconds=%.6f", epanetOpenMs / 1000.0);
    do
    {
        if (err)
        {
            printf("\n\n... Cannot read EPANET file; error code = %d\n", err);
            ENclose();
            return err;
        }

        // --- open the MSX input file

        printf("\n  o Processing MSX input file   ");
        stageStartMs = wall_time_ms();
        err = MSXopen(argv[2]);
        msxOpenMs = wall_time_ms() - stageStartMs;
        printf("\nTIMING,module=MSXopen,seconds=%.6f", msxOpenMs / 1000.0);
        if (err)
        {
            printf("\n\n... Cannot read EPANET-MSX file; error code = %d\n", err);
            break;
        }

        //--- solve hydraulics

        printf("\n  o Computing network hydraulics");
        stageStartMs = wall_time_ms();
        err = MSXsolveH();
        hydraulicsMs = wall_time_ms() - stageStartMs;
        printf("\nTIMING,module=MSXsolveH,seconds=%.6f", hydraulicsMs / 1000.0);
        if (err)
        {
            printf("\n\n... Cannot obtain network hydraulics; error code = %d\n", err);
            break;
        }

        //--- Initialize the multi-species analysis

        printf("\n  o Initializing network water quality");
        stageStartMs = wall_time_ms();
        err = MSXinit(1);
        initializationMs = wall_time_ms() - stageStartMs;
        printf("\nTIMING,module=MSXinit,seconds=%.6f", initializationMs / 1000.0);
        if (err)
        {
            printf("\n\n... Cannot initialize EPANET-MSX; error code = %d\n", err);
            break;
        }
        t = 0;
        oldHour = -1;
        newHour = 0;
        printf("\n");

        //--- Run the multi-species analysis at each time step

        do
        {
            if (oldHour != newHour)
            {
                printf("\r  o Computing water quality at hour %d", newHour);
                oldHour = newHour;
            }
            stageStartMs = wall_time_ms();
            err = MSXstep(&t, &tleft);
            qualityStepMs += wall_time_ms() - stageStartMs;
            newHour = (long)(t / 3600.);

        } while (!err && tleft > 0);
        printf("\nTIMING,module=MSXstep_total,seconds=%.6f", qualityStepMs / 1000.0);
        if (err)
        {
            printf("\n\n... EPANET-MSX runtime error; error code = %d\n", err);
            break;
        }
        else
            printf("\r  o Computing water quality at hour %d", (long)(t / 3600.));

        // --- report results

        printf("\n  o Reporting water quality results");
        stageStartMs = wall_time_ms();
        err = MSXreport();
        reportMs = wall_time_ms() - stageStartMs;
        printf("\nTIMING,module=MSXreport,seconds=%.6f", reportMs / 1000.0);
        if (err)
        {
            printf("\n\n... EPANET-MSX report writer error; error code = %d\n", err);
            break;
        }

        // --- save results to binary file if a file name was provided

        if (argc >= 5)
        {
            stageStartMs = wall_time_ms();
            err = MSXsaveoutfile(argv[4]);
            binaryWriteMs = wall_time_ms() - stageStartMs;
            printf("\nTIMING,module=MSXsaveoutfile,seconds=%.6f", binaryWriteMs / 1000.0);
            if (err > 0)
            {
                printf("\n\n... Cannot save EPANET-MSX results file; error code = %d\n", err);
                break;
            }
        }

    } while (!done);

    //--- Close both the multi-species & EPANET systems

    stageStartMs = wall_time_ms();
    MSXclose();
    ENclose();
    cleanupMs = wall_time_ms() - stageStartMs;
    processTotalMs = wall_time_ms() - totalStartMs;
    finalize_timing_csv("msx_timing.csv", startupMs, epanetOpenMs, msxOpenMs,
        hydraulicsMs, initializationMs, qualityStepMs, reportMs, binaryWriteMs,
        cleanupMs, processTotalMs);
    printf("\nTIMING,module=cleanup,seconds=%.6f", cleanupMs / 1000.0);
    printf("\nTIMING,module=total,seconds=%.6f", processTotalMs / 1000.0);
    if (!err) printf("\n\n... EPANET-MSX completed successfully.");
    printf("\n");
    return err;
}
