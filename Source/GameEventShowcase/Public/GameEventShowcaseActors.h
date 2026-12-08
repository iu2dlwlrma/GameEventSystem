#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameEventTestTypes.h"
#include "GameEventShowcaseActors.generated.h"

class UStaticMeshComponent;
class UTextRenderComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;

DECLARE_DELEGATE_ThreeParams(FGESShowcaseNotifyDelegate, const FString& /*Category*/, const FString& /*Title*/, const FString& /*Detail*/);

/** 3D 演示展台基类，负责基础网格、动态发光材质、弹簧弹跳动画与头顶 3D 文本展示 */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGESShowcaseBoothBase : public AActor
{
	GENERATED_BODY()

public:
	AGESShowcaseBoothBase();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 设置展台标题与默认基础颜色 */
	UFUNCTION(BlueprintCallable, Category = "GESShowcase")
	void InitializeBoothVisual(const FString& InTitle, const FLinearColor& InBaseColor);

	/** 触发一次视觉反馈（颜色闪烁、弹跳动画与 3D 文本更新） */
	UFUNCTION(BlueprintCallable, Category = "GESShowcase")
	void TriggerVisualPulse(const FLinearColor& FlashColor, const FString& Headline, const FString& PayloadLine, float BounceHeight = 55.0f);

	/** 将展台恢复到初始静止状态 */
	UFUNCTION(BlueprintCallable, Category = "GESShowcase")
	virtual void ResetBoothVisual();

	/** 绑定事件通知回调，将 3D 展台收到事件的详情同步回 HUD 日志流 */
	void SetNotifyCallback(FGESShowcaseNotifyDelegate InCallback) { NotifyCallback = MoveTemp(InCallback); }

	/** 配置共享的演示材质（由 GameMode 或关卡默认注入，确保打包后动态变色可用） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GESShowcase")
	TObjectPtr<UMaterialInterface> ShowcaseMaterial = nullptr;

	/** 展台显示标题 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GESShowcase")
	FString BoothTitle = TEXT("Booth");

	/** 展台静态底色 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GESShowcase")
	FLinearColor BaseColor = FLinearColor(0.18f, 0.36f, 0.65f, 1.0f);

protected:
	/** 使用动态材质为指定网格组件应用颜色与自发光强度 */
	UMaterialInstanceDynamic* EnsureDynamicMaterial(UStaticMeshComponent* MeshComp, const FLinearColor& Color, float EmissiveStrength = 0.25f);

	/** 更新动态材质颜色与自发光强度 */
	void ApplyDynamicColor(UMaterialInstanceDynamic* DynMat, const FLinearColor& Color, float EmissiveStrength);

	/** 加载引擎基础形状网格（Cube/Sphere/Cylinder/Cone/Plane） */
	static UStaticMesh* LoadBasicShapeMesh(const TCHAR* ShapeName);

	/** 上报展台事件到控制层（屏幕打印与右下角事件流） */
	void EmitShowcaseNotice(const FString& Category, const FString& Title, const FString& Detail) const;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<USceneComponent> RootScene = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UStaticMeshComponent> PedestalMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UStaticMeshComponent> HeroMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UTextRenderComponent> TitleText = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UTextRenderComponent> StatusText = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PedestalMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HeroMID = nullptr;

	FVector HeroRestRelativeLocation = FVector(0.0, 0.0, 95.0);
	FRotator HeroRestRelativeRotation = FRotator::ZeroRotator;
	FVector HeroRestRelativeScale = FVector(1.0, 1.0, 1.0);

	FVector HeroTargetRelativeLocation = FVector(0.0, 0.0, 95.0);
	FRotator HeroTargetRelativeRotation = FRotator::ZeroRotator;
	FVector HeroTargetRelativeScale = FVector(1.0, 1.0, 1.0);

	FLinearColor CurrentColor = FLinearColor(0.18f, 0.36f, 0.65f, 1.0f);
	float CurrentBounceOffset = 0.0f;
	float BounceVelocity = 0.0f;
	float FlashAlpha = 0.0f;
	int32 HitCount = 0;

	FGESShowcaseNotifyDelegate NotifyCallback;
};

