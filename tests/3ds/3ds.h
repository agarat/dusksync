/* What background.c uses of the 3DS, simulated by tests/background.c. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t s64;
typedef uint8_t u8;
typedef int Handle, Result;
typedef struct {
	u8 delay, smoothing, loopDelay, blinkSpeed, redPattern[32], greenPattern[32], bluePattern[32];
} InfoLedPattern;
#define R_FAILED(r) ((r) < 0)
#define R_SUCCEEDED(r) ((r) >= 0)
#define SYSCLOCK_ARM11 1
#define MEMOP_ALLOC 0
#define MEMPERM_READWRITE 0
#define svcControlMemory(...) 0
#define svcExitProcess() ((void)0)
#define srvInit() 0
#define fsInit() 0
#define archiveMountSdmc() 0
#define archiveUnmountAll() ((void)0)
#define fsExit() ((void)0)
#define srvExit() ((void)0)
#define mcuHwcInit() 0
#define mcuHwcExit() ((void)0)
#define srvEnableNotification(handle) (*(handle) = 0)
Result svcWaitSynchronization(Handle handle, s64 nanoseconds);
Result srvReceiveNotification(u32 *id);
Result srvSubscribe(u32 id);
Result MCUHWC_SetInfoLedPattern(const InfoLedPattern *pattern);
s64 svcGetSystemTick(void);
