#include "GameEventShowcaseActors.h"

#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "GameEventManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace GESShowcaseMat
{
	/** 动态材质基础色参数名，与 M_ShowcaseSurface 保持一致 */
	static const FName BaseColorParam(TEXT("BaseColor"));

	/** 动态材质自发光色参数名，与 M_ShowcaseSurface 保持一致 */
	static const FName EmissiveColorParam(TEXT("EmissiveColor"));

	/** 动态材质自发光强度参数名，与 M_ShowcaseSurface 保持一致 */
	static const FName EmissiveStrengthParam(TEXT("EmissiveStrength"));

	/** 引擎 BasicShapeMaterial 回退色参数名 */
	static const FName FallbackColorParam(TEXT("Color"));

	/** 面向俯视摄像机（位于 -X 侧高处）的 3D 文本朝向角 */
	static const FRotator CameraFacingTextRot(18.0f, 180.0f, 0.0f);

	/** 弹簧动画阻尼与刚度参数（提供干净利落的回弹表现） */
	static constexpr float BOUNCE_SPRING_STIFFNESS = 140.0f;
	static constexpr float BOUNCE_SPRING_DAMPING = 11.0f;

	/** 默认演示材质资产路径 */
	static const TCHAR* DefaultShowcaseMaterialPath = TEXT("/GameEventSystem/Test/Materials/M_ShowcaseSurface.M_ShowcaseSurface");
}

// ============================================================================
// AGESShowcaseBoothBase
// ============================================================================

AGESShowcaseBoothBase::AGESShowcaseBoothBase()
{
	PrimaryActorTick.bCanEverTick = true;

	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("RootScene"));
	SetRootComponent(RootScene);

	PedestalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalMesh"));
	PedestalMesh->SetupAttachment(RootScene);
	PedestalMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cube")));
	PedestalMesh->SetRelativeLocation(FVector(0.0, 0.0, 14.0));
	PedestalMesh->SetRelativeScale3D(FVector(2.2, 2.2, 0.28));
	PedestalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	HeroMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeroMesh"));
	HeroMesh->SetupAttachment(RootScene);
	HeroMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cube")));
	HeroMesh->SetRelativeLocation(HeroRestRelativeLocation);
	HeroMesh->SetRelativeScale3D(HeroRestRelativeScale);
	HeroMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	TitleText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("TitleText"));
	TitleText->SetupAttachment(RootScene);
	TitleText->SetRelativeLocation(FVector(0.0, 0.0, 225.0));
	TitleText->SetRelativeRotation(GESShowcaseMat::CameraFacingTextRot);
	TitleText->SetHorizontalAlignment(EHTA_Center);
	TitleText->SetVerticalAlignment(EVRTA_TextCenter);
	TitleText->SetWorldSize(26.0f);
	TitleText->SetTextRenderColor(FColor(235, 245, 255));
	TitleText->SetText(FText::FromString(BoothTitle));

	StatusText = CreateDefaultSubobject<UTextRenderComponent>(TEXT("StatusText"));
	StatusText->SetupAttachment(RootScene);
	StatusText->SetRelativeLocation(FVector(0.0, 0.0, 185.0));
	StatusText->SetRelativeRotation(GESShowcaseMat::CameraFacingTextRot);
	StatusText->SetHorizontalAlignment(EHTA_Center);
	StatusText->SetVerticalAlignment(EVRTA_TextCenter);
	StatusText->SetWorldSize(18.0f);
	StatusText->SetTextRenderColor(FColor(180, 220, 255));
	StatusText->SetText(FText::FromString(TEXT("Ready - Click Panel")));
}

void AGESShowcaseBoothBase::BeginPlay()
{
	Super::BeginPlay();

	if (!ShowcaseMaterial)
	{
		ShowcaseMaterial = LoadObject<UMaterialInterface>(nullptr, GESShowcaseMat::DefaultShowcaseMaterialPath);
	}

	PedestalMID = EnsureDynamicMaterial(PedestalMesh, FLinearColor(0.09f, 0.11f, 0.16f, 1.0f), 0.06f);
	HeroMID = EnsureDynamicMaterial(HeroMesh, BaseColor, 0.35f);
	CurrentColor = BaseColor;
	HeroTargetRelativeLocation = HeroRestRelativeLocation;
	HeroTargetRelativeRotation = HeroRestRelativeRotation;
	HeroTargetRelativeScale = HeroRestRelativeScale;

	if (TitleText)
	{
		TitleText->SetText(FText::FromString(BoothTitle));
	}
}

void AGESShowcaseBoothBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float ClampedDt = FMath::Min(DeltaSeconds, 0.05f);

	// 弹簧阻尼积分驱动垂直弹跳
	const float SpringAccel = -GESShowcaseMat::BOUNCE_SPRING_STIFFNESS * CurrentBounceOffset
		- GESShowcaseMat::BOUNCE_SPRING_DAMPING * BounceVelocity;
	BounceVelocity += SpringAccel * ClampedDt;
	CurrentBounceOffset += BounceVelocity * ClampedDt;
	if (FMath::Abs(CurrentBounceOffset) < 0.05f && FMath::Abs(BounceVelocity) < 0.05f)
	{
		CurrentBounceOffset = 0.0f;
		BounceVelocity = 0.0f;
	}

	// 平滑插值位移、旋转与缩放
	if (HeroMesh && HeroMesh->IsVisible())
	{
		const FVector DesiredLoc = HeroTargetRelativeLocation + FVector(0.0, 0.0, CurrentBounceOffset);
		const FVector CurLoc = HeroMesh->GetRelativeLocation();
		const FVector NextLoc = FMath::VInterpTo(CurLoc, DesiredLoc, ClampedDt, 14.0f);
		HeroMesh->SetRelativeLocation(NextLoc);

		const FRotator NextRot = FMath::RInterpTo(HeroMesh->GetRelativeRotation(), HeroTargetRelativeRotation, ClampedDt, 8.0f);
		HeroMesh->SetRelativeRotation(NextRot);

		const FVector NextScale = FMath::VInterpTo(HeroMesh->GetRelativeScale3D(), HeroTargetRelativeScale, ClampedDt, 10.0f);
		HeroMesh->SetRelativeScale3D(NextScale);
	}

	// 自发光闪烁自然衰减
	if (FlashAlpha > 0.0f)
	{
		FlashAlpha = FMath::Max(0.0f, FlashAlpha - ClampedDt * 1.4f);
		ApplyDynamicColor(HeroMID, CurrentColor, 0.35f + FlashAlpha * 3.2f);
	}
}

