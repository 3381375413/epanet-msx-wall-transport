#ifndef MSXTIMING_H
#define MSXTIMING_H

#include "msxtypes.h"

double MSXtiming_wallTimeMs(void);
int MSXtiming_open(void);
void MSXtiming_close(void);
void MSXtiming_beginStep(double simTimeSec);
void MSXtiming_endStep(int errorCode);
void MSXtiming_recordSegments(double simTimeSec);
void MSXtiming_pipeLoopBegin(void);
void MSXtiming_pipeLoopEnd(void);
void MSXtiming_addPipeHydvarWork(double ms);
void MSXtiming_addPipeRateOdeWork(double ms);
void MSXtiming_addPipeEquilNewtonWork(double ms);
void MSXtiming_addPipeFormulaWork(double ms);
void MSXtiming_addPipeMassBalanceWork(double ms);

#endif
