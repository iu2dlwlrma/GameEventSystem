#pragma once

#include "CoreMinimal.h"

GAMEEVENTSYSTEM_API DECLARE_LOG_CATEGORY_EXTERN(LogGameEventSystem, Log, All);

#if UE_BUILD_SHIPPING
#define WITH_GES_DEBUG_LOG 0
#else
#define WITH_GES_DEBUG_LOG 1
#endif

#if WITH_GES_DEBUG_LOG
/** 查询事件系统运行时调试日志开关 */
GAMEEVENTSYSTEM_API bool GetDebugLogEnabled();
/** 设置事件系统运行时调试日志开关 */
GAMEEVENTSYSTEM_API void SetDebugLogEnabled(const bool bEnabled);

/** 查询蓝图节点编辑器日志开关 */
GAMEEVENTSYSTEM_API bool GetNodeDebugLogEnabled();
/** 设置蓝图节点编辑器日志开关 */
GAMEEVENTSYSTEM_API void SetNodeDebugLogEnabled(const bool bEnabled);

#define GAME_EVENT_SYSTEM_LOG(LogCategory, Verbosity, Format, ...) \
	if (GetDebugLogEnabled()) \
	{ \
		UE_LOG(LogCategory, Verbosity, TEXT("[%s] ") Format, ANSI_TO_TCHAR(__FUNCTION__), ##__VA_ARGS__); \
	}

#define GES_LOG(Format, ...) \
	GAME_EVENT_SYSTEM_LOG(LogGameEventSystem, Log, Format, ##__VA_ARGS__)

#define GES_LOG_DISPLAY(Format, ...) \
	GAME_EVENT_SYSTEM_LOG(LogGameEventSystem, Display, Format, ##__VA_ARGS__)

#define GES_LOG_WARNING(Format, ...) \
	GAME_EVENT_SYSTEM_LOG(LogGameEventSystem, Warning, Format, ##__VA_ARGS__)

#define GES_LOG_ERROR(Format, ...) \
	GAME_EVENT_SYSTEM_LOG(LogGameEventSystem, Error, Format, ##__VA_ARGS__)

#define GES_LOG_VERY_VERBOSE(Format, ...) \
	GAME_EVENT_SYSTEM_LOG(LogGameEventSystem, VeryVerbose, Format, ##__VA_ARGS__)
#else
#define GAME_EVENT_SYSTEM_LOG(LogCategory, Verbosity, Format, ...)
#define GES_LOG(Format, ...)
#define GES_LOG_DISPLAY(Format, ...)
#define GES_LOG_WARNING(Format, ...)
#define GES_LOG_ERROR(Format, ...)
#define GES_LOG_VERY_VERBOSE(Format, ...)
#endif