void AGESShowcaseBoothBase::InitializeBoothVisual(const FString& InTitle, const FLinearColor& InBaseColor)
{
	BoothTitle = InTitle;
	BaseColor = InBaseColor;
	CurrentColor = InBaseColor;
	if (TitleText)
	{
		TitleText->SetText(FText::FromString(BoothTitle));
	}
	ApplyDynamicColor(HeroMID, CurrentColor, 0.35f);
}

void AGESShowcaseBoothBase::TriggerVisualPulse(const FLinearColor& FlashColor, const FString& Headline, const FString& PayloadLine, float BounceHeight)
{
	++HitCount;
	CurrentColor = FlashColor;
	FlashAlpha = 1.0f;
	CurrentBounceOffset = FMath::Max(CurrentBounceOffset, BounceHeight * 0.35f);
	BounceVelocity = BounceHeight * 9.5f;

	ApplyDynamicColor(HeroMID, CurrentColor, 3.5f);
	if (StatusText)
	{
		const FString DisplayStr = FString::Printf(TEXT("[#%d] %s\n%s"), HitCount, *Headline, *PayloadLine);
		StatusText->SetText(FText::FromString(DisplayStr));
	}
}

void AGESShowcaseBoothBase::ResetBoothVisual()
{
	HitCount = 0;
	CurrentColor = BaseColor;
	FlashAlpha = 0.0f;
	CurrentBounceOffset = 0.0f;
	BounceVelocity = 0.0f;
	HeroTargetRelativeLocation = HeroRestRelativeLocation;
	HeroTargetRelativeRotation = HeroRestRelativeRotation;
	HeroTargetRelativeScale = HeroRestRelativeScale;

	if (HeroMesh)
	{
		HeroMesh->SetRelativeLocation(HeroRestRelativeLocation);
		HeroMesh->SetRelativeRotation(HeroRestRelativeRotation);
		HeroMesh->SetRelativeScale3D(HeroRestRelativeScale);
	}
	ApplyDynamicColor(HeroMID, BaseColor, 0.35f);
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(TEXT("Ready - Click Panel")));
	}
}

UMaterialInstanceDynamic* AGESShowcaseBoothBase::EnsureDynamicMaterial(UStaticMeshComponent* MeshComp, const FLinearColor& Color, float EmissiveStrength)
{
	if (!MeshComp)
	{
		return nullptr;
	}
	UMaterialInterface* MatToUse = ShowcaseMaterial;
	if (!MatToUse)
	{
		MatToUse = LoadObject<UMaterialInterface>(nullptr, GESShowcaseMat::DefaultShowcaseMaterialPath);
	}
	if (!MatToUse)
	{
		MatToUse = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (!MatToUse)
	{
		return nullptr;
	}

	UMaterialInstanceDynamic* DynMat = UMaterialInstanceDynamic::Create(MatToUse, this);
	MeshComp->SetMaterial(0, DynMat);
	ApplyDynamicColor(DynMat, Color, EmissiveStrength);
	return DynMat;
}

void AGESShowcaseBoothBase::ApplyDynamicColor(UMaterialInstanceDynamic* DynMat, const FLinearColor& Color, float EmissiveStrength)
{
	if (!DynMat)
	{
		return;
	}
	DynMat->SetVectorParameterValue(GESShowcaseMat::BaseColorParam, Color);
	DynMat->SetVectorParameterValue(GESShowcaseMat::EmissiveColorParam, Color);
	DynMat->SetScalarParameterValue(GESShowcaseMat::EmissiveStrengthParam, EmissiveStrength);
	DynMat->SetVectorParameterValue(GESShowcaseMat::FallbackColorParam, Color);
}

UStaticMesh* AGESShowcaseBoothBase::LoadBasicShapeMesh(const TCHAR* ShapeName)
{
	const FString Path = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), ShapeName, ShapeName);
	return LoadObject<UStaticMesh>(nullptr, *Path);
}

void AGESShowcaseBoothBase::EmitShowcaseNotice(const FString& Category, const FString& Title, const FString& Detail) const
{
	if (NotifyCallback.IsBound())
	{
		NotifyCallback.Execute(Category, Title, Detail);
	}
}

// ============================================================================
// AGESShowcaseTargetPillarActor（展台 1：SpecificTarget 与监听生命周期柱）
// ============================================================================

AGESShowcaseTargetPillarActor::AGESShowcaseTargetPillarActor()
{
	BoothTitle = TEXT("Target Pillar");
	BaseColor = FLinearColor(0.15f, 0.45f, 0.85f, 1.0f);

	HeroRestRelativeLocation = FVector(0.0, 0.0, 92.0);
	HeroRestRelativeScale = FVector(0.55, 0.55, 1.45);

	if (PedestalMesh)
	{
		PedestalMesh->SetRelativeScale3D(FVector(0.95, 0.95, 0.22));
	}
	if (HeroMesh)
	{
		HeroMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cylinder")));
		HeroMesh->SetRelativeLocation(HeroRestRelativeLocation);
		HeroMesh->SetRelativeScale3D(HeroRestRelativeScale);
	}

	StatusRingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StatusRingMesh"));
	StatusRingMesh->SetupAttachment(RootScene);
	StatusRingMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cylinder")));
	StatusRingMesh->SetRelativeLocation(FVector(0.0, 0.0, 26.0));
	StatusRingMesh->SetRelativeScale3D(FVector(0.82, 0.82, 0.08));
	StatusRingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	if (TitleText)
	{
		TitleText->SetRelativeLocation(FVector(0.0, 0.0, 215.0));
		TitleText->SetWorldSize(22.0f);
	}
	if (StatusText)
	{
		StatusText->SetRelativeLocation(FVector(0.0, 0.0, 180.0));
		StatusText->SetWorldSize(16.0f);
	}
}

void AGESShowcaseTargetPillarActor::BeginPlay()
{
	Super::BeginPlay();
	RingMID = EnsureDynamicMaterial(StatusRingMesh, FLinearColor(0.1f, 0.85f, 0.35f, 1.0f), 1.8f);
	SetupPillar(PillarIndex);
}

void AGESShowcaseTargetPillarActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->RemoveAllListenersForReceiver(this);
	}
	bIsListening = false;
	Super::EndPlay(EndPlayReason);
}

void AGESShowcaseTargetPillarActor::ResetBoothVisual()
{
	Super::ResetBoothVisual();
	EnableListening();
}

void AGESShowcaseTargetPillarActor::SetupPillar(int32 InPillarIndex)
{
	PillarIndex = InPillarIndex;
	BoothTitle = FString::Printf(TEXT("Pillar #%d"), PillarIndex);
	if (TitleText)
	{
		TitleText->SetText(FText::FromString(BoothTitle));
	}
	EnableListening();
}

