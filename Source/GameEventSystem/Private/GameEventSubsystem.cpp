#include "GameEventSubsystem.h"
#include "GameEventManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

void UGameEventSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	EventManager = MakeShared<FGameEventManager>();
	WorldCleanupDelegateHandle = FWorldDelegates::OnWorldCleanup.AddUObject(
		this, &UGameEventSubsystem::HandleWorldCleanup);
}

void UGameEventSubsystem::Deinitialize()
{
	if (WorldCleanupDelegateHandle.IsValid())
	{
		FWorldDelegates::OnWorldCleanup.Remove(WorldCleanupDelegateHandle);
		WorldCleanupDelegateHandle.Reset();
	}

	if (EventManager.IsValid())
	{
		EventManager->Clear();
		EventManager.Reset();
	}

	Super::Deinitialize();
}

TSharedPtr<FGameEventManager> UGameEventSubsystem::ResolveEventManager(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}

	UGameInstance* GameInstance = const_cast<UGameInstance*>(Cast<UGameInstance>(WorldContextObject));
	if (!GameInstance && GEngine)
	{
		if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull))
		{
			GameInstance = World->GetGameInstance();
		}
	}

	if (!GameInstance)
	{
		return nullptr;
	}

	if (UGameEventSubsystem* Subsystem = GameInstance->GetSubsystem<UGameEventSubsystem>())
	{
		return Subsystem->GetEventManager();
	}

	return nullptr;
}

void UGameEventSubsystem::HandleWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources)
{
	if (!EventManager.IsValid() || !World)
	{
		return;
	}

	// 仅清理归属于当前 GameInstance 的旧关卡对象，避免干扰同进程内其他 PIE 实例
	if (World->GetGameInstance() != GetGameInstance())
	{
		return;
	}

	EventManager->CleanupForWorld(World);
}
