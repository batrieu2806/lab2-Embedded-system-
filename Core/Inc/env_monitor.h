/*
 * env_monitor.h
 * Environmental Monitoring System (Chapter 6 – Exercise 1)
 *
 * Public API:
 *   EnvMonitor_Init();   // call once
 *   EnvMonitor_Tick();   // call repeatedly in while(1)
 */

#ifndef __ENV_MONITOR_H__
#define __ENV_MONITOR_H__

#ifdef __cplusplus
extern "C" {
#endif

void EnvMonitor_Init(void);
void EnvMonitor_Tick(void);

#ifdef __cplusplus
}
#endif

#endif // __ENV_MONITOR_H__