void AGESShowcaseTargetPillarActor::EnableListening()
{
	if (!bIsListening)
	{
		if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
		{
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Target.Demo")), this, TEXT("OnTargetDemoEvent"));
			bIsListening = true;
		}
	}
	RefreshListeningIndicator();
}

void AGESShowcaseTargetPillarActor::DisableListening()
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->RemoveListener(FEventId(TEXT("Showcase.Target.Demo")), this, TEXT("OnTargetDemoEvent"));
		bIsListening = false;
	}
	RefreshListeningIndicator();
}

void AGESShowcaseTargetPillarActor::RemoveAllListening()
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->RemoveAllListenersForReceiver(this);
		bIsListening = false;
	}
	RefreshListeningIndicator();
}

void AGESShowcaseTargetPillarActor::OnTargetDemoEvent(const FString& Label, const FLinearColor& Color, int32 Sequence)
{
	const FString Payload = FString::Printf(TEXT("%s (Seq=%d)"), *Label, Sequence);
	TriggerVisualPulse(Color, FString::Printf(TEXT("Pillar #%d Hit!"), PillarIndex), Payload, 68.0f);
	EmitShowcaseNotice(TEXT("基础与定向"),
		FString::Printf(TEXT("Pillar #%d 收到事件"), PillarIndex),
		FString::Printf(TEXT("Label=%s, Seq=%d"), *Label, Sequence));
}

void AGESShowcaseTargetPillarActor::RefreshListeningIndicator()
{
	const FLinearColor RingColor = bIsListening
		? FLinearColor(0.10f, 0.90f, 0.35f, 1.0f)
		: FLinearColor(0.90f, 0.16f, 0.18f, 1.0f);
	ApplyDynamicColor(RingMID, RingColor, bIsListening ? 2.2f : 1.6f);

	if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(TEXT("[%s] Hits=%d"),
			bIsListening ? TEXT("LISTEN ON") : TEXT("REMOVED"), HitCount)));
	}
}

// ============================================================================
// AGESShowcaseLateListenerActor（展台 2 晚加入监听方块）
// ============================================================================

AGESShowcaseLateListenerActor::AGESShowcaseLateListenerActor()
{
	BoothTitle = TEXT("Late Listener");
	BaseColor = FLinearColor(0.32f, 0.35f, 0.42f, 1.0f);
	HeroRestRelativeLocation = FVector(0.0, 0.0, 32.0);
	HeroRestRelativeScale = FVector(0.45, 0.45, 0.45);

	if (PedestalMesh)
	{
		PedestalMesh->SetVisibility(false);
	}
	if (HeroMesh)
	{
		HeroMesh->SetRelativeLocation(HeroRestRelativeLocation);
		HeroMesh->SetRelativeScale3D(HeroRestRelativeScale);
	}
	if (TitleText)
	{
		TitleText->SetVisibility(false);
	}
	if (StatusText)
	{
		StatusText->SetRelativeLocation(FVector(0.0, 0.0, 82.0));
		StatusText->SetWorldSize(14.0f);
	}
}

void AGESShowcaseLateListenerActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->RemoveAllListenersForReceiver(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AGESShowcaseLateListenerActor::BindToPinnedDemo(int32 InSpawnIndex)
{
	SpawnIndex = InSpawnIndex;
	bReceivedPinned = false;

	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Pinned.Demo")), this, TEXT("OnPinnedDemoReceived"));
	}

	if (!bReceivedPinned)
	{
		ApplyDynamicColor(HeroMID, FLinearColor(0.32f, 0.35f, 0.42f, 1.0f), 0.15f);
		if (StatusText)
		{
			StatusText->SetText(FText::FromString(FString::Printf(TEXT("Late #%d\nNo Pinned"), SpawnIndex)));
		}
		EmitShowcaseNotice(TEXT("Pinned与GC"),
			FString::Printf(TEXT("晚加入方块 #%d 出生"), SpawnIndex),
			TEXT("当前无 Pinned 粘性事件，未触发回调（保持灰色）"));
	}
}

void AGESShowcaseLateListenerActor::OnPinnedDemoReceived(const FString& Message, const FLinearColor& Color, UGESTestObject* PayloadObj)
{
	bReceivedPinned = true;
	const int32 ObjId = PayloadObj ? PayloadObj->ObjectId : -1;
	TriggerVisualPulse(Color, FString::Printf(TEXT("Late #%d SYNCED!"), SpawnIndex),
		FString::Printf(TEXT("%s (Obj#%d)"), *Message, ObjId), 75.0f);
	EmitShowcaseNotice(TEXT("Pinned与GC"),
		FString::Printf(TEXT("晚加入方块 #%d 立即同步 Pinned！"), SpawnIndex),
		FString::Printf(TEXT("Message=%s, ObjId=%d"), *Message, ObjId));
}

// ============================================================================
// AGESShowcasePinnedBoothActor（展台 2：Pinned 与 GC 展台）
// ============================================================================