/** 展台 1：SpecificTarget 与监听器生命周期演示柱（共放置 3 根，支持独立开关监听与定向触发） */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGESShowcaseTargetPillarActor : public AGESShowcaseBoothBase
{
	GENERATED_BODY()

public:
	AGESShowcaseTargetPillarActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void ResetBoothVisual() override;

	/** 设置柱体编号（1/2/3）并注册默认监听 */
	void SetupPillar(int32 InPillarIndex);

	/** 开启对演示广播事件的监听，底座指示灯变绿 */
	void EnableListening();

	/** 移除对演示广播事件的单个监听，底座指示灯变红 */
	void DisableListening();

	/** 调用 RemoveAllListenersForReceiver 移除该柱体的全部监听 */
	void RemoveAllListening();

	/** 当前是否处于监听状态 */
	bool IsListening() const { return bIsListening; }

	/** 获取柱体编号 */
	int32 GetPillarIndex() const { return PillarIndex; }

	/** 事件回调：由 Showcase.Target.Demo 触发，执行变色弹跳并更新 3D 计数 */
	UFUNCTION()
	void OnTargetDemoEvent(const FString& Label, const FLinearColor& Color, int32 Sequence);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "GESShowcase")
	int32 PillarIndex = 1;

protected:
	/** 刷新底座状态灯颜色与头顶文字 */
	void RefreshListeningIndicator();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UStaticMeshComponent> StatusRingMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> RingMID = nullptr;

	bool bIsListening = false;
};

/** 展台 2 衍生体：动态生成的晚加入监听方块，用于直观演示 Pinned 粘性事件即时同步效果 */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGESShowcaseLateListenerActor : public AGESShowcaseBoothBase
{
	GENERATED_BODY()

public:
	AGESShowcaseLateListenerActor();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 注册 Pinned 演示事件监听；若事件当前已 Pinned，将在本调用内立即收到回调并变金弹跳 */
	void BindToPinnedDemo(int32 InSpawnIndex);

	/** 事件回调：由 Showcase.Pinned.Demo 触发，立即同步金色外观与载荷文字 */
	UFUNCTION()
	void OnPinnedDemoReceived(const FString& Message, const FLinearColor& Color, UGESTestObject* PayloadObj);

private:
	int32 SpawnIndex = 0;
	bool bReceivedPinned = false;
};

/** 展台 2：Pinned 粘性事件与 UObject GC 保活演示展台 */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGESShowcasePinnedBoothActor : public AGESShowcaseBoothBase
{
	GENERATED_BODY()

public:
	AGESShowcasePinnedBoothActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void ResetBoothVisual() override;

	/** 发送带 UObject 载荷的 Pinned 事件并点亮金色信标 */
	void SendPinnedShowcaseEvent(const FString& Message, const FLinearColor& Color);

	/** 在展台上动态生成一个晚加入监听方块，直观展示是否立即触发回调 */
	AGESShowcaseLateListenerActor* SpawnLateListenerCube();

	/** 取消固定事件并熄灭金色信标 */
	void UnpinShowcaseEvent();

	/** 强制触发一次 GC 并汇报 Pinned 内 UObject 的存活/释放状态 */
	bool TriggerGarbageCollectionCheck(FString& OutSummary);

	/** 清理展台上已生成的全部晚加入监听方块 */
	void ClearSpawnedCubes();

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UStaticMeshComponent> BeaconMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BeaconMID = nullptr;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AGESShowcaseLateListenerActor>> SpawnedCubes;

	TWeakObjectPtr<UGESTestObject> TrackedPinnedObject;
	int32 PinnedSequence = 0;
	bool bIsCurrentlyPinned = false;
};

