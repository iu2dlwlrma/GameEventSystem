#include "GameEventTestGameMode.h"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "GameEventShowcaseActors.h"
#include "GameEventShowcaseController.h"
#include "GameEventTestBlueprintBase.h"
#include "GameEventTestRunner.h"
#include "GameEventTestTypes.h"
#include "GameEventTestWidget.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

AGameEventTestGameMode::AGameEventTestGameMode()
{
	// 开启 Tick 以驱动可视化流式 10,000 次压测的分帧连发与实时进度刷新
	PrimaryActorTick.bCanEverTick = true;
	DefaultPawnClass = nullptr;
	HUDWidgetClass = UGESTestWidget::StaticClass();
}

void AGameEventTestGameMode::BeginPlay()
{
	Super::BeginPlay();

	TestRunner = NewObject<UGESTestRunner>(this);
	TestRunner->ConfigureBlueprintClasses(
		FuncModeBPClass, DelegateModeBPClass, CrossLayerBPClass,
		MultiBPSenderBPClass, MultiBPListenerABPClass, MultiBPListenerBBPClass, MultiBPListenerCBPClass);

	ShowcaseController = NewObject<UGESShowcaseController>(this);
	BindOrSpawnShowcaseStage();
	SetupShowcaseCameraAndInput();

	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (PC && HUDWidgetClass)
	{
		ActiveHUDWidget = CreateWidget<UGESTestWidget>(PC, HUDWidgetClass);
		if (ActiveHUDWidget)
		{
			ActiveHUDWidget->AddToViewport(10);
			ActiveHUDWidget->BindShowcaseController(ShowcaseController);
		}
	}

	// 正常进入 PIE 或双击打包程序时等待用户手动点击案例；仅命令行显式传入参数时在下一帧执行自动化验收退出（避免在 NotifyBeginPlay 遍历 Actor 期间触发 GC）
	if (FParse::Param(FCommandLine::Get(), TEXT("AutoExitAfterGESTests")) && World)
	{
		World->GetTimerManager().SetTimerForNextTick(this, &AGameEventTestGameMode::RunAutomatedVerificationAndExit);
	}
}

void AGameEventTestGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (ShowcaseController)
	{
		ShowcaseController->TickShowcase(DeltaSeconds);
	}
}