AGESShowcasePinnedBoothActor::AGESShowcasePinnedBoothActor()
{
	BoothTitle = TEXT("2. Pinned & GC");
	BaseColor = FLinearColor(0.35f, 0.35f, 0.42f, 1.0f);
	HeroRestRelativeLocation = FVector(0.0, -55.0, 82.0);
	HeroRestRelativeScale = FVector(0.65, 0.65, 0.65);

	if (HeroMesh)
	{
		HeroMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Sphere")));
		HeroMesh->SetRelativeLocation(HeroRestRelativeLocation);
		HeroMesh->SetRelativeScale3D(HeroRestRelativeScale);
	}

	BeaconMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeaconMesh"));
	BeaconMesh->SetupAttachment(RootScene);
	BeaconMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cylinder")));
	BeaconMesh->SetRelativeLocation(FVector(0.0, -55.0, 38.0));
	BeaconMesh->SetRelativeScale3D(FVector(0.45, 0.45, 0.32));
	BeaconMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AGESShowcasePinnedBoothActor::BeginPlay()
{
	Super::BeginPlay();
	BeaconMID = EnsureDynamicMaterial(BeaconMesh, FLinearColor(0.22f, 0.24f, 0.30f, 1.0f), 0.1f);
}

void AGESShowcasePinnedBoothActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearSpawnedCubes();
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		const FEventId EvId(TEXT("Showcase.Pinned.Demo"));
		if (Manager->HasEvent(EvId))
		{
			Manager->UnpinEvent(EvId);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void AGESShowcasePinnedBoothActor::ResetBoothVisual()
{
	UnpinShowcaseEvent();
	ClearSpawnedCubes();
	TrackedPinnedObject.Reset();
	PinnedSequence = 0;
	Super::ResetBoothVisual();
}

void AGESShowcasePinnedBoothActor::SendPinnedShowcaseEvent(const FString& Message, const FLinearColor& Color)
{
	++PinnedSequence;
	// 创建仅被 Pinned 事件持有的临时 UObject，供后续 GC 按钮直观验证保活与卸载释放
	UGESTestObject* EphemeralObj = NewObject<UGESTestObject>(GetTransientPackage());
	EphemeralObj->ObjectId = 1000 + PinnedSequence;
	EphemeralObj->ObjectName = FString::Printf(TEXT("PinnedObj_%d"), PinnedSequence);
	TrackedPinnedObject = EphemeralObj;

	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Pinned.Demo")), this, true, Message, Color, EphemeralObj);
	}

	bIsCurrentlyPinned = true;
	ApplyDynamicColor(BeaconMID, Color, 2.8f);
	TriggerVisualPulse(Color, TEXT("PINNED ACTIVE"), FString::Printf(TEXT("%s | Obj#%d"), *Message, EphemeralObj->ObjectId), 50.0f);
}

AGESShowcaseLateListenerActor* AGESShowcasePinnedBoothActor::SpawnLateListenerCube()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return nullptr;
	}

	// 最多同时展示 4 个晚加入方块，超出时先清理旧的保持展台整洁
	if (SpawnedCubes.Num() >= 4)
	{
		ClearSpawnedCubes();
	}

	const int32 Index = SpawnedCubes.Num();
	const double Row = (Index / 2) * 72.0;
	const double Col = (Index % 2) * 72.0;
	const FVector SpawnLoc = GetActorLocation() + FVector(-36.0 + Row, 18.0 + Col, 30.0);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGESShowcaseLateListenerActor* Cube = World->SpawnActor<AGESShowcaseLateListenerActor>(AGESShowcaseLateListenerActor::StaticClass(), SpawnLoc, FRotator::ZeroRotator, Params);
	if (Cube)
	{
		Cube->ShowcaseMaterial = ShowcaseMaterial;
		Cube->SetNotifyCallback(NotifyCallback);
		Cube->BindToPinnedDemo(Index + 1);
		SpawnedCubes.Add(Cube);
	}
	return Cube;
}

void AGESShowcasePinnedBoothActor::UnpinShowcaseEvent()
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		const FEventId EvId(TEXT("Showcase.Pinned.Demo"));
		if (Manager->HasEvent(EvId))
		{
			Manager->UnpinEvent(EvId);
		}
	}
	bIsCurrentlyPinned = false;
	const FLinearColor DimColor(0.28f, 0.30f, 0.36f, 1.0f);
	ApplyDynamicColor(BeaconMID, DimColor, 0.1f);
	ApplyDynamicColor(HeroMID, DimColor, 0.2f);
	CurrentColor = DimColor;
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(TEXT("UNPINNED\nSpawn Cube -> Gray")));
	}
}

bool AGESShowcasePinnedBoothActor::TriggerGarbageCollectionCheck(FString& OutSummary)
{
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	const bool bAlive = TrackedPinnedObject.IsValid();

	if (bIsCurrentlyPinned)
	{
		OutSummary = bAlive
			? FString::Printf(TEXT("GC 后 Pinned 对象存活 (Obj#%d) -> 保活成功！"), TrackedPinnedObject->ObjectId)
			: TEXT("GC 后 Pinned 对象意外丢失！");
	}
	else
	{
		OutSummary = !bAlive
			? TEXT("Unpin + GC 后临时对象已彻底释放 -> 无内存泄漏！")
			: TEXT("Unpin + GC 后对象仍存活（可能尚被其他引用持有）");
	}

	const FLinearColor Flash = (bIsCurrentlyPinned == bAlive)
		? FLinearColor(0.18f, 0.88f, 0.45f, 1.0f)
		: FLinearColor(0.95f, 0.25f, 0.25f, 1.0f);
	TriggerVisualPulse(Flash, bAlive ? TEXT("GC: ALIVE") : TEXT("GC: FREED"), OutSummary, 45.0f);
	return (bIsCurrentlyPinned == bAlive);
}

void AGESShowcasePinnedBoothActor::ClearSpawnedCubes()
{
	for (AGESShowcaseLateListenerActor* Cube : SpawnedCubes)
	{
		if (IsValid(Cube))
		{
			Cube->Destroy();
		}
	}
	SpawnedCubes.Empty();
}

// ============================================================================
// AGESShowcaseReactorActor（展台 3：数学变换、颜色与全基础数据类型反应器）
// ============================================================================

AGESShowcaseReactorActor::AGESShowcaseReactorActor()
{
	BoothTitle = TEXT("3. Transform & Types");
	BaseColor = FLinearColor(0.22f, 0.65f, 0.90f, 1.0f);
	HeroRestRelativeLocation = FVector(0.0, 0.0, 95.0);
	HeroRestRelativeScale = FVector(0.85, 0.85, 0.85);

	AccentConeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AccentConeMesh"));
	AccentConeMesh->SetupAttachment(HeroMesh);
	AccentConeMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cone")));
	AccentConeMesh->SetRelativeLocation(FVector(0.0, 0.0, 72.0));
	AccentConeMesh->SetRelativeScale3D(FVector(0.45, 0.45, 0.55));
	AccentConeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AGESShowcaseReactorActor::BeginPlay()
{
	Super::BeginPlay();
	AccentMID = EnsureDynamicMaterial(AccentConeMesh, FLinearColor(0.95f, 0.72f, 0.18f, 1.0f), 1.4f);

	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Vector")), this, TEXT("OnVectorDemo"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Rotator")), this, TEXT("OnRotatorDemo"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Transform")), this, TEXT("OnTransformDemo"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Color")), this, TEXT("OnColorDemo"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Enum")), this, TEXT("OnEnumDemo"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Numeric")), this, TEXT("OnNumericDemo"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.StringTag")), this, TEXT("OnStringTagDemo"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.ObjectPoly")), this, TEXT("OnObjectPolyDemo"));
	}
}

void AGESShowcaseReactorActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->RemoveAllListenersForReceiver(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AGESShowcaseReactorActor::ResetBoothVisual()
{
	Super::ResetBoothVisual();
	ApplyDynamicColor(AccentMID, FLinearColor(0.95f, 0.72f, 0.18f, 1.0f), 1.4f);
}

void AGESShowcaseReactorActor::ApplyTransformDemo(const FVector& DeltaOffset, const FRotator& TargetRot, const FVector& TargetScale, const FString& Label)
{
	HeroTargetRelativeLocation = HeroRestRelativeLocation + DeltaOffset;
	HeroTargetRelativeRotation = TargetRot;
	HeroTargetRelativeScale = TargetScale;
	TriggerVisualPulse(FLinearColor(0.18f, 0.85f, 0.95f, 1.0f), TEXT("TRANSFORM"), Label, 40.0f);
}

void AGESShowcaseReactorActor::ApplyColorAndLabel(const FLinearColor& NewColor, const FString& Headline, const FString& Detail)
{
	ApplyDynamicColor(AccentMID, NewColor, 2.5f);
	TriggerVisualPulse(NewColor, Headline, Detail, 55.0f);
}

void AGESShowcaseReactorActor::OnVectorDemo(const FVector& Vec)
{
	const FVector ClampedOffset(FMath::Clamp(Vec.X, -55.0, 55.0), FMath::Clamp(Vec.Y, -55.0, 55.0), FMath::Clamp(Vec.Z, 0.0, 60.0));
	const FString Desc = FString::Printf(TEXT("Vec=(%.1f, %.1f, %.1f)"), Vec.X, Vec.Y, Vec.Z);
	ApplyTransformDemo(ClampedOffset, HeroTargetRelativeRotation, HeroTargetRelativeScale, Desc);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("FVector 位移响应"), Desc);
}

void AGESShowcaseReactorActor::OnRotatorDemo(const FRotator& Rot)
{
	const FString Desc = FString::Printf(TEXT("Rot=(P=%.0f, Y=%.0f, R=%.0f)"), Rot.Pitch, Rot.Yaw, Rot.Roll);
	ApplyTransformDemo(HeroTargetRelativeLocation - HeroRestRelativeLocation, Rot, HeroTargetRelativeScale, Desc);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("FRotator/FQuat 旋转响应"), Desc);
}

void AGESShowcaseReactorActor::OnTransformDemo(const FTransform& Tr)
{
	const FVector Loc = Tr.GetLocation();
	const FRotator Rot = Tr.GetRotation().Rotator();
	const FVector Sc = Tr.GetScale3D();
	const FString Desc = FString::Printf(TEXT("Scale=(%.2f,%.2f,%.2f) Yaw=%.0f"), Sc.X, Sc.Y, Sc.Z, Rot.Yaw);
	ApplyTransformDemo(FVector(FMath::Clamp(Loc.X, -50.0, 50.0), FMath::Clamp(Loc.Y, -50.0, 50.0), FMath::Clamp(Loc.Z, 0.0, 50.0)),
		Rot, Sc, Desc);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("FTransform 综合变换"), Desc);
}

void AGESShowcaseReactorActor::OnColorDemo(const FColor& Col, const FLinearColor& LinCol)
{
	const FString Desc = FString::Printf(TEXT("RGB(%d,%d,%d)"), Col.R, Col.G, Col.B);
	ApplyColorAndLabel(LinCol, TEXT("COLOR EVENT"), Desc);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("FColor & FLinearColor 变色"), Desc);
}

void AGESShowcaseReactorActor::OnEnumDemo(EGESTestEnum EnumVal, uint8 ByteVal)
{
	FLinearColor Color = FLinearColor::White;
	FString EnumName = TEXT("None");
	switch (EnumVal)
	{
	case EGESTestEnum::Alpha: Color = FLinearColor(0.95f, 0.25f, 0.30f, 1.0f); EnumName = TEXT("Alpha"); break;
	case EGESTestEnum::Beta:  Color = FLinearColor(0.20f, 0.90f, 0.40f, 1.0f); EnumName = TEXT("Beta"); break;
	case EGESTestEnum::Gamma: Color = FLinearColor(0.65f, 0.30f, 0.95f, 1.0f); EnumName = TEXT("Gamma"); break;
	default: break;
	}
	const FString Desc = FString::Printf(TEXT("Enum=%s, Byte=%u"), *EnumName, ByteVal);
	ApplyColorAndLabel(Color, TEXT("ENUM / BYTE"), Desc);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("全宽度枚举 & Enum<->Byte"), Desc);
}

void AGESShowcaseReactorActor::OnNumericDemo(bool bFlag, int32 IntVal, int64 Int64Val, double DoubleVal)
{
	const FString Desc = FString::Printf(TEXT("b=%d i32=%d d=%.3f"), bFlag ? 1 : 0, IntVal, DoubleVal);
	ApplyColorAndLabel(FLinearColor(0.20f, 0.80f, 0.65f, 1.0f), TEXT("NUMERIC"), Desc);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("数值极值传输完成"),
		FString::Printf(TEXT("bool=%s, int32=%d, int64=%lld, double=%.5f"), bFlag ? TEXT("true") : TEXT("false"), IntVal, Int64Val, DoubleVal));
}

void AGESShowcaseReactorActor::OnStringTagDemo(const FString& StrVal, FName NameVal, const FText& TextVal, const FGameplayTag& TagVal)
{
	const FString Desc = FString::Printf(TEXT("Tag=%s | %s"), *TagVal.ToString(), *StrVal.Left(20));
	ApplyColorAndLabel(FLinearColor(0.95f, 0.55f, 0.15f, 1.0f), TEXT("STRING & TAG"), Desc);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("字符串与 GameplayTag"),
		FString::Printf(TEXT("Str=\"%s\", Name=%s, Text=\"%s\", Tag=%s"), *StrVal, *NameVal.ToString(), *TextVal.ToString(), *TagVal.ToString()));
}

void AGESShowcaseReactorActor::OnObjectPolyDemo(UGESTestObject* Obj, UClass* Cls, const TSoftObjectPtr<UObject>& SoftObj)
{
	const FString ObjDesc = Obj ? FString::Printf(TEXT("%s(#%d)"), *Obj->GetClass()->GetName(), Obj->ObjectId) : TEXT("nullptr");
	const FString ClsDesc = Cls ? Cls->GetName() : TEXT("None");
	const FString Desc = FString::Printf(TEXT("%s | Cls=%s"), *ObjDesc, *ClsDesc);
	ApplyColorAndLabel(FLinearColor(0.85f, 0.30f, 0.85f, 1.0f), TEXT("OBJECT / CLASS"), Desc);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("对象多态 / UClass / SoftRef"),
		FString::Printf(TEXT("Obj=%s, Class=%s, Soft=%s"), *ObjDesc, *ClsDesc, *SoftObj.ToSoftObjectPath().GetAssetName()));
}

