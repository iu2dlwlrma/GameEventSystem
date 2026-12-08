#include "Logger.h"
#include <atomic>

DEFINE_LOG_CATEGORY(LogGameEventSystem);

#if WITH_GES_DEBUG_LOG
namespace
{
	std::atomic<bool> GES_DebugEnabled(true);
	std::atomic<bool> GEN_DebugEnabled(false);
}

bool GetDebugLogEnabled()
{
	return GES_DebugEnabled.load(std::memory_order_relaxed);
}

void SetDebugLogEnabled(const bool bEnabled)
{
	GES_DebugEnabled.store(bEnabled, std::memory_order_relaxed);
}

bool GetNodeDebugLogEnabled()
{
	return GEN_DebugEnabled.load(std::memory_order_relaxed);
}

void SetNodeDebugLogEnabled(const bool bEnabled)
{
	GEN_DebugEnabled.store(bEnabled, std::memory_order_relaxed);
}
#endif