void AGameEventTestGameMode::BindOrSpawnShowcaseStage()
{
	UWorld* World = GetWorld();
	if (!World || !ShowcaseController)
	{
		return;
	}

	TArray<AGESShowcaseTargetPillarActor*> Pillars;
	AGESShowcasePinnedBoothActor* PinnedBooth = nullptr;
	AGESShowcaseReactorActor* ReactorBooth = nullptr;
	AGESShowcaseContainerBoothActor* ContainerBooth = nullptr;
	AGESShowcaseK2BoothActor* K2Booth = nullptr;
	AGESShowcaseCrossLayerBoothActor* CrossLayerBooth = nullptr;

	for (TActorIterator<AGESShowcaseTargetPillarActor> It(World); It; ++It) Pillars.Add(*It);
	for (TActorIterator<AGESShowcasePinnedBoothActor> It(World); It; ++It) { PinnedBooth = *It; break; }
	for (TActorIterator<AGESShowcaseReactorActor> It(World); It; ++It) { ReactorBooth = *It; break; }
	for (TActorIterator<AGESShowcaseContainerBoothActor> It(World); It; ++It) { ContainerBooth = *It; break; }
	for (TActorIterator<AGESShowcaseK2BoothActor> It(World); It; ++It) { K2Booth = *It; break; }
	for (TActorIterator<AGESShowcaseCrossLayerBoothActor> It(World); It; ++It) { CrossLayerBooth = *It; break; }

	Pillars.Sort([](const AGESShowcaseTargetPillarActor& A, const AGESShowcaseTargetPillarActor& B)
	{
		return A.GetPillarIndex() < B.GetPillarIndex();
	});

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (Pillars.Num() < 3)
	{
		for (int32 i = Pillars.Num(); i < 3; ++i)
		{
			const FVector Loc(40.0, -450.0 + i * 115.0, 0.0);
			if (AGESShowcaseTargetPillarActor* Pillar = World->SpawnActor<AGESShowcaseTargetPillarActor>(AGESShowcaseTargetPillarActor::StaticClass(), Loc, FRotator::ZeroRotator, SpawnParams))
			{
				Pillar->ShowcaseMaterial = ShowcaseMaterial;
				Pillar->SetupPillar(i + 1);
				Pillars.Add(Pillar);
			}
		}
	}
	if (!PinnedBooth)
	{
		PinnedBooth = World->SpawnActor<AGESShowcasePinnedBoothActor>(AGESShowcasePinnedBoothActor::StaticClass(), FVector(40.0, 90.0, 0.0), FRotator::ZeroRotator, SpawnParams);
	}
	if (!ReactorBooth)
	{
		ReactorBooth = World->SpawnActor<AGESShowcaseReactorActor>(AGESShowcaseReactorActor::StaticClass(), FVector(40.0, 480.0, 0.0), FRotator::ZeroRotator, SpawnParams);
	}
	if (!ContainerBooth)
	{
		ContainerBooth = World->SpawnActor<AGESShowcaseContainerBoothActor>(AGESShowcaseContainerBoothActor::StaticClass(), FVector(430.0, -330.0, 0.0), FRotator::ZeroRotator, SpawnParams);
	}
	if (!K2Booth)
	{
		UClass* K2Class = K2BoothBPClass ? K2BoothBPClass.Get() : AGESShowcaseK2BoothActor::StaticClass();
		K2Booth = World->SpawnActor<AGESShowcaseK2BoothActor>(K2Class, FVector(430.0, 90.0, 0.0), FRotator::ZeroRotator, SpawnParams);
	}
	if (!CrossLayerBooth)
	{
		CrossLayerBooth = World->SpawnActor<AGESShowcaseCrossLayerBoothActor>(AGESShowcaseCrossLayerBoothActor::StaticClass(), FVector(430.0, 480.0, 0.0), FRotator::ZeroRotator, SpawnParams);
	}

	ShowcaseController->InitializeShowcase(
		Pillars, PinnedBooth, ReactorBooth, ContainerBooth, K2Booth, CrossLayerBooth,
		FuncModeBPClass, DelegateModeBPClass, CrossLayerBPClass, TestRunner,
		MultiBPSenderBPClass, MultiBPListenerABPClass, MultiBPListenerBBPClass, MultiBPListenerCBPClass);
}

void AGameEventTestGameMode::SetupShowcaseCameraAndInput()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (!World || !PC)
	{
		return;
	}

	// 摄像机居中偏右看，将全部 6 座 3D 展台完整摆在左侧 ~68% 视野中，为右侧 460px 控制面板留出干净背景
	const FVector TargetCamLoc(-820.0, 235.0, 495.0);
	const FRotator TargetCamRot(-23.0f, 4.0f, 0.0f);

	ACameraActor* ShowcaseCam = nullptr;
	for (TActorIterator<ACameraActor> It(World); It; ++It)
	{
		ShowcaseCam = *It;
		ShowcaseCam->SetActorLocationAndRotation(TargetCamLoc, TargetCamRot);
		break;
	}
	if (!ShowcaseCam)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ShowcaseCam = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), TargetCamLoc, TargetCamRot, Params);
	}

	if (ShowcaseCam)
	{
		PC->SetViewTarget(ShowcaseCam);
	}

	PC->bShowMouseCursor = true;
	PC->bEnableClickEvents = true;
	PC->bEnableMouseOverEvents = true;
	FInputModeGameAndUI InputMode;
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(InputMode);
}