// ============================================================================
// AGESShowcaseContainerBoothActor（展台 4：容器与结构体 3D 可视化展台）
// ============================================================================

AGESShowcaseContainerBoothActor::AGESShowcaseContainerBoothActor()
{
	BoothTitle = TEXT("4. Containers & Struct");
	BaseColor = FLinearColor(0.28f, 0.72f, 0.48f, 1.0f);

	if (HeroMesh)
	{
		HeroMesh->SetVisibility(false);
	}
	if (PedestalMesh)
	{
		PedestalMesh->SetRelativeScale3D(FVector(2.5, 2.5, 0.28));
	}
}

void AGESShowcaseContainerBoothActor::BeginPlay()
{
	Super::BeginPlay();
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Container.Array")), this, TEXT("OnArrayEvent"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Container.Set")), this, TEXT("OnSetEvent"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Container.Map")), this, TEXT("OnMapEvent"));
		Manager->AddListenerFunction(FEventId(TEXT("Showcase.Struct.Complex")), this, TEXT("OnComplexStructEvent"));
	}
	VisualizeIntArray({ 2, 4, 6, 3, 5 }, FLinearColor(0.22f, 0.65f, 0.90f, 1.0f), TEXT("Ready: Array/Set/Map"));
}

void AGESShowcaseContainerBoothActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ClearVisualBlocks();
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->RemoveAllListenersForReceiver(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AGESShowcaseContainerBoothActor::ResetBoothVisual()
{
	Super::ResetBoothVisual();
	VisualizeIntArray({ 2, 4, 6, 3, 5 }, FLinearColor(0.22f, 0.65f, 0.90f, 1.0f), TEXT("Ready: Array/Set/Map"));
}

void AGESShowcaseContainerBoothActor::ClearVisualBlocks()
{
	for (UStaticMeshComponent* Comp : DynamicBlocks)
	{
		if (IsValid(Comp))
		{
			Comp->DestroyComponent();
		}
	}
	DynamicBlocks.Empty();
}

void AGESShowcaseContainerBoothActor::AddVisualBlock(const TCHAR* ShapeName, const FVector& RelLoc, const FVector& RelScale, const FLinearColor& Color)
{
	UStaticMeshComponent* Block = NewObject<UStaticMeshComponent>(this);
	Block->SetupAttachment(RootScene);
	Block->SetStaticMesh(LoadBasicShapeMesh(ShapeName));
	Block->SetRelativeLocation(RelLoc);
	Block->SetRelativeScale3D(RelScale);
	Block->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Block->RegisterComponent();
	EnsureDynamicMaterial(Block, Color, 1.25f);
	DynamicBlocks.Add(Block);
}

void AGESShowcaseContainerBoothActor::VisualizeIntArray(const TArray<int32>& Values, const FLinearColor& BarColor, const FString& Headline)
{
	ClearVisualBlocks();
	const int32 Count = FMath::Min(Values.Num(), 7);
	const double Spacing = 34.0;
	const double StartY = -0.5 * (Count - 1) * Spacing;

	FString ElemStr;
	for (int32 i = 0; i < Count; ++i)
	{
		const float HeightScale = FMath::Clamp(Values[i] * 0.14f, 0.2f, 1.35f);
		const FLinearColor Shade = BarColor * (0.65f + 0.08f * i);
		AddVisualBlock(TEXT("Cube"), FVector(0.0, StartY + i * Spacing, 28.0 + HeightScale * 50.0), FVector(0.26, 0.26, HeightScale), Shade);
		ElemStr += FString::Printf(TEXT("%s%d"), i == 0 ? TEXT("") : TEXT(","), Values[i]);
	}
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(TEXT("%s\n[%s]"), *Headline, *ElemStr)));
	}
}

void AGESShowcaseContainerBoothActor::VisualizeStringSet(const TSet<FString>& Values, const FLinearColor& SphereColor, const FString& Headline)
{
	ClearVisualBlocks();
	int32 Idx = 0;
	FString ElemStr;
	for (const FString& Elem : Values)
	{
		const double Angle = (Values.Num() > 0) ? (2.0 * PI * Idx / Values.Num()) : 0.0;
		const FVector Loc(FMath::Cos(Angle) * 65.0, FMath::Sin(Angle) * 65.0, 72.0);
		AddVisualBlock(TEXT("Sphere"), Loc, FVector(0.38, 0.38, 0.38), SphereColor);
		ElemStr += FString::Printf(TEXT("%s%s"), Idx == 0 ? TEXT("") : TEXT(","), *Elem);
		++Idx;
		if (Idx >= 8) break;
	}
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(TEXT("%s\n{%s}"), *Headline, *ElemStr)));
	}
}

void AGESShowcaseContainerBoothActor::VisualizeStringIntMap(const TMap<FString, int32>& MapValues, const FString& Headline)
{
	ClearVisualBlocks();
	static const FLinearColor Palette[] = {
		FLinearColor(0.95f, 0.32f, 0.35f, 1.0f),
		FLinearColor(0.25f, 0.85f, 0.45f, 1.0f),
		FLinearColor(0.25f, 0.62f, 0.98f, 1.0f),
		FLinearColor(0.98f, 0.72f, 0.18f, 1.0f)
	};
	int32 Idx = 0;
	const int32 Total = FMath::Min(MapValues.Num(), 6);
	const double Spacing = 42.0;
	const double StartY = -0.5 * (Total - 1) * Spacing;
	FString Summary;
	for (const TPair<FString, int32>& Pair : MapValues)
	{
		const float HeightScale = FMath::Clamp(Pair.Value * 0.015f, 0.25f, 1.4f);
		const FLinearColor Col = Palette[Idx % UE_ARRAY_COUNT(Palette)];
		AddVisualBlock(TEXT("Cylinder"), FVector(0.0, StartY + Idx * Spacing, 28.0 + HeightScale * 50.0), FVector(0.32, 0.32, HeightScale), Col);
		Summary += FString::Printf(TEXT("%s%s:%d"), Idx == 0 ? TEXT("") : TEXT(" "), *Pair.Key, Pair.Value);
		++Idx;
		if (Idx >= Total) break;
	}
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(TEXT("%s\n%s"), *Headline, *Summary)));
	}
}

