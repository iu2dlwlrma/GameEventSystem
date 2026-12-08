#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GameEventTestTypes.h"
#include "GameEventShowcaseController.generated.h"

class AGESShowcaseTargetPillarActor;
class AGESShowcasePinnedBoothActor;
class AGESShowcaseReactorActor;
class AGESShowcaseContainerBoothActor;
class AGESShowcaseK2BoothActor;
class AGESShowcaseCrossLayerBoothActor;
class UGESBPFuncModeTestBase;
class UGESBPDelegateModeTestBase;
class UGESBPCrossLayerTestBase;
class UGESBPMultiSenderTestBase;
class UGESBPMultiListenerTestBase;
class UGESTestRunner;

/** 最新一次交互动作的执行与校验状态 */
enum class EGESShowcaseRunStatus : uint8
{
	Ready,
	Running,
	Passed,
	Failed
};

/** 最新一次交互动作的结构化验证结果，直接展示在右侧面板的实时验证卡片中 */
struct FGESShowcaseLastResult
{
	EGESShowcaseRunStatus Status = EGESShowcaseRunStatus::Ready;
	float ProgressRatio = 0.0f;
	FString FeatureTitle = TEXT("等待操作");
	FString ApiUsed = TEXT("点击上方任意功能卡片开始演示");
	FString VerifyDetail = TEXT("每个按钮都会真实派发事件、驱动 3D 展台并校验实际接收结果。");
	FLinearColor AccentColor = FLinearColor(0.28f, 0.78f, 0.96f, 1.0f);
};

/** 单个细分功能演示按钮的完整描述（含分组标题、API 说明与 3D 观察指引） */
struct FGESShowcaseActionDesc
{
	FString GroupName;
	FString ActionId;
	FString Title;
	FString FeatureDesc;
	FString VisualHint;
	FLinearColor AccentColor = FLinearColor(0.22f, 0.56f, 0.92f, 1.0f);
};

DECLARE_MULTICAST_DELEGATE(FGESShowcaseStateChangedDelegate);

/** 3D 交互演示总控：驱动 8 大细分功能页、实时校验结果、分帧可视化压测与 6 座 3D 展台联动 */
UCLASS(BlueprintType)
class GAMEEVENTSHOWCASE_API UGESShowcaseController : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override
	{
		return HasAnyFlags(RF_ClassDefaultObject) ? nullptr : (GetOuter() ? GetOuter()->GetWorld() : nullptr);
	}

	/** 绑定场景中的 6 大 3D 展台、蓝图测试类与回归自检器 */
	void InitializeShowcase(
		const TArray<AGESShowcaseTargetPillarActor*>& InPillars,
		AGESShowcasePinnedBoothActor* InPinnedBooth,
		AGESShowcaseReactorActor* InReactorBooth,
		AGESShowcaseContainerBoothActor* InContainerBooth,
		AGESShowcaseK2BoothActor* InK2Booth,
		AGESShowcaseCrossLayerBoothActor* InCrossLayerBooth,
		TSubclassOf<UGESBPFuncModeTestBase> InFuncModeBPClass,
		TSubclassOf<UGESBPDelegateModeTestBase> InDelegateModeBPClass,
		TSubclassOf<UGESBPCrossLayerTestBase> InCrossLayerBPClass,
		UGESTestRunner* InTestRunner,
		TSubclassOf<UGESBPMultiSenderTestBase> InMultiSenderBPClass = nullptr,
		TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerABPClass = nullptr,
		TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerBBPClass = nullptr,
		TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerCBPClass = nullptr);

	/** 每帧驱动（用于分帧可视化 10,000 次流式压测的真实派发与 3D 连闪动画） */
	void TickShowcase(float DeltaSeconds);

	/** 获取 8 个细分功能标签页名称 */
	static TArray<FString> GetTabNames();

	/** 获取指定标签页下的全部细分演示按钮列表 */
	static TArray<FGESShowcaseActionDesc> GetActionsForTab(int32 TabIndex);

	/** 执行指定 ActionId 对应的真实事件演示与结果校验 */
	void ExecuteAction(const FString& ActionId);

	/** 重置全部 6 座 3D 展台与监听状态 */
	void ResetStage();

	/** 获取最新一次交互动作的结构化验证结果 */
	const FGESShowcaseLastResult& GetLastResult() const { return LastResult; }

	/** 获取累计手动触发次数 */
	int32 GetTotalDispatchedCount() const { return TotalDispatchedCount; }

	/** 获取当前 `Showcase.Target.Demo` 监听柱数量 */
	int32 GetTargetDemoListenerCount() const;

	/** 获取 `Showcase.Pinned.Demo` 当前是否处于 Pinned 状态 */
	bool IsPinnedDemoActive() const;

	/** 当前是否正在执行分帧流式 10,000 次压测 */
	bool IsStreamingStressActive() const { return bStreamingStressActive; }

	/** 状态变更广播，供右侧控制面板与左上状态条刷新 */
	FGESShowcaseStateChangedDelegate OnStateChanged;

