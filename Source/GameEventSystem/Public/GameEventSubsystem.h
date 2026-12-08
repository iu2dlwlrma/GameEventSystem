#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameEventSubsystem.generated.h"

class FGameEventManager;
class UWorld;

/**
 * 绑定在 UGameInstance 生命周期上的事件总线子系统，提供多端 PIE 隔离与切关自动清理。
 * 每个独立的 GameInstance（如 Listen Server 与各 PIE Client）独占一份 FGameEventManager 实例。
 */
UCLASS()
class GAMEEVENTSYSTEM_API UGameEventSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** 初始化独立事件总线并注册关卡卸载清理回调 */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/** 释放关卡卸载回调并清空当前 GameInstance 的所有事件与粘性载荷 */
	virtual void Deinitialize() override;

	/** 获取当前子系统持有的事件管理器实例 */
	TSharedPtr<FGameEventManager> GetEventManager() const { return EventManager; }

	/** 通过任意 WorldContextObject 定位其所属 GameInstance 对应的独立事件管理器；无 GameInstance 时返回空 */
	static TSharedPtr<FGameEventManager> ResolveEventManager(const UObject* WorldContextObject);

private:
	/** 关卡销毁或切换前触发，清扫归属该旧 UWorld 的监听者与关卡级粘性事件 */
	void HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);

	TSharedPtr<FGameEventManager> EventManager;
	FDelegateHandle WorldCleanupDelegateHandle;
};
