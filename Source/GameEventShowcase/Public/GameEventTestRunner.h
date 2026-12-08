#pragma once

#include "CoreMinimal.h"
#include "GameEventTestTypes.h"
#include "GameEventTestBlueprintBase.h"
#include "GameEventTestRunner.generated.h"

DECLARE_MULTICAST_DELEGATE(FGESTestSuiteCompletedDelegate);

/** 运行时综合测试调度器，同时在编辑器 PIE 与打包客户端中执行全部 C++、蓝图与跨层用例 */
UCLASS(BlueprintType)
class GAMEEVENTSHOWCASE_API UGESTestRunner : public UObject
{
	GENERATED_BODY()

public:
	virtual UWorld* GetWorld() const override
	{
		return HasAnyFlags(RF_ClassDefaultObject) ? nullptr : (GetOuter() ? GetOuter()->GetWorld() : nullptr);
	}

	/** 配置蓝图测试子类引用，由 GameMode 在启动时注入 */
	void ConfigureBlueprintClasses(
		TSubclassOf<UGESBPFuncModeTestBase> InFuncModeClass,
		TSubclassOf<UGESBPDelegateModeTestBase> InDelegateModeClass,
		TSubclassOf<UGESBPCrossLayerTestBase> InCrossLayerClass,
		TSubclassOf<UGESBPMultiSenderTestBase> InMultiSenderClass = nullptr,
		TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerAClass = nullptr,
		TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerBClass = nullptr,
		TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerCClass = nullptr);

	/** 清空历史结果并执行全部测试套件 */
	void RunAllSuites();

	/** 按索引执行单个测试套件（0=C++核心, 1=C++数据结构, 2=C++并发性能, 3=BP函数模式, 4=BP委托全类型, 5=跨层互通） */
	void RunSingleSuite(int32 SuiteIndex);

	/** 清空当前记录的测试结果 */
	void ClearResults();

	/** 获取全部已记录的测试用例结果 */
	const TArray<FGESTestCaseResult>& GetResults() const { return Results; }

	/** 统计通过用例数 */
	int32 GetPassedCount() const;

	/** 统计失败用例数 */
	int32 GetFailedCount() const;

	/** 统计累计耗时（毫秒） */
	double GetTotalDurationMs() const;

	/** 将测试结果导出到 Saved/Logs/GESTestReport.txt 供自动化或人工复查 */
	FString WriteReportFile() const;

	/** 测试执行完毕后触发，供 UMG 刷新视图 */
	FGESTestSuiteCompletedDelegate OnTestsUpdated;

private:
	/** 记录单条用例结果并输出统一日志 */
	void RunCase(const FString& Category, const FString& Name, TFunctionRef<bool(FString& OutDetail)> Body);

	/** 执行 C++ 核心功能套件 */
	void RunCppCoreSuite();

	/** 执行 C++ 全数据结构套件 */
	void RunCppDataTypesSuite();

	/** 执行 C++ 多线程并发与压力基准套件 */
	void RunCppConcurrencySuite();

	/** 执行蓝图 FunctionName 模式套件 */
	void RunBPFuncModeSuite();

	/** 执行蓝图 Delegate 模式与全数据结构套件 */
	void RunBPDelegateModeSuite();

	/** 执行 C++ 与蓝图双向跨层互通套件 */
	void RunCrossLayerSuite();

	/** 执行跨多蓝图独立资产 K2Node 广播、链式转发与粘性事件套件 */
	void RunMultiBlueprintSuite();

	/** 获取可用的有效 WorldContext 对象 */
	UObject* GetEffectiveWorldContext() const;

	UPROPERTY()
	TSubclassOf<UGESBPFuncModeTestBase> FuncModeBPClass;

	UPROPERTY()
	TSubclassOf<UGESBPDelegateModeTestBase> DelegateModeBPClass;

	UPROPERTY()
	TSubclassOf<UGESBPCrossLayerTestBase> CrossLayerBPClass;

	UPROPERTY()
	TSubclassOf<UGESBPMultiSenderTestBase> MultiBPSenderBPClass;

	UPROPERTY()
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerABPClass;

	UPROPERTY()
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerBBPClass;

	UPROPERTY()
	TSubclassOf<UGESBPMultiListenerTestBase> MultiBPListenerCBPClass;

	TArray<FGESTestCaseResult> Results;
};