private:
	/** 更新最新验证结果卡片、写入日志并在屏幕左上角打印简明提示 */
	void ReportActionResult(
		EGESShowcaseRunStatus Status,
		const FString& FeatureTitle,
		const FString& ApiUsed,
		const FString& VerifyDetail,
		const FLinearColor& AccentColor,
		float ProgressRatio = 1.0f,
		bool bPrintToScreen = true);

	/** 驱动全部 6 座 3D 展台同步波浪响应 */
	void PulseAllBoothsWave(const FLinearColor& WaveColor, const FString& Headline, const FString& Detail);

	/** 停止可能正在进行的流式压测并清理其临时监听 */
	void StopStreamingStressIfActive();

	/** 展台自身回调事件的日志接收入口 */
	void HandleBoothNotification(const FString& Category, const FString& Title, const FString& Detail);

	// Tab 0：基础派发
	void ExecTargetBroadcast();
	void ExecTargetSpecific(int32 PillarIndex);
	void ExecCoreNoParam();
	void ExecCoreMultiParam();
	void ExecCoreDuplicateGuard();

	// Tab 1：监听管理
	void ExecTargetToggleListen(int32 PillarIndex);
	void ExecTargetRemoveAllFirst();
	void ExecTargetQueryState();
	void ExecListenerGCAutoClean();

	// Tab 2：Pinned 粘性
	void ExecPinnedSend(bool bOverwrite);
	void ExecPinnedSpawnLate();
	void ExecPinnedUnpin();
	void ExecPinnedGCCheck();
	void ExecPinnedClearCubes();

	// Tab 3：基础与数学
	void ExecDataNumericExtremes();
	void ExecDataStringAndTag();
	void ExecDataVectorMove();
	void ExecDataRotatorSpin();
	void ExecDataTransformCombo();
	void ExecDataColorCycle();
	void ExecDataAllEnums();
	void ExecDataObjectPolyAndSoft();

	// Tab 4：容器与结构体
	void ExecDataArrayBars();
	void ExecDataSetSpheres();
	void ExecDataMapPillars();
	void ExecDataNestedContainers();
	void ExecDataStructsAllLevels();
	void ExecDataMulti0To8();
	void ExecDataConvertTo14();

	// Tab 5：蓝图 K2 节点
	void ExecK2FuncMultiParam();
	void ExecK2DelegateMode();
	void ExecK2TagAndLiteral();
	void ExecK2QueryNodes();
	void ExecK2ToggleListeners();
	void ExecK2FullFuncModeSuite();
	void ExecK2FullDelegateAllTypes();
	void ExecK2MultiBPBroadcast();
	void ExecK2MultiBPRelayPinned();

	// Tab 6：跨层互通
	void ExecCrossCppToBPFuncPrim();
	void ExecCrossCppToBPFuncComplex();
	void ExecCrossCppToBPDelCompat();
	void ExecCrossCppToBPDelPinned();
	void ExecCrossBPToCppUFunc();
	void ExecCrossBPToCppLambda();
	void ExecCrossBPToCppPinned();

	// Tab 7：压测与安全
	void ExecStress10kStreamingStart();
	void ExecStress10kSyncBenchmark();
	void ExecStress4Threads();
	void ExecStress8ThreadsChurn();
	void ExecSafetyMismatchGuard();
	void ExecSafetyReentrancy();
	void ExecManualSelfCheck30();

	UPROPERTY(Transient)
	TArray<TObjectPtr<AGESShowcaseTargetPillarActor>> TargetPillars;

	UPROPERTY(Transient)
	TObjectPtr<AGESShowcasePinnedBoothActor> PinnedBooth = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<AGESShowcaseReactorActor> ReactorBooth = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<AGESShowcaseContainerBoothActor> ContainerBooth = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<AGESShowcaseK2BoothActor> K2Booth = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<AGESShowcaseCrossLayerBoothActor> CrossLayerBooth = nullptr;

	UPROPERTY(Transient)
	TSubclassOf<UGESBPFuncModeTestBase> FuncModeBPClass;

	UPROPERTY(Transient)
	TSubclassOf<UGESBPDelegateModeTestBase> DelegateModeBPClass;

	UPROPERTY(Transient)
	TSubclassOf<UGESBPCrossLayerTestBase> CrossLayerBPClass;

	UPROPERTY(Transient)
	TSubclassOf<UGESBPMultiSenderTestBase> MultiBPSenderBPClass;

	UPROPERTY(Transient)
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerABPClass;

	UPROPERTY(Transient)
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerBBPClass;

	UPROPERTY(Transient)
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerCBPClass;

	UPROPERTY(Transient)
	TObjectPtr<UGESTestRunner> TestRunner = nullptr;

	FGESShowcaseLastResult LastResult;

	int32 TotalDispatchedCount = 0;
	int32 TargetSeq = 0;
	int32 VectorStep = 0;
	int32 RotatorStep = 0;
	int32 TransformStep = 0;
	int32 ColorStep = 0;
	int32 EnumStep = 0;

	// 分帧可视化 10,000 次流式压测状态
	bool bStreamingStressActive = false;
	int32 StreamingTotalTarget = 10000;
	int32 StreamingBatchPerFrame = 250;
	int32 StreamingSentCount = 0;
	int32 StreamingReceivedCount = 0;
	int64 StreamingPayloadChecksum = 0;
	int32 StreamingWaveStep = 0;
	double StreamingDispatchCpuSec = 0.0;
	double StreamingWallStartSec = 0.0;
	FString StreamingLambdaId;
};