/** 展台 3：数学变换、颜色、枚举与全基础数据类型反应器（可位移/旋转/缩放/变色） */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGESShowcaseReactorActor : public AGESShowcaseBoothBase
{
	GENERATED_BODY()

public:
	AGESShowcaseReactorActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void ResetBoothVisual() override;

	/** 应用来自数学/变换事件的相对位置、旋转与缩放 */
	UFUNCTION(BlueprintCallable, Category = "GESShowcase")
	void ApplyTransformDemo(const FVector& DeltaOffset, const FRotator& TargetRot, const FVector& TargetScale, const FString& Label);

	/** 应用来自颜色或枚举事件的外观变化 */
	UFUNCTION(BlueprintCallable, Category = "GESShowcase")
	void ApplyColorAndLabel(const FLinearColor& NewColor, const FString& Headline, const FString& Detail);

	// 各类数据事件的 C++ 演示回调
	UFUNCTION() void OnVectorDemo(const FVector& Vec);
	UFUNCTION() void OnRotatorDemo(const FRotator& Rot);
	UFUNCTION() void OnTransformDemo(const FTransform& Tr);
	UFUNCTION() void OnColorDemo(const FColor& Col, const FLinearColor& LinCol);
	UFUNCTION() void OnEnumDemo(EGESTestEnum EnumVal, uint8 ByteVal);
	UFUNCTION() void OnNumericDemo(bool bFlag, int32 IntVal, int64 Int64Val, double DoubleVal);
	UFUNCTION() void OnStringTagDemo(const FString& StrVal, FName NameVal, const FText& TextVal, const FGameplayTag& TagVal);
	UFUNCTION() void OnObjectPolyDemo(UGESTestObject* Obj, UClass* Cls, const TSoftObjectPtr<UObject>& SoftObj);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UStaticMeshComponent> AccentConeMesh = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> AccentMID = nullptr;
};

/** 展台 4：容器（Array / Set / Map / 嵌套容器）与结构体（C++ / BP Struct）3D 方块阵列可视化展台 */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGESShowcaseContainerBoothActor : public AGESShowcaseBoothBase
{
	GENERATED_BODY()

public:
	AGESShowcaseContainerBoothActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void ResetBoothVisual() override;

	/** 根据数组高度列表在展台上摆放 3D 柱状条 */
	void VisualizeIntArray(const TArray<int32>& Values, const FLinearColor& BarColor, const FString& Headline);

	/** 根据集合标签在展台上摆放 3D 球体簇 */
	void VisualizeStringSet(const TSet<FString>& Values, const FLinearColor& SphereColor, const FString& Headline);

	/** 根据 Map 键值在展台上摆放彩色键值柱 */
	void VisualizeStringIntMap(const TMap<FString, int32>& MapValues, const FString& Headline);

	/** 根据嵌套二维数组在展台上摆放矩阵方块 */
	void VisualizeNestedMatrix(const TArray<TArray<int32>>& Matrix, const FString& Headline);

	/** 展示结构体字段摘要与视觉脉冲 */
	void VisualizeStructPayload(const FString& Headline, const FString& Summary, const FLinearColor& Color, int32 BlockCount);

	UFUNCTION() void OnArrayEvent(const TArray<int32>& Arr);
	UFUNCTION() void OnSetEvent(const TSet<FString>& SetVal);
	UFUNCTION() void OnMapEvent(const TMap<FString, int32>& MapVal);
	UFUNCTION() void OnComplexStructEvent(const FGESComplexStruct& ComplexVal);

protected:
	/** 清空展台上动态生成的可视化子网格 */
	void ClearVisualBlocks();

	/** 在展台局部位置添加一个动态着色的基础网格 */
	void AddVisualBlock(const TCHAR* ShapeName, const FVector& RelLoc, const FVector& RelScale, const FLinearColor& Color);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> DynamicBlocks;
};

