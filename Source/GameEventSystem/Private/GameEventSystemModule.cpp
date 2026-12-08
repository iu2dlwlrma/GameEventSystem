#include "GameEventSystemModule.h"
#include "GameEventManager.h"
#include "GameEventPropertyHelper.h"
#include "GameEventSystemSettings.h"
#include "Logger.h"

#if WITH_EDITOR
#include "Editor.h"
#endif

void FGameEventSystemModule::StartupModule()
{
#if WITH_GES_DEBUG_LOG
	if (const UGameEventSystemSettings* Settings = UGameEventSystemSettings::Get())
	{
		SetDebugLogEnabled(Settings->bEnableDebug);
		SetNodeDebugLogEnabled(Settings->bEnableNodeDebug);
	}
#endif

	FGameEventManager::Get();

#if WITH_EDITOR
	// PIE 启动与结束时清理默认管理器，避免粘性事件中的 UObject 引用干扰 PIE GC 泄漏检查
	BeginPieDelegate = FEditorDelegates::BeginPIE.AddLambda([](bool)
	{
		FGameEventManager::Get()->Clear();
	});

	EndPieDelegate = FEditorDelegates::EndPIE.AddLambda([](bool)
	{
		FGameEventManager::Get()->Clear();
	});
#endif
}

void FGameEventSystemModule::ShutdownModule()
{
#if WITH_EDITOR
	if (BeginPieDelegate.IsValid())
	{
		FEditorDelegates::BeginPIE.Remove(BeginPieDelegate);
		BeginPieDelegate.Reset();
	}
	if (EndPieDelegate.IsValid())
	{
		FEditorDelegates::EndPIE.Remove(EndPieDelegate);
		EndPieDelegate.Reset();
	}
#endif

	// 先释放管理器及其 FGCObject 粘性载荷，再释放缓存的合成 FProperty
	FGameEventManager::Shutdown();
	FGameEventPropertyCache::Get().Clear();
}

IMPLEMENT_MODULE(FGameEventSystemModule, GameEventSystem);