void AGESShowcaseContainerBoothActor::VisualizeNestedMatrix(const TArray<TArray<int32>>& Matrix, const FString& Headline)
{
	ClearVisualBlocks();
	for (int32 r = 0; r < Matrix.Num() && r < 4; ++r)
	{
		for (int32 c = 0; c < Matrix[r].Num() && c < 4; ++c)
		{
			const float HeightScale = FMath::Clamp(Matrix[r][c] * 0.08f, 0.18f, 1.1f);
			const FLinearColor Col(0.25f + r * 0.22f, 0.85f - c * 0.15f, 0.95f, 1.0f);
			AddVisualBlock(TEXT("Cube"),
				FVector(-55.0 + r * 42.0, -55.0 + c * 42.0, 28.0 + HeightScale * 50.0),
				FVector(0.28, 0.28, HeightScale), Col);
		}
	}
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(TEXT("%s\n%d Rows Nested"), *Headline, Matrix.Num())));
	}
}

void AGESShowcaseContainerBoothActor::VisualizeStructPayload(const FString& Headline, const FString& Summary, const FLinearColor& Color, int32 BlockCount)
{
	ClearVisualBlocks();
	const int32 Clamped = FMath::Clamp(BlockCount, 1, 6);
	for (int32 i = 0; i < Clamped; ++i)
	{
		AddVisualBlock(TEXT("Cube"), FVector(0.0, 0.0, 40.0 + i * 26.0), FVector(0.85 - i * 0.1, 0.85 - i * 0.1, 0.22), Color);
	}
	if (StatusText)
	{
		StatusText->SetText(FText::FromString(FString::Printf(TEXT("%s\n%s"), *Headline, *Summary)));
	}
}

void AGESShowcaseContainerBoothActor::OnArrayEvent(const TArray<int32>& Arr)
{
	VisualizeIntArray(Arr, FLinearColor(0.18f, 0.78f, 0.98f, 1.0f), TEXT("TArray<int32>"));
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("TArray<int32> 3D 柱状图更新"),
		FString::Printf(TEXT("收到 %d 个元素并绘制在 4 号展台"), Arr.Num()));
}

void AGESShowcaseContainerBoothActor::OnSetEvent(const TSet<FString>& SetVal)
{
	VisualizeStringSet(SetVal, FLinearColor(0.95f, 0.45f, 0.85f, 1.0f), TEXT("TSet<FString>"));
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("TSet<FString> 3D 球簇更新"),
		FString::Printf(TEXT("收到 %d 个去重元素并环绕展示"), SetVal.Num()));
}

void AGESShowcaseContainerBoothActor::OnMapEvent(const TMap<FString, int32>& MapVal)
{
	VisualizeStringIntMap(MapVal, TEXT("TMap<FString,int32>"));
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("TMap 3D 键值柱更新"),
		FString::Printf(TEXT("收到 %d 组键值对并按数值调节柱高"), MapVal.Num()));
}

void AGESShowcaseContainerBoothActor::OnComplexStructEvent(const FGESComplexStruct& ComplexVal)
{
	const FString Summary = FString::Printf(TEXT("Id=%d Enum=%d Arr=%d"),
		ComplexVal.Id, static_cast<int32>(ComplexVal.EnumVal), ComplexVal.IntList.Num());
	VisualizeStructPayload(TEXT("FGESComplexStruct"), Summary, FLinearColor(0.95f, 0.68f, 0.20f, 1.0f), 4);
	EmitShowcaseNotice(TEXT("全数据结构"), TEXT("复杂结构体 FGESComplexStruct"), Summary);
}

// ============================================================================
// AGESShowcaseK2BoothActor（展台 5：蓝图 K2 节点交互演示展台）
// ============================================================================

AGESShowcaseK2BoothActor::AGESShowcaseK2BoothActor()
{
	BoothTitle = TEXT("5. Blueprint K2 Nodes");
	BaseColor = FLinearColor(0.58f, 0.30f, 0.92f, 1.0f);
	HeroRestRelativeLocation = FVector(0.0, 0.0, 95.0);
	HeroRestRelativeScale = FVector(0.95, 0.95, 0.95);
}

void AGESShowcaseK2BoothActor::BeginPlay()
{
	Super::BeginPlay();
	BP_DemoRegisterListeners();
	bK2ListenersRegistered = true;
}

void AGESShowcaseK2BoothActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	BP_DemoUnregisterAll();
	bK2ListenersRegistered = false;
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->RemoveAllListenersForReceiver(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AGESShowcaseK2BoothActor::ResetBoothVisual()
{
	DemoSequence = 0;
	Super::ResetBoothVisual();
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->RemoveAllListenersForReceiver(this);
	}
	BP_DemoRegisterListeners();
	bK2ListenersRegistered = true;
}

void AGESShowcaseK2BoothActor::NotifyK2VisualEvent(const FString& ModeLabel, const FString& PayloadSummary, FLinearColor FlashColor)
{
	TriggerVisualPulse(FlashColor, ModeLabel, PayloadSummary, 64.0f);
	EmitShowcaseNotice(TEXT("蓝图K2节点"), ModeLabel, PayloadSummary);
}

void AGESShowcaseK2BoothActor::NotifyK2QueryResult()
{
	const FString Summary = FString::Printf(TEXT("HasEvent=%s, ListenerCount=%d (K2节点实时读出)"),
		bLastHasEvent ? TEXT("true") : TEXT("false"), LastListenerCount);
	const FLinearColor Color = bLastHasEvent
		? FLinearColor(0.22f, 0.85f, 0.52f, 1.0f)
		: FLinearColor(0.95f, 0.45f, 0.25f, 1.0f);
	NotifyK2VisualEvent(TEXT("K2 Query Nodes"), Summary, Color);
}

void AGESShowcaseK2BoothActor::ToggleK2Listening()
{
	if (bK2ListenersRegistered)
	{
		BP_DemoUnregisterAll();
		bK2ListenersRegistered = false;
		TriggerVisualPulse(FLinearColor(0.92f, 0.30f, 0.32f, 1.0f), TEXT("K2 UNREGISTERED"), TEXT("RemoveAllListenersForReceiver 已清空监听"), 40.0f);
	}
	else
	{
		BP_DemoRegisterListeners();
		bK2ListenersRegistered = true;
		TriggerVisualPulse(FLinearColor(0.20f, 0.88f, 0.48f, 1.0f), TEXT("K2 REGISTERED"), TEXT("AddListener(Func/Delegate/Tag) 已重新注册"), 50.0f);
	}
}

// ============================================================================
// AGESShowcaseCrossLayerBoothActor（展台 6：C++ <-> Blueprint 跨层双塔展台）
// ============================================================================