/** 展台 5：蓝图 K2 节点交互演示展台（由 BP_Showcase_K2Nodes 继承并用真实 K2Node 搭建事件图，供演示与教学查阅） */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGESShowcaseK2BoothActor : public AGESShowcaseBoothBase
{
	GENERATED_BODY()

public:
	AGESShowcaseK2BoothActor();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void ResetBoothVisual() override;

	/** 供蓝图 K2 节点回调后调用，驱动 3D 变色弹跳并向事件流上报结果 */
	UFUNCTION(BlueprintCallable, Category = "GESShowcase")
	void NotifyK2VisualEvent(const FString& ModeLabel, const FString& PayloadSummary, FLinearColor FlashColor);

	/** 供蓝图 HasEvent / GetEventListenerCount 节点写入属性后上报真实查询结果 */
	UFUNCTION(BlueprintCallable, Category = "GESShowcase")
	void NotifyK2QueryResult();

	/** 切换 5 号展台蓝图 K2 监听开关（用于配合 HasEvent / ListenerCount 现场验证 true/false 变化） */
	void ToggleK2Listening();

	/** 当前 5 号展台 K2 监听是否处于激活状态 */
	bool IsK2Listening() const { return bK2ListenersRegistered; }

	// 由 BP_Showcase_K2Nodes 使用真实 GameEventNode K2 节点实现的演示动作
	UFUNCTION(BlueprintImplementableEvent, Category = "GESShowcase")
	void BP_DemoRegisterListeners();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESShowcase")
	void BP_DemoSendFuncModeMultiParam();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESShowcase")
	void BP_DemoSendDelegateMode();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESShowcase")
	void BP_DemoSendTagAndLiteral();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESShowcase")
	void BP_DemoQueryAndReport();

	UFUNCTION(BlueprintImplementableEvent, Category = "GESShowcase")
	void BP_DemoUnregisterAll();

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESShowcase")
	int32 DemoSequence = 0;

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESShowcase")
	FString DemoInputText = TEXT("Hello from Blueprint K2Node!");

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESShowcase")
	FVector DemoInputVector = FVector(10.0, 20.0, 30.0);

	UPROPERTY(BlueprintReadWrite, EditAnywhere, Category = "GESShowcase")
	FGESSimpleStruct DemoInputStruct = FGESSimpleStruct(777, TEXT("K2Struct"), true);

	UPROPERTY(BlueprintReadWrite, Category = "GESShowcase")
	bool bLastHasEvent = false;

	UPROPERTY(BlueprintReadWrite, Category = "GESShowcase")
	int32 LastListenerCount = 0;

	bool bK2ListenersRegistered = false;
};

/** 展台 6：C++ <-> Blueprint 跨层互通双塔展台（左塔 C++ 蓝光，右塔 BP 橙光，中桥按派发方向点亮） */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGESShowcaseCrossLayerBoothActor : public AGESShowcaseBoothBase
{
	GENERATED_BODY()

public:
	AGESShowcaseCrossLayerBoothActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void ResetBoothVisual() override;

	/** 触发跨层传输动画（bCppToBP=true 表示左塔发往右塔，false 表示右塔发往左塔） */
	void TriggerCrossLayerTransfer(bool bCppToBP, const FString& ModeLabel, const FString& Detail);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UStaticMeshComponent> CppTowerMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UStaticMeshComponent> BPTowerMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UStaticMeshComponent> BridgeMesh = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UTextRenderComponent> CppTowerLabel = nullptr;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GESShowcase")
	TObjectPtr<UTextRenderComponent> BPTowerLabel = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CppTowerMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BPTowerMID = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BridgeMID = nullptr;

	float CppPulse = 0.0f;
	float BPPulse = 0.0f;
	float BridgePulse = 0.0f;
	FLinearColor BridgeColor = FLinearColor(0.2f, 0.8f, 1.0f, 1.0f);
};