void AGameEventTestGameMode::RunAutomatedVerificationAndExit()
{
	UE_LOG(LogGESRuntimeTest, Display, TEXT("RunAutomatedVerificationAndExit: verification started, scope=showcase_and_suites"));

	if (ShowcaseController)
	{
		const TArray<FString> SmokeActions = {
			TEXT("Target.Broadcast"), TEXT("Target.Spec1"), TEXT("Target.Spec2"), TEXT("Target.Spec3"),
			TEXT("Core.NoParam"), TEXT("Core.MultiParam"), TEXT("Core.DupGuard"),
			TEXT("Target.Toggle1"), TEXT("Target.Query"), TEXT("Target.Toggle1"), TEXT("Listener.GCClean"),
			TEXT("Pinned.Send"), TEXT("Pinned.SpawnLate"), TEXT("Pinned.GC"), TEXT("Pinned.Overwrite"),
			TEXT("Pinned.Unpin"), TEXT("Pinned.SpawnLate"), TEXT("Pinned.GC"), TEXT("Pinned.Clear"),
			TEXT("Data.Numeric"), TEXT("Data.StringTag"), TEXT("Data.Vector"), TEXT("Data.Rotator"),
			TEXT("Data.Transform"), TEXT("Data.Color"), TEXT("Data.Enums"), TEXT("Data.ObjectSoft"),
			TEXT("Data.Array"), TEXT("Data.Set"), TEXT("Data.Map"), TEXT("Data.Nested"),
			TEXT("Data.Structs"), TEXT("Data.Multi0To8"), TEXT("Data.ConvertTo14"),
			TEXT("K2.FuncMulti"), TEXT("K2.Delegate"), TEXT("K2.TagLiteral"), TEXT("K2.Query"),
			TEXT("K2.ToggleListen"), TEXT("K2.Query"), TEXT("K2.ToggleListen"), TEXT("K2.Query"),
			TEXT("K2.FullFunc0to8"), TEXT("K2.FullDelegate28"),
			TEXT("K2.MultiBPBroadcast"), TEXT("K2.MultiBPRelayPinned"),
			TEXT("Cross.CppToBP.FuncPrim"), TEXT("Cross.CppToBP.FuncComplex"),
			TEXT("Cross.CppToBP.DelCompat"), TEXT("Cross.CppToBP.DelPinned"),
			TEXT("Cross.BPToCpp.UFunc"), TEXT("Cross.BPToCpp.Lambda"), TEXT("Cross.BPToCpp.Pinned"),
			TEXT("Stress.10kSync"), TEXT("Stress.4Threads"), TEXT("Stress.8Threads"),
			TEXT("Safety.Mismatch"), TEXT("Safety.Reentrancy")
		};

		int32 ActionPassCount = 0;
		int32 ActionFailCount = 0;
		for (const FString& ActId : SmokeActions)
		{
			ShowcaseController->ExecuteAction(ActId);
			if (ShowcaseController->GetLastResult().Status == EGESShowcaseRunStatus::Failed)
			{
				++ActionFailCount;
				UE_LOG(LogGESRuntimeTest, Error, TEXT("RunAutomatedVerificationAndExit: action failed, action=%s detail=%s"),
				       *ActId, *ShowcaseController->GetLastResult().VerifyDetail);
			}
			else
			{
				++ActionPassCount;
			}
		}

		// 完整推进分帧流式 10,000 次压测并校验结果
		ShowcaseController->ExecuteAction(TEXT("Stress.10kStream"));
		int32 GuardFrames = 0;
		while (ShowcaseController->IsStreamingStressActive() && GuardFrames < 100)
		{
			ShowcaseController->TickShowcase(0.016f);
			++GuardFrames;
		}
		if (ShowcaseController->GetLastResult().Status == EGESShowcaseRunStatus::Passed)
		{
			++ActionPassCount;
		}
		else
		{
			++ActionFailCount;
			UE_LOG(LogGESRuntimeTest, Error, TEXT("RunAutomatedVerificationAndExit: streaming stress failed, detail=%s"),
			       *ShowcaseController->GetLastResult().VerifyDetail);
		}

		ShowcaseController->ResetStage();
		UE_LOG(LogGESRuntimeTest, Display, TEXT("RunAutomatedVerificationAndExit: smoke completed, passed=%d failed=%d stream_frames=%d"),
			ActionPassCount, ActionFailCount, GuardFrames);
	}

	if (TestRunner)
	{
		TestRunner->RunAllSuites();
		TestRunner->WriteReportFile();
	}

	if (UWorld* World = GetWorld())
	{
		UKismetSystemLibrary::QuitGame(World, World->GetFirstPlayerController(), EQuitPreference::Quit, true);
	}
}