AGESShowcaseCrossLayerBoothActor::AGESShowcaseCrossLayerBoothActor()
{
	BoothTitle = TEXT("6. C++ <-> BP Bridge");
	BaseColor = FLinearColor(0.20f, 0.55f, 0.95f, 1.0f);

	if (HeroMesh)
	{
		HeroMesh->SetVisibility(false);
	}
	if (PedestalMesh)
	{
		PedestalMesh->SetRelativeScale3D(FVector(2.2, 2.8, 0.28));
	}

	CppTowerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CppTowerMesh"));
	CppTowerMesh->SetupAttachment(RootScene);
	CppTowerMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cube")));
	CppTowerMesh->SetRelativeLocation(FVector(0.0, -80.0, 96.0));
	CppTowerMesh->SetRelativeScale3D(FVector(0.55, 0.55, 1.45));
	CppTowerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BPTowerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BPTowerMesh"));
	BPTowerMesh->SetupAttachment(RootScene);
	BPTowerMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cube")));
	BPTowerMesh->SetRelativeLocation(FVector(0.0, 80.0, 96.0));
	BPTowerMesh->SetRelativeScale3D(FVector(0.55, 0.55, 1.45));
	BPTowerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BridgeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BridgeMesh"));
	BridgeMesh->SetupAttachment(RootScene);
	BridgeMesh->SetStaticMesh(LoadBasicShapeMesh(TEXT("Cube")));
	BridgeMesh->SetRelativeLocation(FVector(0.0, 0.0, 108.0));
	BridgeMesh->SetRelativeScale3D(FVector(0.20, 1.20, 0.16));
	BridgeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	CppTowerLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("CppTowerLabel"));
	CppTowerLabel->SetupAttachment(RootScene);
	CppTowerLabel->SetRelativeLocation(FVector(0.0, -80.0, 188.0));
	CppTowerLabel->SetRelativeRotation(GESShowcaseMat::CameraFacingTextRot);
	CppTowerLabel->SetHorizontalAlignment(EHTA_Center);
	CppTowerLabel->SetWorldSize(18.0f);
	CppTowerLabel->SetTextRenderColor(FColor(120, 205, 255));
	CppTowerLabel->SetText(FText::FromString(TEXT("C++")));

	BPTowerLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("BPTowerLabel"));
	BPTowerLabel->SetupAttachment(RootScene);
	BPTowerLabel->SetRelativeLocation(FVector(0.0, 80.0, 188.0));
	BPTowerLabel->SetRelativeRotation(GESShowcaseMat::CameraFacingTextRot);
	BPTowerLabel->SetHorizontalAlignment(EHTA_Center);
	BPTowerLabel->SetWorldSize(18.0f);
	BPTowerLabel->SetTextRenderColor(FColor(255, 195, 110));
	BPTowerLabel->SetText(FText::FromString(TEXT("Blueprint")));

	if (TitleText)
	{
		TitleText->SetRelativeLocation(FVector(0.0, 0.0, 248.0));
	}
	if (StatusText)
	{
		StatusText->SetRelativeLocation(FVector(0.0, 0.0, 212.0));
	}
}

void AGESShowcaseCrossLayerBoothActor::BeginPlay()
{
	Super::BeginPlay();
	CppTowerMID = EnsureDynamicMaterial(CppTowerMesh, FLinearColor(0.18f, 0.56f, 0.98f, 1.0f), 0.55f);
	BPTowerMID = EnsureDynamicMaterial(BPTowerMesh, FLinearColor(0.98f, 0.56f, 0.16f, 1.0f), 0.55f);
	BridgeMID = EnsureDynamicMaterial(BridgeMesh, FLinearColor(0.30f, 0.36f, 0.45f, 1.0f), 0.25f);
}

void AGESShowcaseCrossLayerBoothActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Min(DeltaSeconds, 0.05f);

	if (CppPulse > 0.0f)
	{
		CppPulse = FMath::Max(0.0f, CppPulse - Dt * 1.4f);
		ApplyDynamicColor(CppTowerMID, FLinearColor(0.18f, 0.62f, 1.0f, 1.0f), 0.55f + CppPulse * 3.5f);
		CppTowerMesh->SetRelativeLocation(FVector(0.0, -80.0, 96.0 + FMath::Sin(CppPulse * PI) * 42.0));
	}
	if (BPPulse > 0.0f)
	{
		BPPulse = FMath::Max(0.0f, BPPulse - Dt * 1.4f);
		ApplyDynamicColor(BPTowerMID, FLinearColor(1.0f, 0.60f, 0.18f, 1.0f), 0.55f + BPPulse * 3.5f);
		BPTowerMesh->SetRelativeLocation(FVector(0.0, 80.0, 96.0 + FMath::Sin(BPPulse * PI) * 42.0));
	}
	if (BridgePulse > 0.0f)
	{
		BridgePulse = FMath::Max(0.0f, BridgePulse - Dt * 1.2f);
		ApplyDynamicColor(BridgeMID, BridgeColor, 0.25f + BridgePulse * 4.0f);
	}
}

void AGESShowcaseCrossLayerBoothActor::ResetBoothVisual()
{
	CppPulse = 0.0f;
	BPPulse = 0.0f;
	BridgePulse = 0.0f;
	if (CppTowerMesh) CppTowerMesh->SetRelativeLocation(FVector(0.0, -80.0, 96.0));
	if (BPTowerMesh) BPTowerMesh->SetRelativeLocation(FVector(0.0, 80.0, 96.0));
	ApplyDynamicColor(CppTowerMID, FLinearColor(0.18f, 0.56f, 0.98f, 1.0f), 0.55f);
	ApplyDynamicColor(BPTowerMID, FLinearColor(0.98f, 0.56f, 0.16f, 1.0f), 0.55f);
	ApplyDynamicColor(BridgeMID, FLinearColor(0.30f, 0.36f, 0.45f, 1.0f), 0.25f);
	Super::ResetBoothVisual();
}

void AGESShowcaseCrossLayerBoothActor::TriggerCrossLayerTransfer(bool bCppToBP, const FString& ModeLabel, const FString& Detail)
{
	++HitCount;
	CppPulse = 1.0f;
	BPPulse = 1.0f;
	BridgePulse = 1.0f;
	BridgeColor = bCppToBP
		? FLinearColor(0.18f, 0.78f, 1.0f, 1.0f)
		: FLinearColor(1.0f, 0.65f, 0.18f, 1.0f);

	if (StatusText)
	{
		const TCHAR* Arrow = bCppToBP ? TEXT("C++  ===>  BP") : TEXT("BP  ===>  C++");
		StatusText->SetText(FText::FromString(FString::Printf(TEXT("[#%d] %s\n%s"), HitCount, Arrow, *ModeLabel)));
	}
	EmitShowcaseNotice(TEXT("跨层互通"), ModeLabel, Detail);
}
