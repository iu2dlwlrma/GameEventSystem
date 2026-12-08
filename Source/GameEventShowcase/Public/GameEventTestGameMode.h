#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameEventTestGameMode.generated.h"

class UGESBPFuncModeTestBase;
class UGESBPDelegateModeTestBase;
class UGESBPCrossLayerTestBase;
class UGESBPMultiSenderTestBase;
class UGESBPMultiListenerTestBase;
class AGESShowcaseK2BoothActor;
class UGESTestWidget;
class UGESTestRunner;
class UGESShowcaseController;
class UMaterialInterface;

/** 演示与测试主关卡 GameMode：负责绑定 3D 演示舞台、切换固定展厅机位并挂载交互控制台 HUD */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API AGameEventTestGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGameEventTestGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** 供 BP_GameEventTestGameMode 持有蓝图 FunctionName 模式测试类引用（确保 Cooker 打包收录） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<UGESBPFuncModeTestBase> FuncModeBPClass;

	/** 供 BP_GameEventTestGameMode 持有蓝图 Delegate 全类型测试类引用 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<UGESBPDelegateModeTestBase> DelegateModeBPClass;

	/** 供 BP_GameEventTestGameMode 持有跨层互通测试蓝图引用 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<UGESBPCrossLayerTestBase> CrossLayerBPClass;

	/** 供 BP_GameEventTestGameMode 持有跨多蓝图独立发送端测试蓝图（仅含 SendEvent） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<UGESBPMultiSenderTestBase> MultiBPSenderBPClass;

	/** 供 BP_GameEventTestGameMode 持有跨多蓝图监听端 A（FunctionName 模式 + 链式转发） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerABPClass;

	/** 供 BP_GameEventTestGameMode 持有跨多蓝图监听端 B（Delegate 模式 + 接收转发与 Pinned） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerBBPClass;

	/** 供 BP_GameEventTestGameMode 持有跨多蓝图监听端 C（第 3 个独立监听蓝图，与 A/B 共同接收 D 发送的广播与 Pinned） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerCBPClass;

	/** 供 BP_GameEventTestGameMode 持有 5 号 3D 展台蓝图类（使用真实 K2Node） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<AGESShowcaseK2BoothActor> K2BoothBPClass;

	/** 供 BP_GameEventTestGameMode 持有演示材质引用（确保打包收录 M_ShowcaseSurface） */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TObjectPtr<UMaterialInterface> ShowcaseMaterial = nullptr;

	/** 交互控制台 HUD 控件蓝图类 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "GESTest")
	TSubclassOf<UGESTestWidget> HUDWidgetClass;

protected:
	/** 在关卡中查找已摆放的展台；若为空白关卡则自动补齐 3D 舞台与展台 */
	void BindOrSpawnShowcaseStage();

	/** 将本地玩家视角绑定到展厅固定俯视机位并开启鼠标交互 */
	void SetupShowcaseCameraAndInput();

	/** 命令行自动化验收模式（仅携带 -AutoExitAfterGESTests 时触发） */
	void RunAutomatedVerificationAndExit();

	UPROPERTY(Transient)
	TObjectPtr<UGESTestRunner> TestRunner = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UGESShowcaseController> ShowcaseController = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<UGESTestWidget> ActiveHUDWidget = nullptr;
};
