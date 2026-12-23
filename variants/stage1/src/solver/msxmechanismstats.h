#ifndef MSXMECHANISMSTATS_H
#define MSXMECHANISMSTATS_H

#include <stdint.h>

void MSXmechanismStats_open(int linkCount, int maxThreads);
void MSXmechanismStats_close(void);
int MSXmechanismStats_isEnabled(void);
void MSXmechanismStats_markInvalidInput(void);
void MSXmechanismStats_beginStep(void);
void MSXmechanismStats_recordPipe(uint64_t oldSegments, uint64_t newSegments,
    uint64_t originalCandidates, uint64_t originalComparisons,
    uint64_t stage1OldSegments, uint64_t stage1NewSegments,
    uint64_t overlapPairs, uint64_t wallSpecies);
void MSXmechanismStats_recordWorker(int threadId, uint64_t chunkCount,
    uint64_t pipeCount, uint64_t oldSegments, uint64_t newSegments);
void MSXmechanismStats_endStep(int wallThreads, int chunkSize,
    int targetChunkCount, int fixed64, int emitWorkerRows);

#endif
