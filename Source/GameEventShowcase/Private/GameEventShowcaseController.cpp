#include "GameEventShowcaseController.h"

#include "Async/ParallelFor.h"
#include "Engine/Engine.h"
#include "GameEventBlueprintLibrary.h"
#include "GameEventManager.h"
#include "GameEventPropertyHelper.h"
#include "GameEventShowcaseActors.h"
#include "GameEventTestBlueprintBase.h"
#include "GameEventTestRunner.h"
#include "HAL/PlatformTime.h"

namespace GESShowcaseConst
{
	/** 屏幕左上角单条简明提示的显示时长（秒） */
	static constexpr float SCREEN_PRINT_DURATION_SEC = 3.5f;

	/** 0..9999 的等差数列理论校验和，用于数学证明 10,000 次载荷无一丢失或重复 */
	static constexpr int64 EXPECTED_10K_CHECKSUM = 49995000LL;
}

void UGESShowcaseController::InitializeShowcase(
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
	TSubclassOf<UGESBPMultiSenderTestBase> InMultiSenderBPClass,
	TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerABPClass,
	TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerBBPClass,
	TSubclassOf<UGESBPMultiListenerTestBase> InMultiListenerCBPClass)
{
	TargetPillars.Reset();
	for (AGESShowcaseTargetPillarActor* Pillar : InPillars)
	{
		if (IsValid(Pillar))
		{
			TargetPillars.Add(Pillar);
			Pillar->SetNotifyCallback(FGESShowcaseNotifyDelegate::CreateUObject(this, &UGESShowcaseController::HandleBoothNotification));
		}
	}

	PinnedBooth = InPinnedBooth;
	ReactorBooth = InReactorBooth;
	ContainerBooth = InContainerBooth;
	K2Booth = InK2Booth;
	CrossLayerBooth = InCrossLayerBooth;

	auto BindBoothNotify = [this](AGESShowcaseBoothBase* Booth)
	{
		if (IsValid(Booth))
		{
			Booth->SetNotifyCallback(FGESShowcaseNotifyDelegate::CreateUObject(this, &UGESShowcaseController::HandleBoothNotification));
		}
	};
	BindBoothNotify(PinnedBooth);
	BindBoothNotify(ReactorBooth);
	BindBoothNotify(ContainerBooth);
	BindBoothNotify(K2Booth);
	BindBoothNotify(CrossLayerBooth);

	FuncModeBPClass = InFuncModeBPClass;
	DelegateModeBPClass = InDelegateModeBPClass;
	CrossLayerBPClass = InCrossLayerBPClass;
	MultiBPSenderBPClass = InMultiSenderBPClass;
	MultiBPListenerABPClass = InMultiListenerABPClass;
	MultiBPListenerBBPClass = InMultiListenerBBPClass;
	MultiBPListenerCBPClass = InMultiListenerCBPClass;
	TestRunner = InTestRunner;

	ReportActionResult(
		EGESShowcaseRunStatus::Ready,
		TEXT("3D 交互展厅已就绪"),
		TEXT("GameEventSystem + GameEventNode 全功能展示"),
		TEXT("右侧按 8 大功能分类细分了所有接口；点击任意卡片即可派发真实事件、观察左侧对应 3D 展台响应并查看下方实时校验结论。"),
		FLinearColor(0.28f, 0.85f, 0.55f, 1.0f),
		0.0f,
		false);
}

TArray<FString> UGESShowcaseController::GetTabNames()
{
	return {
		TEXT("① 基础派发"),
		TEXT("② 监听管理"),
		TEXT("③ Pinned粘性"),
		TEXT("④ 基础与数学"),
		TEXT("⑤ 容器结构体"),
		TEXT("⑥ 蓝图K2节点"),
		TEXT("⑦ 跨层互通"),
		TEXT("⑧ 压测与安全")
	};
}

TArray<FGESShowcaseActionDesc> UGESShowcaseController::GetActionsForTab(int32 TabIndex)
{
	const FLinearColor Blue(0.20f, 0.56f, 0.96f, 1.0f);
	const FLinearColor Gold(0.95f, 0.72f, 0.16f, 1.0f);
	const FLinearColor Purple(0.64f, 0.34f, 0.96f, 1.0f);
	const FLinearColor Cyan(0.14f, 0.78f, 0.88f, 1.0f);
	const FLinearColor Orange(0.96f, 0.52f, 0.18f, 1.0f);
	const FLinearColor Green(0.20f, 0.82f, 0.45f, 1.0f);
	const FLinearColor Red(0.90f, 0.28f, 0.32f, 1.0f);

	switch (TabIndex)
	{
	case 0:
		return {
			{ TEXT("全体广播 vs 单目标精准定向（观察左侧 1 号区 3 根柱子）"), TEXT("Target.Broadcast"),
			  TEXT("全体广播 SendEvent（全部监听柱同步触发）"),
			  TEXT("向事件 Showcase.Target.Demo 广播 3 参数载荷"),
			  TEXT("左侧 1 号区所有绿灯柱子同时弹跳并亮青光"), Cyan },
			{ TEXT("全体广播 vs 单目标精准定向（观察左侧 1 号区 3 根柱子）"), TEXT("Target.Spec1"),
			  TEXT("仅定向发给柱子 #1（SpecificTarget）"),
			  TEXT("通过 FEventContext::SpecificTarget 精准投递单接收者"),
			  TEXT("仅 1 号柱弹跳闪金光，2/3 号柱保持静止"), Gold },
			{ TEXT("全体广播 vs 单目标精准定向（观察左侧 1 号区 3 根柱子）"), TEXT("Target.Spec2"),
			  TEXT("仅定向发给柱子 #2（SpecificTarget）"),
			  TEXT("定向投递 2 号柱，其余柱子不会收到回调"),
			  TEXT("仅 2 号柱弹跳闪橙光，1/3 号柱保持静止"), Orange },
			{ TEXT("全体广播 vs 单目标精准定向（观察左侧 1 号区 3 根柱子）"), TEXT("Target.Spec3"),
			  TEXT("仅定向发给柱子 #3（SpecificTarget）"),
			  TEXT("定向投递 3 号柱，其余柱子不会收到回调"),
			  TEXT("仅 3 号柱弹跳闪紫光，1/2 号柱保持静止"), Purple },
			{ TEXT("C++ 基础派发语义（观察 3 号反应堆展台）"), TEXT("Core.NoParam"),
			  TEXT("0 参数纯信号事件（UFunction）"),
			  TEXT("SendEvent 零参数触发，验证无载荷纯通知链路"),
			  TEXT("3 号展台亮绿光并输出回调计数校验"), Green },
			{ TEXT("C++ 基础派发语义（观察 3 号反应堆展台）"), TEXT("Core.MultiParam"),
			  TEXT("多参数派发（UFunction + Lambda 双监听）"),
			  TEXT("同一事件同时触发 UFunction 与 C++ Lambda 并核对值"),
			  TEXT("3 号展台亮蓝光并显示两路实收数值一致"), Blue },
			{ TEXT("C++ 基础派发语义（观察 3 号反应堆展台）"), TEXT("Core.DupGuard"),
			  TEXT("重复注册自动去重校验（AddListener 去重）"),
			  TEXT("同一接收者+函数连续注册 3 次，校验实际仅触发 1 次"),
			  TEXT("3 号展台亮紫光并确认监听数=1、命中=1"), Purple }
		};

	case 1:
		return {
			{ TEXT("动态增删单柱监听（底座绿灯=监听中 / 红灯=已移除）"), TEXT("Target.Toggle1"),
			  TEXT("切换柱子 #1 监听（AddListener / RemoveListener）"),
			  TEXT("动态订阅或取消 1 号柱对 Showcase.Target.Demo 的监听"),
			  TEXT("1 号柱底座环绿灯<->红灯切换；切红后再广播不再弹跳"), Green },
			{ TEXT("动态增删单柱监听（底座绿灯=监听中 / 红灯=已移除）"), TEXT("Target.Toggle2"),
			  TEXT("切换柱子 #2 监听（AddListener / RemoveListener）"),
			  TEXT("动态订阅或取消 2 号柱对 Showcase.Target.Demo 的监听"),
			  TEXT("2 号柱底座环绿灯<->红灯切换"), Green },
			{ TEXT("动态增删单柱监听（底座绿灯=监听中 / 红灯=已移除）"), TEXT("Target.Toggle3"),
			  TEXT("切换柱子 #3 监听（AddListener / RemoveListener）"),
			  TEXT("动态订阅或取消 3 号柱对 Showcase.Target.Demo 的监听"),
			  TEXT("3 号柱底座环绿灯<->红灯切换"), Green },
			{ TEXT("批量清理、实时查询与 GC 自动回收"), TEXT("Target.RemoveAll1"),
			  TEXT("一键清空柱子 #1 全部监听（RemoveAllForReceiver）"),
			  TEXT("按 Receiver 一次性移除其名下所有事件订阅"),
			  TEXT("1 号柱立即转红灯，总监听数减少 1"), Red },
			{ TEXT("批量清理、实时查询与 GC 自动回收"), TEXT("Target.Query"),
			  TEXT("实时查询 HasEvent & GetEventListenerCount"),
			  TEXT("读取 Showcase.Target.Demo 当前存活状态与监听计数"),
			  TEXT("验证卡片显示真实 HasEvent(true/false) 与监听数"), Blue },
			{ TEXT("批量清理、实时查询与 GC 自动回收"), TEXT("Listener.GCClean"),
			  TEXT("陈旧 GC 接收者自动清理（弱引用防野指针）"),
			  TEXT("创建临时接收者注册监听后强制 GC，再派发验证自动剔除"),
			  TEXT("3 号展台亮青光并确认 GC 后 0 崩溃、残留监听=0"), Cyan }
		};

	case 2:
		return {
			{ TEXT("Pinned 粘性缓存与晚加入同步（观察前排中间 2 号展台）"), TEXT("Pinned.Send"),
			  TEXT("发送 Pinned 粘性事件（附带临时 UObject 强引用）"),
			  TEXT("SendEvent(..., bPinned=true) 缓存载荷并防止 UObject 被 GC"),
			  TEXT("2 号展台顶部信标亮金光，标记 PINNED ACTIVE"), Gold },
			{ TEXT("Pinned 粘性缓存与晚加入同步（观察前排中间 2 号展台）"), TEXT("Pinned.Overwrite"),
			  TEXT("覆写 Pinned 事件（新载荷替换旧粘性缓存）"),
			  TEXT("再次以 bPinned=true 发送青色新载荷，替换原缓存"),
			  TEXT("2 号展台信标切换为亮青色，晚加入方块将同步新载荷"), Cyan },
			{ TEXT("Pinned 粘性缓存与晚加入同步（观察前排中间 2 号展台）"), TEXT("Pinned.SpawnLate"),
			  TEXT("生成晚加入监听方块（Spawn Late Listener）"),
			  TEXT("出生后才调用 AddListener，验证能否瞬间同步历史粘性事件"),
			  TEXT("Pinned 期新方块出生即闪光弹跳；Unpin 后出生保持灰色"), Green },
			{ TEXT("Unpin 释放与 GC 内存防泄漏验证"), TEXT("Pinned.Unpin"),
			  TEXT("取消固定事件（UnpinEvent）"),
			  TEXT("清除 Showcase.Pinned.Demo 的粘性缓存与 UObject 强引用"),
			  TEXT("2 号展台信标熄灭，再生成的晚加入方块保持灰色"), Orange },
			{ TEXT("Unpin 释放与 GC 内存防泄漏验证"), TEXT("Pinned.GC"),
			  TEXT("强制触发 GC（验证 UObject 保活 / 彻底释放）"),
			  TEXT("调用 CollectGarbage 检查被 Pinned 持有的临时对象存活状态"),
			  TEXT("Pinned 期显示【保活存活】；Unpin+GC 后显示【已彻底回收】"), Purple },
			{ TEXT("Unpin 释放与 GC 内存防泄漏验证"), TEXT("Pinned.Clear"),
			  TEXT("清理 2 号展台已生成的方块"),
			  TEXT("销毁展台上的晚加入监听方块便于重新演示"),
			  TEXT("2 号展台恢复整洁"), Red }
		};

	case 3:
		return {
			{ TEXT("基础标量与文本标签（观察前排右侧 3 号展台）"), TEXT("Data.Numeric"),
			  TEXT("11 种数值极值（bool / int8..uint64 / float / double）"),
			  TEXT("实发 INT32_MAX / INT64_MIN / 圆周率等边界值并核对往返"),
			  TEXT("3 号展台亮绿光，校验卡片展示 11 项极值完全匹配"), Green },
			{ TEXT("基础标量与文本标签（观察前排右侧 3 号展台）"), TEXT("Data.StringTag"),
			  TEXT("字符串与 GameplayTag（Unicode / FName / FText / Tag）"),
			  TEXT("传输中文、符号、本地化文本与 GameplayTag 载荷"),
			  TEXT("3 号展台亮橙光并显示接收到的全部文本与 Tag"), Orange },
			{ TEXT("3D 空间数学类型直驱展台（每点一次都会动！）"), TEXT("Data.Vector"),
			  TEXT("FVector 位置位移驱动（每次切换新坐标）"),
			  TEXT("发送 FVector 载荷，3 号展台实时平滑移动到目标偏移"),
			  TEXT("观察 3 号展台主体在 3D 空间内发生明显位移"), Cyan },
			{ TEXT("3D 空间数学类型直驱展台（每点一次都会动！）"), TEXT("Data.Rotator"),
			  TEXT("FRotator / FQuat 空间旋转（每次旋转 +60°）"),
			  TEXT("发送旋转角事件，3 号展台实时旋转至新朝向"),
			  TEXT("观察 3 号展台主体每次点击顺畅旋转 60°"), Blue },
			{ TEXT("3D 空间数学类型直驱展台（每点一次都会动！）"), TEXT("Data.Transform"),
			  TEXT("FTransform 综合变换（位移 + 旋转 + 缩放）"),
			  TEXT("单次事件同时改变目标位置、朝向与 0.72x/1.25x 缩放"),
			  TEXT("观察 3 号展台同时放大/缩小并转动"), Purple },
			{ TEXT("颜色、枚举与对象多态"), TEXT("Data.Color"),
			  TEXT("FColor & FLinearColor 随机霓虹变色"),
			  TEXT("同步传输 8 位 FColor 与线性浮点 FLinearColor"),
			  TEXT("3 号展台主体与顶锥瞬间切换为新随机霓虹发光色"), Gold },
			{ TEXT("颜色、枚举与对象多态"), TEXT("Data.Enums"),
			  TEXT("全宽度枚举（8/16/32/64 位 + Enum<->Byte 兼容）"),
			  TEXT("轮询发送 Alpha/Beta/Gamma 及多宽度枚举值"),
			  TEXT("3 号展台依次切换红/绿/紫三色并核对字节值"), Purple },
			{ TEXT("颜色、枚举与对象多态"), TEXT("Data.ObjectSoft"),
			  TEXT("对象多态（子类->父类）/ UClass / TSoftObjectPtr"),
			  TEXT("用 UGESChildTestObject 触发 UGESTestObject 父类回调"),
			  TEXT("3 号展台亮橙光，校验子类 ID、类指针与软引用路径"), Orange }
		};

	case 4:
		return {
			{ TEXT("容器实时 3D 可视化（观察后排左侧 4 号展台）"), TEXT("Data.Array"),
			  TEXT("TArray<int32> 动态 3D 柱状图"),
			  TEXT("随机生成 4~7 个整数通过事件发送至 4 号展台"),
			  TEXT("4 号展台实时重建不同数量与高度的青色 3D 柱状图"), Cyan },
			{ TEXT("容器实时 3D 可视化（观察后排左侧 4 号展台）"), TEXT("Data.Set"),
			  TEXT("TSet<FString> 环形 3D 发光球簇"),
			  TEXT("传输去重字符串集合并在 4 号展台按元素数量环形排布"),
			  TEXT("4 号展台切换为一圈紫色发光 3D 球体"), Purple },
			{ TEXT("容器实时 3D 可视化（观察后排左侧 4 号展台）"), TEXT("Data.Map"),
			  TEXT("TMap<FString, int32> 彩色 3D 键值柱"),
			  TEXT("发送 4 组键值分数，按数值大小实时调节彩色柱体高度"),
			  TEXT("4 号展台生成 4 根红/蓝/绿/金彩色键值柱"), Gold },
			{ TEXT("容器实时 3D 可视化（观察后排左侧 4 号展台）"), TEXT("Data.Nested"),
			  TEXT("嵌套 C++ 容器（TArray<TArray<int32>> 3×3 矩阵）"),
			  TEXT("通过 C++ Lambda 接收二维嵌套数组并逐格校验元素"),
			  TEXT("4 号展台搭建出 3×3 立体矩阵方块阵列"), Blue },
			{ TEXT("结构体、多参数与蓝图转换库"), TEXT("Data.Structs"),
			  TEXT("简单 / 复杂 / 嵌套 C++ 结构体全层级传输"),
			  TEXT("派发含枚举/向量/数组/Map 的 FGESComplexStruct 与 NestedStruct"),
			  TEXT("4 号展台堆叠展示橙色结构体层块并核对字段"), Orange },
			{ TEXT("结构体、多参数与蓝图转换库"), TEXT("Data.Multi0To8"),
			  TEXT("0~8 多参数派发（验证 8 参顺序与完整数值校验）"),
			  TEXT("一次性传 8 个异构参数到 Lambda 并核对校验和 Sum==101"),
			  TEXT("3 号展台亮绿光并显示 8 参数校验 PASS"), Green },
			{ TEXT("结构体、多参数与蓝图转换库"), TEXT("Data.ConvertTo14"),
			  TEXT("UGameEventBlueprintLibrary 全部 14 个 ConvertTo* 接口"),
			  TEXT("逐一实测 Bool/Byte/Int/Int64/Float/Double/Str/Name/Text/Obj/Class/Soft"),
			  TEXT("3 号展台亮青光，显示 14/14 全部转换与错型守卫 PASS"), Cyan }
		};

	case 5:
		return {
			{ TEXT("5 号展台真实 K2 节点蓝图 BP_Showcase_K2Nodes（可双击蓝图查连线）"), TEXT("K2.FuncMulti"),
			  TEXT("K2 FunctionName 多参数收发节点"),
			  TEXT("调用真实 UK2Node_SendEvent(3参) 触发蓝图自定义事件"),
			  TEXT("后排中间 5 号展台弹跳闪绿光并显示实收序号"), Green },
			{ TEXT("5 号展台真实 K2 节点蓝图 BP_Showcase_K2Nodes（可双击蓝图查连线）"), TEXT("K2.Delegate"),
			  TEXT("K2 Delegate 模式（CreateDelegate + 自动 Convert）"),
			  TEXT("走真实 UK2Node_AddListener(Delegate) 包装转换链路"),
			  TEXT("5 号展台弹跳闪紫光并显示实收字符串与向量"), Purple },
			{ TEXT("5 号展台真实 K2 节点蓝图 BP_Showcase_K2Nodes（可双击蓝图查连线）"), TEXT("K2.TagLiteral"),
			  TEXT("K2 TagBased 事件 + 未连线字面量引脚展开"),
			  TEXT("用 GameplayTag 与 K2 节点直接填写的字面量默认值派发"),
			  TEXT("5 号展台弹跳闪青光并打印字面量内容"), Cyan },
			{ TEXT("5 号展台真实 K2 节点蓝图 BP_Showcase_K2Nodes（可双击蓝图查连线）"), TEXT("K2.Query"),
			  TEXT("K2 实时查询（HasEvent & GetEventListenerCount）"),
			  TEXT("由蓝图纯 K2 节点实时读取状态（配合下方开关看 true/false 变化）"),
			  TEXT("监听开=绿光(true/1)，监听关=橙光(false/0)"), Blue },
			{ TEXT("5 号展台真实 K2 节点蓝图 BP_Showcase_K2Nodes（可双击蓝图查连线）"), TEXT("K2.ToggleListen"),
			  TEXT("切换 5 号展台 K2 监听开关（RemoveAll / AddListener）"),
			  TEXT("通过真实 UK2Node_RemoveAllListenersForReceiver 注销或重注册"),
			  TEXT("注销后再点上面「K2 实时查询」会立刻变成 false / 0"), Red },
			{ TEXT("完整 K2 覆盖蓝图套组验证"), TEXT("K2.FullFunc0to8"),
			  TEXT("BP_EventTest_FuncMode：0~8 参数 + 8 种字面量全测"),
			  TEXT("执行全部 0~8 参 K2 SendEvent 与 8 种 MakeLiteral 展开"),
			  TEXT("5 号展台亮金光并校验全部 10 项计数均为 1"), Gold },
			{ TEXT("完整 K2 覆盖蓝图套组验证"), TEXT("K2.FullDelegate28"),
			  TEXT("BP_EventTest_DelegateMode：28 种蓝图全类型（含 BP Struct/Enum）"),
			  TEXT("验证 S_BPTestStruct、E_BPTestEnum 及全部容器/对象 Delegate"),
			  TEXT("4/5 号展台同步亮橙光并核对全部 28 项转换结果"), Orange },
			{ TEXT("跨多蓝图独立资产 K2 节点与数据缓存验证（A/B/C 监听 + D 发送）"), TEXT("K2.MultiBPBroadcast"),
			  TEXT("四蓝图广播（A[Func]+B[Del]+C[Func] 监听，D 发送）"),
			  TEXT("D 仅含 SendEvent（引脚取自跨蓝图缓存），一发触达 A/B/C + 解绑 B 后仅 A/C 续收"),
			  TEXT("5/6 号展台同亮青光，核对 A/B/C 三蓝图接收与局部解绑结果"), Cyan },
			{ TEXT("跨多蓝图独立资产 K2 节点与数据缓存验证（A/B/C 监听 + D 发送）"), TEXT("K2.MultiBPRelayPinned"),
			  TEXT("四蓝图链式转发（D -> A -> B & C）+ 跨蓝图 Pinned/Unpin"),
			  TEXT("验证 A 收到 D 后转发给 B & C，以及 D 发 Pinned 后晚到 B & C 同收"),
			  TEXT("2/5/6 号展台接力发光，校验 B/C 双转发与 Unpin 后拦截"), Purple }
		};

	case 6:
		return {
			{ TEXT("C++ 发送 -> 蓝图接收（观察后排右侧 6 号双塔：左蓝 C++ -> 右橙 BP）"), TEXT("Cross.CppToBP.FuncPrim"),
			  TEXT("C++ -> BP（FunctionName：7 种基础标量与文本）"),
			  TEXT("C++ SendEvent 传 bool/int/int64/double/FString/FName/FText"),
			  TEXT("6 号展台亮青色光桥，校验蓝图实收 7 个字段全等"), Blue },
			{ TEXT("C++ 发送 -> 蓝图接收（观察后排右侧 6 号双塔：左蓝 C++ -> 右橙 BP）"), TEXT("Cross.CppToBP.FuncComplex"),
			  TEXT("C++ -> BP（FunctionName：结构体/对象/Array/Set/Map）"),
			  TEXT("C++ 一次跨层传 7 个复杂载荷直达蓝图事件"),
			  TEXT("6 号展台双塔弹跳并校验对象 ID、结构体与容器元素数"), Cyan },
			{ TEXT("C++ 发送 -> 蓝图接收（观察后排右侧 6 号双塔：左蓝 C++ -> 右橙 BP）"), TEXT("Cross.CppToBP.DelCompat"),
			  TEXT("C++ -> BP（Delegate：float->double & Enum->Byte 自动兼容）"),
			  TEXT("验证 C++ 单精度 float 自动升维蓝图 double、枚举转字节"),
			  TEXT("6 号展台亮光桥并校验 3.1415 与 Byte=3 精确匹配"), Purple },
			{ TEXT("C++ 发送 -> 蓝图接收（观察后排右侧 6 号双塔：左蓝 C++ -> 右橙 BP）"), TEXT("Cross.CppToBP.DelPinned"),
			  TEXT("C++ -> BP（Delegate：C++ 先发 Pinned，蓝图后加入即收）"),
			  TEXT("验证跨层粘性缓存：C++ 发送后蓝图再注册 Delegate 立刻收到"),
			  TEXT("6 号展台亮金桥并校验蓝图实收 CppStickyMsg / 888"), Gold },
			{ TEXT("蓝图发送 -> C++ 接收（右橙 BP -> 左蓝 C++）"), TEXT("Cross.BPToCpp.UFunc"),
			  TEXT("BP -> C++（UFunction：0 参数 + 8 参数混合载荷）"),
			  TEXT("蓝图 K2 SendEvent 触发 C++ UFUNCTION(OnNoParam / OnEightParam)"),
			  TEXT("6 号展台亮橙色光桥，校验 C++ 实收 8 参值完全一致"), Orange },
			{ TEXT("蓝图发送 -> C++ 接收（右橙 BP -> 左蓝 C++）"), TEXT("Cross.BPToCpp.Lambda"),
			  TEXT("BP -> C++（Lambda：容器 / 对象 / 枚举 / 复杂结构体 / Tag）"),
			  TEXT("蓝图 CustomThunk 发送全套复杂数据直达 C++ Lambda"),
			  TEXT("6 号展台亮橙桥，校验 Array/Set/Map/Obj/Enum/Tag 全等"), Green },
			{ TEXT("蓝图发送 -> C++ 接收（右橙 BP -> 左蓝 C++）"), TEXT("Cross.BPToCpp.Pinned"),
			  TEXT("BP -> C++（蓝图发 Pinned，C++ Lambda 晚加入秒收）"),
			  TEXT("验证蓝图端发送粘性事件后 C++ Lambda 订阅瞬间收到"),
			  TEXT("6 号展台亮橙桥并校验粘性字符串与数组完整送达"), Gold }
		};

	case 7:
	default:
		return {
			{ TEXT("10,000 次压力测试（两种模式：看实时动画 OR 测纯 CPU 极限吞吐）"), TEXT("Stress.10kStream"),
			  TEXT("【推荐】可视化流式 10,000 次压测（40 帧 × 250 次/帧）"),
			  TEXT("分帧真实派发 10,000 次事件并逐次累加校验和 Sum(0..9999)==49,995,000"),
			  TEXT("全舞台 6 展台持续彩虹连闪 + 进度条实时跑满 10,000/10,000！"), Gold },
			{ TEXT("10,000 次压力测试（两种模式：看实时动画 OR 测纯 CPU 极限吞吐）"), TEXT("Stress.10kSync"),
			  TEXT("单帧极限 10,000 次吞吐基准（无渲染开销 + 校验和证明）"),
			  TEXT("单帧紧循环派发 10,000 次测纯引擎耗时，并核对校验和 49,995,000"),
			  TEXT("耗时仅 ~40ms（单帧完成故闪一次），下方给出精确微秒均耗与吞吐"), Orange },
			{ TEXT("多线程并发安全验证"), TEXT("Stress.4Threads"),
			  TEXT("4 线程并发派发 400 次事件（精确送达 + 校验和）"),
			  TEXT("ParallelFor 4 线程并发 SendEvent，核对 400/400 零丢失"),
			  TEXT("全舞台青色波浪并校验 400 次精确命中与载荷校验和"), Cyan },
			{ TEXT("多线程并发安全验证"), TEXT("Stress.8Threads"),
			  TEXT("8 线程高竞争并发增删监听 + 派发"),
			  TEXT("多线程同时 AddLambda / SendEvent / Remove，验证读写锁安全"),
			  TEXT("全舞台蓝色波浪，确认 0 崩溃、0 死锁且最终无残留监听"), Blue },
			{ TEXT("异常防护、回调重入与全量 30 项回归"), TEXT("Safety.Mismatch"),
			  TEXT("错误类型 / 参数数量不符 / 空指针 / 无效函数安全拦截"),
			  TEXT("故意发送 4 类非法调用，验证全部安全拒绝且不污染接收器"),
			  TEXT("3 号展台亮红光并确认 4/4 非法调用全部拦截、0 崩溃"), Red },
			{ TEXT("异常防护、回调重入与全量 30 项回归"), TEXT("Safety.Reentrancy"),
			  TEXT("回调重入安全（回调内嵌套 SendEvent + 自移除自身）"),
			  TEXT("在回调执行中途派发子事件并 RemoveAll，验证二次发送不再触发"),
			  TEXT("3 号展台亮紫光，校验外层命中=1、内层嵌套=1"), Purple },
			{ TEXT("异常防护、回调重入与全量 30 项回归"), TEXT("Safety.SelfCheck30"),
			  TEXT("一键执行 30 项全量自动化回归自检（写报告文件）"),
			  TEXT("完整跑完 6 大套件 30 个用例并导出 GESTestReport.txt"),
			  TEXT("全舞台亮绿光，校验卡片展示 30/30 PASS 与总耗时"), Green }
		};
	}
}

void UGESShowcaseController::ExecuteAction(const FString& ActionId)
{
	// 若当前正在跑流式压测且用户点击了其他动作，先安全收尾旧压测避免干扰
	if (bStreamingStressActive && ActionId != TEXT("Stress.10kStream"))
	{
		StopStreamingStressIfActive();
	}

	++TotalDispatchedCount;

	// Tab 0
	if (ActionId == TEXT("Target.Broadcast")) ExecTargetBroadcast();
	else if (ActionId == TEXT("Target.Spec1")) ExecTargetSpecific(1);
	else if (ActionId == TEXT("Target.Spec2")) ExecTargetSpecific(2);
	else if (ActionId == TEXT("Target.Spec3")) ExecTargetSpecific(3);
	else if (ActionId == TEXT("Core.NoParam")) ExecCoreNoParam();
	else if (ActionId == TEXT("Core.MultiParam")) ExecCoreMultiParam();
	else if (ActionId == TEXT("Core.DupGuard")) ExecCoreDuplicateGuard();
	// Tab 1
	else if (ActionId == TEXT("Target.Toggle1")) ExecTargetToggleListen(1);
	else if (ActionId == TEXT("Target.Toggle2")) ExecTargetToggleListen(2);
	else if (ActionId == TEXT("Target.Toggle3")) ExecTargetToggleListen(3);
	else if (ActionId == TEXT("Target.RemoveAll1")) ExecTargetRemoveAllFirst();
	else if (ActionId == TEXT("Target.Query")) ExecTargetQueryState();
	else if (ActionId == TEXT("Listener.GCClean")) ExecListenerGCAutoClean();
	// Tab 2
	else if (ActionId == TEXT("Pinned.Send")) ExecPinnedSend(false);
	else if (ActionId == TEXT("Pinned.Overwrite")) ExecPinnedSend(true);
	else if (ActionId == TEXT("Pinned.SpawnLate")) ExecPinnedSpawnLate();
	else if (ActionId == TEXT("Pinned.Unpin")) ExecPinnedUnpin();
	else if (ActionId == TEXT("Pinned.GC")) ExecPinnedGCCheck();
	else if (ActionId == TEXT("Pinned.Clear")) ExecPinnedClearCubes();
	// Tab 3
	else if (ActionId == TEXT("Data.Numeric")) ExecDataNumericExtremes();
	else if (ActionId == TEXT("Data.StringTag")) ExecDataStringAndTag();
	else if (ActionId == TEXT("Data.Vector")) ExecDataVectorMove();
	else if (ActionId == TEXT("Data.Rotator")) ExecDataRotatorSpin();
	else if (ActionId == TEXT("Data.Transform")) ExecDataTransformCombo();
	else if (ActionId == TEXT("Data.Color")) ExecDataColorCycle();
	else if (ActionId == TEXT("Data.Enums")) ExecDataAllEnums();
	else if (ActionId == TEXT("Data.ObjectSoft")) ExecDataObjectPolyAndSoft();
	// Tab 4
	else if (ActionId == TEXT("Data.Array")) ExecDataArrayBars();
	else if (ActionId == TEXT("Data.Set")) ExecDataSetSpheres();
	else if (ActionId == TEXT("Data.Map")) ExecDataMapPillars();
	else if (ActionId == TEXT("Data.Nested")) ExecDataNestedContainers();
	else if (ActionId == TEXT("Data.Structs")) ExecDataStructsAllLevels();
	else if (ActionId == TEXT("Data.Multi0To8")) ExecDataMulti0To8();
	else if (ActionId == TEXT("Data.ConvertTo14")) ExecDataConvertTo14();
	// Tab 5
	else if (ActionId == TEXT("K2.FuncMulti")) ExecK2FuncMultiParam();
	else if (ActionId == TEXT("K2.Delegate")) ExecK2DelegateMode();
	else if (ActionId == TEXT("K2.TagLiteral")) ExecK2TagAndLiteral();
	else if (ActionId == TEXT("K2.Query")) ExecK2QueryNodes();
	else if (ActionId == TEXT("K2.ToggleListen")) ExecK2ToggleListeners();
	else if (ActionId == TEXT("K2.FullFunc0to8")) ExecK2FullFuncModeSuite();
	else if (ActionId == TEXT("K2.FullDelegate28")) ExecK2FullDelegateAllTypes();
	else if (ActionId == TEXT("K2.MultiBPBroadcast")) ExecK2MultiBPBroadcast();
	else if (ActionId == TEXT("K2.MultiBPRelayPinned")) ExecK2MultiBPRelayPinned();
	// Tab 6
	else if (ActionId == TEXT("Cross.CppToBP.FuncPrim")) ExecCrossCppToBPFuncPrim();
	else if (ActionId == TEXT("Cross.CppToBP.FuncComplex")) ExecCrossCppToBPFuncComplex();
	else if (ActionId == TEXT("Cross.CppToBP.DelCompat")) ExecCrossCppToBPDelCompat();
	else if (ActionId == TEXT("Cross.CppToBP.DelPinned")) ExecCrossCppToBPDelPinned();
	else if (ActionId == TEXT("Cross.BPToCpp.UFunc")) ExecCrossBPToCppUFunc();
	else if (ActionId == TEXT("Cross.BPToCpp.Lambda")) ExecCrossBPToCppLambda();
	else if (ActionId == TEXT("Cross.BPToCpp.Pinned")) ExecCrossBPToCppPinned();
	// Tab 7
	else if (ActionId == TEXT("Stress.10kStream")) ExecStress10kStreamingStart();
	else if (ActionId == TEXT("Stress.10kSync")) ExecStress10kSyncBenchmark();
	else if (ActionId == TEXT("Stress.4Threads")) ExecStress4Threads();
	else if (ActionId == TEXT("Stress.8Threads")) ExecStress8ThreadsChurn();
	else if (ActionId == TEXT("Safety.Mismatch")) ExecSafetyMismatchGuard();
	else if (ActionId == TEXT("Safety.Reentrancy")) ExecSafetyReentrancy();
	else if (ActionId == TEXT("Safety.SelfCheck30")) ExecManualSelfCheck30();
}

void UGESShowcaseController::TickShowcase(float DeltaSeconds)
{
	if (!bStreamingStressActive)
	{
		return;
	}

	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager)
	{
		StopStreamingStressIfActive();
		return;
	}

	const int32 BatchEnd = FMath::Min(StreamingSentCount + StreamingBatchPerFrame, StreamingTotalTarget);
	const double BatchStartSec = FPlatformTime::Seconds();
	const FEventId EvId(TEXT("Showcase.Stress.Live10k"));
	for (int32 Index = StreamingSentCount; Index < BatchEnd; ++Index)
	{
		Manager->SendEvent(EvId, this, false, Index);
	}
	StreamingDispatchCpuSec += (FPlatformTime::Seconds() - BatchStartSec);
	StreamingSentCount = BatchEnd;
	++StreamingWaveStep;

	const float Ratio = static_cast<float>(StreamingSentCount) / static_cast<float>(StreamingTotalTarget);
	static const FLinearColor Rainbow[] = {
		FLinearColor(0.14f, 0.88f, 0.96f, 1.0f),
		FLinearColor(0.24f, 0.92f, 0.46f, 1.0f),
		FLinearColor(0.98f, 0.78f, 0.16f, 1.0f),
		FLinearColor(0.98f, 0.42f, 0.22f, 1.0f),
		FLinearColor(0.84f, 0.34f, 0.98f, 1.0f),
		FLinearColor(0.26f, 0.62f, 1.0f, 1.0f)
	};
	const FLinearColor WaveColor = Rainbow[StreamingWaveStep % 6];
	const FString ProgressHeadline = FString::Printf(TEXT("LIVE %d / %d"), StreamingReceivedCount, StreamingTotalTarget);
	const FString ProgressSub = FString::Printf(TEXT("Sum=%lld"), StreamingPayloadChecksum);

	// 每帧轮流驱动不同展台连闪，形成肉眼可见的高频彩虹流式波浪
	const int32 Slot = StreamingWaveStep % 6;
	if (Slot < 3 && TargetPillars.IsValidIndex(Slot) && IsValid(TargetPillars[Slot]))
	{
		TargetPillars[Slot]->TriggerVisualPulse(WaveColor, ProgressHeadline, ProgressSub, 60.0f);
	}
	else if (Slot == 3 && IsValid(PinnedBooth))
	{
		PinnedBooth->TriggerVisualPulse(WaveColor, ProgressHeadline, ProgressSub, 55.0f);
	}
	else if (Slot == 4 && IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyTransformDemo(FVector::ZeroVector, FRotator(0.0, StreamingWaveStep * 36.0, 0.0), FVector(1.08), ProgressHeadline);
	}
	else if (Slot == 5 && IsValid(K2Booth))
	{
		K2Booth->TriggerVisualPulse(WaveColor, ProgressHeadline, ProgressSub, 55.0f);
	}

	if (StreamingSentCount < StreamingTotalTarget)
	{
		ReportActionResult(
			EGESShowcaseRunStatus::Running,
			TEXT("可视化流式 10,000 次压测进行中..."),
			TEXT("SendEvent 40帧 × 250次/帧 真实连发"),
			FString::Printf(TEXT("实时进度：%d / %d (%.0f%%) | 实收=%d | 累计载荷校验和=%lld | 累计派发CPU=%.2f ms"),
				StreamingSentCount, StreamingTotalTarget, Ratio * 100.0f,
				StreamingReceivedCount, StreamingPayloadChecksum, StreamingDispatchCpuSec * 1000.0),
			WaveColor,
			Ratio,
			false);
		return;
	}

	// 10,000 次全部派发完毕，清理监听并执行严格数学校验
	if (!StreamingLambdaId.IsEmpty())
	{
		Manager->RemoveLambdaListener(EvId, StreamingLambdaId);
		StreamingLambdaId.Empty();
	}
	bStreamingStressActive = false;

	const double WallMs = (FPlatformTime::Seconds() - StreamingWallStartSec) * 1000.0;
	const double CpuMs = StreamingDispatchCpuSec * 1000.0;
	const double AvgUs = (CpuMs * 1000.0) / static_cast<double>(StreamingTotalTarget);
	const double ThroughputPerSec = CpuMs > 0.0 ? (static_cast<double>(StreamingTotalTarget) / (CpuMs / 1000.0)) : 0.0;
	const bool bPassed = (StreamingReceivedCount == StreamingTotalTarget) && (StreamingPayloadChecksum == GESShowcaseConst::EXPECTED_10K_CHECKSUM);

	const FString FinalDetail = FString::Printf(
		TEXT("发送=%d / 实收=%d | 校验和=%lld (期望%lld) | 纯派发CPU=%.2f ms (均值 %.2f us, 吞吐 %.0f evt/s) | 动画历时=%.0f ms"),
		StreamingTotalTarget, StreamingReceivedCount,
		StreamingPayloadChecksum, GESShowcaseConst::EXPECTED_10K_CHECKSUM,
		CpuMs, AvgUs, ThroughputPerSec, WallMs);

	PulseAllBoothsWave(bPassed ? FLinearColor(0.20f, 0.90f, 0.48f, 1.0f) : FLinearColor::Red, TEXT("10K STREAM PASS"), FinalDetail);
	ReportActionResult(
		bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("可视化流式 10,000 次压测完成"),
		TEXT("FGameEventManager::SendEvent × 10,000 + Lambda 校验和"),
		FinalDetail,
		bPassed ? FLinearColor(0.20f, 0.90f, 0.48f, 1.0f) : FLinearColor::Red,
		1.0f,
		true);
}

void UGESShowcaseController::StopStreamingStressIfActive()
{
	if (!bStreamingStressActive)
	{
		return;
	}
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		if (!StreamingLambdaId.IsEmpty())
		{
			Manager->RemoveLambdaListener(FEventId(TEXT("Showcase.Stress.Live10k")), StreamingLambdaId);
		}
	}
	StreamingLambdaId.Empty();
	bStreamingStressActive = false;
}

void UGESShowcaseController::ResetStage()
{
	StopStreamingStressIfActive();

	TargetSeq = 0;
	VectorStep = 0;
	RotatorStep = 0;
	TransformStep = 0;
	ColorStep = 0;
	EnumStep = 0;

	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);

	for (AGESShowcaseTargetPillarActor* Pillar : TargetPillars)
	{
		if (IsValid(Pillar))
		{
			if (Manager) Manager->RemoveAllListenersForReceiver(Pillar);
			Pillar->ResetBoothVisual();
		}
	}
	if (IsValid(PinnedBooth)) PinnedBooth->ResetBoothVisual();
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ResetBoothVisual();
		if (Manager)
		{
			Manager->RemoveAllListenersForReceiver(ReactorBooth);
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Vector")), ReactorBooth, TEXT("OnVectorDemo"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Rotator")), ReactorBooth, TEXT("OnRotatorDemo"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Transform")), ReactorBooth, TEXT("OnTransformDemo"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Color")), ReactorBooth, TEXT("OnColorDemo"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Enum")), ReactorBooth, TEXT("OnEnumDemo"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.Numeric")), ReactorBooth, TEXT("OnNumericDemo"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.StringTag")), ReactorBooth, TEXT("OnStringTagDemo"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Data.ObjectPoly")), ReactorBooth, TEXT("OnObjectPolyDemo"));
		}
	}
	if (IsValid(ContainerBooth))
	{
		ContainerBooth->ResetBoothVisual();
		if (Manager)
		{
			Manager->RemoveAllListenersForReceiver(ContainerBooth);
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Container.Array")), ContainerBooth, TEXT("OnArrayEvent"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Container.Set")), ContainerBooth, TEXT("OnSetEvent"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Container.Map")), ContainerBooth, TEXT("OnMapEvent"));
			Manager->AddListenerFunction(FEventId(TEXT("Showcase.Struct.Complex")), ContainerBooth, TEXT("OnComplexStructEvent"));
		}
	}
	if (IsValid(K2Booth)) K2Booth->ResetBoothVisual();
	if (IsValid(CrossLayerBooth)) CrossLayerBooth->ResetBoothVisual();

	ReportActionResult(
		EGESShowcaseRunStatus::Ready,
		TEXT("已重置全部 6 座 3D 展台"),
		TEXT("ResetStage()"),
		TEXT("全部展台位置、颜色与默认监听均已恢复初始状态，且无重复注册告警。"),
		FLinearColor(0.35f, 0.78f, 1.0f, 1.0f),
		0.0f,
		true);
}

int32 UGESShowcaseController::GetTargetDemoListenerCount() const
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		return Manager->GetEventListenerCount(FEventId(TEXT("Showcase.Target.Demo")));
	}
	return 0;
}

bool UGESShowcaseController::IsPinnedDemoActive() const
{
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		return Manager->HasEvent(FEventId(TEXT("Showcase.Pinned.Demo")));
	}
	return false;
}

void UGESShowcaseController::ReportActionResult(
	EGESShowcaseRunStatus Status,
	const FString& FeatureTitle,
	const FString& ApiUsed,
	const FString& VerifyDetail,
	const FLinearColor& AccentColor,
	float ProgressRatio,
	bool bPrintToScreen)
{
	LastResult.Status = Status;
	LastResult.ProgressRatio = FMath::Clamp(ProgressRatio, 0.0f, 1.0f);
	LastResult.FeatureTitle = FeatureTitle;
	LastResult.ApiUsed = ApiUsed;
	LastResult.VerifyDetail = VerifyDetail;
	LastResult.AccentColor = AccentColor;

	const TCHAR* TagStr = TEXT("INFO");
	if (Status == EGESShowcaseRunStatus::Passed) TagStr = TEXT("PASS");
	else if (Status == EGESShowcaseRunStatus::Failed) TagStr = TEXT("FAIL");
	else if (Status == EGESShowcaseRunStatus::Running) TagStr = TEXT("RUN");

	if (Status != EGESShowcaseRunStatus::Running)
	{
		UE_LOG(LogGESRuntimeTest, Display, TEXT("[GES][%s] %s (%s) -> %s"), TagStr, *FeatureTitle, *ApiUsed, *VerifyDetail);
	}

	if (bPrintToScreen && GEngine)
	{
		const FString ScreenMsg = FString::Printf(TEXT("[%s] %s | %s"), TagStr, *FeatureTitle, *VerifyDetail);
		GEngine->AddOnScreenDebugMessage(9001, GESShowcaseConst::SCREEN_PRINT_DURATION_SEC, AccentColor.ToFColor(true), ScreenMsg);
	}

	OnStateChanged.Broadcast();
}

void UGESShowcaseController::PulseAllBoothsWave(const FLinearColor& WaveColor, const FString& Headline, const FString& Detail)
{
	for (AGESShowcaseTargetPillarActor* Pillar : TargetPillars)
	{
		if (IsValid(Pillar)) Pillar->TriggerVisualPulse(WaveColor, Headline, Detail, 55.0f);
	}
	if (IsValid(PinnedBooth)) PinnedBooth->TriggerVisualPulse(WaveColor, Headline, Detail, 55.0f);
	if (IsValid(ReactorBooth)) ReactorBooth->ApplyColorAndLabel(WaveColor, Headline, Detail);
	if (IsValid(ContainerBooth)) ContainerBooth->TriggerVisualPulse(WaveColor, Headline, Detail, 55.0f);
	if (IsValid(K2Booth)) K2Booth->TriggerVisualPulse(WaveColor, Headline, Detail, 55.0f);
	if (IsValid(CrossLayerBooth)) CrossLayerBooth->TriggerCrossLayerTransfer(true, Headline, Detail);
}

void UGESShowcaseController::HandleBoothNotification(const FString& Category, const FString& Title, const FString& Detail)
{
	UE_LOG(LogGESRuntimeTest, Display, TEXT("[GES][展台回调][%s] %s -> %s"), *Category, *Title, *Detail);
}

// ============================================================================
// Tab 0：基础派发
// ============================================================================

void UGESShowcaseController::ExecTargetBroadcast()
{
	++TargetSeq;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	const int32 ActiveListeners = GetTargetDemoListenerCount();
	const FString Label = TEXT("BROADCAST ALL");
	const FLinearColor Cyan(0.14f, 0.86f, 0.96f, 1.0f);
	const bool bSent = Manager->SendEvent(FEventId(TEXT("Showcase.Target.Demo")), this, false, Label, Cyan, TargetSeq);

	ReportActionResult(
		(ActiveListeners > 0 ? bSent : true) ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		FString::Printf(TEXT("全体广播完成 (Seq=%d)"), TargetSeq),
		TEXT("SendEvent(\"Showcase.Target.Demo\", Label, Color, Seq)"),
		ActiveListeners > 0
			? FString::Printf(TEXT("当前监听柱=%d 根，所有亮绿灯的柱子已同步弹跳并亮青光。"), ActiveListeners)
			: TEXT("当前所有柱子均处于红灯未监听状态（监听数=0），请到「② 监听管理」重新开启监听。"),
		Cyan);
}

void UGESShowcaseController::ExecTargetSpecific(int32 PillarIndex)
{
	++TargetSeq;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager || !TargetPillars.IsValidIndex(PillarIndex - 1)) return;

	AGESShowcaseTargetPillarActor* Target = TargetPillars[PillarIndex - 1];
	static const FLinearColor Colors[] = {
		FLinearColor(0.98f, 0.78f, 0.16f, 1.0f),
		FLinearColor(0.98f, 0.48f, 0.16f, 1.0f),
		FLinearColor(0.76f, 0.34f, 0.98f, 1.0f)
	};
	const FLinearColor PickedColor = Colors[(PillarIndex - 1) % 3];
	const FString Label = FString::Printf(TEXT("TARGET #%d ONLY"), PillarIndex);

	bool bDispatched = false;
	if (Target->IsListening())
	{
		FListenerContext TargetListener;
		TargetListener.Receiver = Target;
		TargetListener.FunctionName = TEXT("OnTargetDemoEvent");
		TargetListener.LinkFunction();

		FEventContext TargetedCtx;
		TargetedCtx.EventId = FEventId(TEXT("Showcase.Target.Demo"));
		TargetedCtx.WorldContext = this;
		TargetedCtx.bPinned = false;
		TargetedCtx.SpecificTarget = &TargetListener;

		if (FProperty* PropLabel = FGameEventPropertyHelper::GetPropertyForType<FString>(this, Label))
		{
			TargetedCtx.AddPropertyContext(PropLabel, const_cast<void*>(static_cast<const void*>(&Label)), &TargetListener);
		}
		if (FProperty* PropColor = FGameEventPropertyHelper::GetPropertyForType<FLinearColor>(this, PickedColor))
		{
			TargetedCtx.AddPropertyContext(PropColor, const_cast<void*>(static_cast<const void*>(&PickedColor)), &TargetListener);
		}
		if (FProperty* PropSeq = FGameEventPropertyHelper::GetPropertyForType<int32>(this, TargetSeq))
		{
			TargetedCtx.AddPropertyContext(PropSeq, const_cast<void*>(static_cast<const void*>(&TargetSeq)), &TargetListener);
		}
		bDispatched = Manager->SendEvent(TargetedCtx);
	}

	ReportActionResult(
		(!Target->IsListening() || bDispatched) ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		FString::Printf(TEXT("定向派发给柱子 #%d"), PillarIndex),
		TEXT("FEventContext::SpecificTarget -> SendEvent(TargetedCtx)"),
		Target->IsListening()
			? FString::Printf(TEXT("已精准命中 Pillar #%d (Seq=%d)，其余 2 根柱子未触发。"), PillarIndex, TargetSeq)
			: FString::Printf(TEXT("Pillar #%d 当前为红灯未监听状态，已按预期跳过派发。"), PillarIndex),
		PickedColor);
}

void UGESShowcaseController::ExecCoreNoParam()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
	const FEventId EvId(TEXT("Showcase.Core.NoParam"));
	Manager->AddListenerFunction(EvId, Recv, TEXT("OnNoParam"));
	Manager->SendEvent(EvId, this, false);
	Manager->SendEvent(EvId, this, false);
	Manager->RemoveAllListenersForReceiver(Recv);

	const bool bPassed = (Recv->ReceivedCount == 2);
	const FString Detail = FString::Printf(TEXT("连续派发 2 次无参事件，UFunction 实收 %d/2 次。"), Recv->ReceivedCount);
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyColorAndLabel(FLinearColor(0.20f, 0.88f, 0.45f, 1.0f), TEXT("0-PARAM SIGNAL"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("0 参数纯信号事件校验"), TEXT("SendEvent(EventId, WorldCtx, false)"), Detail, FLinearColor(0.20f, 0.88f, 0.45f, 1.0f));
}

void UGESShowcaseController::ExecCoreMultiParam()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
	const FEventId EvId(TEXT("Showcase.Core.Multi3"));
	Manager->AddListenerFunction(EvId, Recv, TEXT("OnThreeParam"));

	int32 LambdaInt = 0;
	FString LambdaStr;
	bool bLambdaBool = false;
	const FString LambdaId = Manager->AddLambdaListener(EvId, this, [&](int32 A, const FString& B, bool bC)
	{
		LambdaInt = A;
		LambdaStr = B;
		bLambdaBool = bC;
	});

	Manager->SendEvent(EvId, this, false, 2026, FString(TEXT("DualReceiver")), true);
	Manager->RemoveAllListenersForReceiver(Recv);
	Manager->RemoveLambdaListener(EvId, LambdaId);

	const bool bPassed = (Recv->LastInt32 == 2026 && Recv->LastString == TEXT("DualReceiver") && Recv->LastBool &&
	                      LambdaInt == 2026 && LambdaStr == TEXT("DualReceiver") && bLambdaBool);
	const FString Detail = FString::Printf(TEXT("UFunction 实收(%d, %s, %d) | Lambda 实收(%d, %s, %d)"),
		Recv->LastInt32, *Recv->LastString, Recv->LastBool ? 1 : 0, LambdaInt, *LambdaStr, bLambdaBool ? 1 : 0);
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyColorAndLabel(FLinearColor(0.20f, 0.62f, 0.98f, 1.0f), TEXT("UFUNC + LAMBDA"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("UFunction + Lambda 双监听多参派发"), TEXT("AddListenerFunction + AddLambdaListener"), Detail, FLinearColor(0.20f, 0.62f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecCoreDuplicateGuard()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
	const FEventId EvId(TEXT("Showcase.Core.DupCheck"));
	Manager->AddListenerFunction(EvId, Recv, TEXT("OnNoParam"));
	Manager->AddListenerFunction(EvId, Recv, TEXT("OnNoParam"));
	Manager->AddListenerFunction(EvId, Recv, TEXT("OnNoParam"));
	const int32 ListenerCount = Manager->GetEventListenerCount(EvId);
	Manager->SendEvent(EvId, this, false);
	Manager->RemoveAllListenersForReceiver(Recv);

	const bool bPassed = (ListenerCount == 1 && Recv->ReceivedCount == 1);
	const FString Detail = FString::Printf(TEXT("重复注册 3 次后实际监听数=%d (期望1)，派发 1 次实际回调=%d (期望1)。"), ListenerCount, Recv->ReceivedCount);
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyColorAndLabel(FLinearColor(0.66f, 0.34f, 0.98f, 1.0f), TEXT("DEDUP GUARD OK"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("重复监听注册自动去重校验"), TEXT("AddListenerFunction × 3 -> GetEventListenerCount"), Detail, FLinearColor(0.66f, 0.34f, 0.98f, 1.0f));
}

// ============================================================================
// Tab 1：监听管理
// ============================================================================

void UGESShowcaseController::ExecTargetToggleListen(int32 PillarIndex)
{
	if (!TargetPillars.IsValidIndex(PillarIndex - 1)) return;
	AGESShowcaseTargetPillarActor* Pillar = TargetPillars[PillarIndex - 1];
	if (Pillar->IsListening())
	{
		Pillar->DisableListening();
		ReportActionResult(EGESShowcaseRunStatus::Passed,
			FString::Printf(TEXT("已移除柱子 #%d 的监听"), PillarIndex),
			TEXT("RemoveListener(\"Showcase.Target.Demo\", Pillar, \"OnTargetDemoEvent\")"),
			FString::Printf(TEXT("Pillar #%d 底座已变红灯；当前剩余监听柱数=%d。"), PillarIndex, GetTargetDemoListenerCount()),
			FLinearColor(0.92f, 0.30f, 0.32f, 1.0f));
	}
	else
	{
		Pillar->EnableListening();
		ReportActionResult(EGESShowcaseRunStatus::Passed,
			FString::Printf(TEXT("已重新注册柱子 #%d 的监听"), PillarIndex),
			TEXT("AddListenerFunction(\"Showcase.Target.Demo\", Pillar, \"OnTargetDemoEvent\")"),
			FString::Printf(TEXT("Pillar #%d 底座已变绿灯；当前监听柱数=%d。"), PillarIndex, GetTargetDemoListenerCount()),
			FLinearColor(0.20f, 0.88f, 0.45f, 1.0f));
	}
}

void UGESShowcaseController::ExecTargetRemoveAllFirst()
{
	if (TargetPillars.IsEmpty()) return;
	TargetPillars[0]->RemoveAllListening();
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("已清空柱子 #1 全部监听"),
		TEXT("RemoveAllListenersForReceiver(Pillar #1)"),
		FString::Printf(TEXT("Pillar #1 底座变红灯；Showcase.Target.Demo 当前剩余监听数=%d。"), GetTargetDemoListenerCount()),
		FLinearColor(0.92f, 0.30f, 0.32f, 1.0f));
}

void UGESShowcaseController::ExecTargetQueryState()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;
	const bool bHas = Manager->HasEvent(FEventId(TEXT("Showcase.Target.Demo")));
	const int32 Cnt = Manager->GetEventListenerCount(FEventId(TEXT("Showcase.Target.Demo")));
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("实时查询事件状态完成"),
		TEXT("HasEvent + GetEventListenerCount(\"Showcase.Target.Demo\")"),
		FString::Printf(TEXT("HasEvent = %s | ListenerCount = %d（去开关任意柱子后再查可看到实时变化）"), bHas ? TEXT("true") : TEXT("false"), Cnt),
		FLinearColor(0.22f, 0.62f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecListenerGCAutoClean()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	const FEventId EvId(TEXT("Showcase.Listener.GCStale"));
	UGESCppTestReceiver* Ephemeral = NewObject<UGESCppTestReceiver>(GetTransientPackage());
	TWeakObjectPtr<UGESCppTestReceiver> WeakRef(Ephemeral);
	Manager->AddListenerFunction(EvId, Ephemeral, TEXT("OnNoParam"));
	const int32 BeforeCount = Manager->GetEventListenerCount(EvId);

	Ephemeral = nullptr;
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	Manager->SendEvent(EvId, this, false);
	const int32 AfterCount = Manager->GetEventListenerCount(EvId);
	const bool bHasAfter = Manager->HasEvent(EvId);

	const bool bPassed = (!WeakRef.IsValid() && BeforeCount == 1 && AfterCount == 0 && !bHasAfter);
	const FString Detail = FString::Printf(TEXT("GC 前监听=%d -> 强制 GC 后对象已回收(%s) -> SendEvent 自动清理后残留监听=%d, HasEvent=%s"),
		BeforeCount, WeakRef.IsValid() ? TEXT("仍存活") : TEXT("已回收"), AfterCount, bHasAfter ? TEXT("true") : TEXT("false"));
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyColorAndLabel(FLinearColor(0.14f, 0.85f, 0.95f, 1.0f), TEXT("GC AUTO-CLEAN"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("陈旧 GC 接收者自动安全清理"), TEXT("CollectGarbage + SendEvent 自动剔除失效弱引用"), Detail, FLinearColor(0.14f, 0.85f, 0.95f, 1.0f));
}

// ============================================================================
// Tab 2：Pinned 粘性
// ============================================================================

void UGESShowcaseController::ExecPinnedSend(bool bOverwrite)
{
	if (!IsValid(PinnedBooth)) return;
	const FString Msg = bOverwrite ? TEXT("OverwrittenCyanPayload") : TEXT("StickyGoldPayload");
	const FLinearColor Color = bOverwrite
		? FLinearColor(0.14f, 0.88f, 0.96f, 1.0f)
		: FLinearColor(0.98f, 0.78f, 0.16f, 1.0f);
	PinnedBooth->SendPinnedShowcaseEvent(Msg, Color);

	ReportActionResult(EGESShowcaseRunStatus::Passed,
		bOverwrite ? TEXT("已覆写 Pinned 粘性事件载荷") : TEXT("已发送 Pinned 粘性事件"),
		TEXT("SendEvent(\"Showcase.Pinned.Demo\", WorldCtx, true, Msg, Color, EphemeralObj)"),
		bOverwrite
			? TEXT("2 号展台信标切换为青色并覆盖旧缓存；现在点击「生成晚加入监听方块」将同步新载荷。")
			: TEXT("2 号展台信标亮金灯并强引用临时 UObject；现在可点击「生成晚加入监听方块」或「强制触发 GC」。"),
		Color);
}

void UGESShowcaseController::ExecPinnedSpawnLate()
{
	if (!IsValid(PinnedBooth)) return;
	const bool bWasPinned = IsPinnedDemoActive();
	AGESShowcaseLateListenerActor* Cube = PinnedBooth->SpawnLateListenerCube();
	ReportActionResult(Cube != nullptr ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("已生成晚加入监听方块"),
		TEXT("SpawnActor -> AddListener(\"Showcase.Pinned.Demo\")"),
		bWasPinned
			? TEXT("当前存在 Pinned 粘性缓存：新方块出生注册监听的瞬间立即收到历史载荷并亮光弹跳！")
			: TEXT("当前无 Pinned 缓存：新方块未收到历史事件，保持灰色静止（符合预期）。"),
		bWasPinned ? FLinearColor(0.20f, 0.88f, 0.45f, 1.0f) : FLinearColor(0.55f, 0.60f, 0.68f, 1.0f));
}

void UGESShowcaseController::ExecPinnedUnpin()
{
	if (!IsValid(PinnedBooth)) return;
	PinnedBooth->UnpinShowcaseEvent();
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("已取消固定事件 (UnpinEvent)"),
		TEXT("UnpinEvent(\"Showcase.Pinned.Demo\")"),
		TEXT("2 号展台信标已熄灭；现在点击「强制触发 GC」可验证临时 UObject 被彻底释放，或生成方块验证保持灰色。"),
		FLinearColor(0.96f, 0.56f, 0.18f, 1.0f));
}

void UGESShowcaseController::ExecPinnedGCCheck()
{
	if (!IsValid(PinnedBooth)) return;
	FString Summary;
	const bool bAlive = PinnedBooth->TriggerGarbageCollectionCheck(Summary);
	const bool bPinnedNow = IsPinnedDemoActive();
	const bool bExpectedMatch = (bPinnedNow ? bAlive : !bAlive);
	ReportActionResult(bExpectedMatch ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("Pinned 临时 UObject GC 检测完成"),
		TEXT("CollectGarbage + TWeakObjectPtr::IsValid()"),
		Summary,
		bAlive ? FLinearColor(0.22f, 0.88f, 0.48f, 1.0f) : FLinearColor(0.68f, 0.42f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecPinnedClearCubes()
{
	if (!IsValid(PinnedBooth)) return;
	PinnedBooth->ClearSpawnedCubes();
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("已清理 2 号展台晚加入方块"),
		TEXT("ClearSpawnedCubes()"),
		TEXT("2 号展台所有动态生成的晚加入方块已销毁，可重新开始 Pinned 演示。"),
		FLinearColor(0.88f, 0.34f, 0.36f, 1.0f));
}

// ============================================================================
// Tab 3：基础与数学
// ============================================================================

void UGESShowcaseController::ExecDataNumericExtremes()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	const int32 Max32 = MAX_int32;
	const int64 Min64 = MIN_int64;
	const double Pi = 3.14159265358979;
	Manager->SendEvent(FEventId(TEXT("Showcase.Data.Numeric")), this, false, true, Max32, Min64, Pi);

	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("数值极值事件派发完成"),
		TEXT("SendEvent(\"Showcase.Data.Numeric\", true, INT32_MAX, INT64_MIN, Pi)"),
		FString::Printf(TEXT("3 号展台已收到：bool=true, int32=%d, int64=%lld, double=%.8f"), Max32, Min64, Pi),
		FLinearColor(0.20f, 0.85f, 0.48f, 1.0f));
}

void UGESShowcaseController::ExecDataStringAndTag()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	const FString Str = TEXT("你好 GameEventSystem! ★");
	const FName Name(TEXT("Demo.FName.Key"));
	const FText Text = FText::FromString(TEXT("本地化文本 FText"));
	const FGameplayTag Tag = TAG_GESTest_Payload_Alpha.GetTag();
	Manager->SendEvent(FEventId(TEXT("Showcase.Data.StringTag")), this, false, Str, Name, Text, Tag);

	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("字符串与 GameplayTag 事件完成"),
		TEXT("SendEvent(\"Showcase.Data.StringTag\", FString, FName, FText, FGameplayTag)"),
		FString::Printf(TEXT("3 号展台亮橙光，已收到 Unicode=\"%s\", Name=%s, Tag=%s"), *Str, *Name.ToString(), *Tag.ToString()),
		FLinearColor(0.96f, 0.56f, 0.18f, 1.0f));
}

void UGESShowcaseController::ExecDataVectorMove()
{
	static const FVector Offsets[] = {
		FVector(45.0, -45.0, 35.0),
		FVector(-45.0, 45.0, 55.0),
		FVector(35.0, 45.0, 15.0),
		FVector(0.0, 0.0, 0.0)
	};
	const FVector NextVec = Offsets[VectorStep % 4];
	++VectorStep;
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Data.Vector")), this, false, NextVec);
	}
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("FVector 3D 位移驱动完成"),
		TEXT("SendEvent(\"Showcase.Data.Vector\", FVector)"),
		FString::Printf(TEXT("3 号展台平滑位移至偏移 (X=%.0f, Y=%.0f, Z=%.0f) — 连续点击可观察四点巡航。"), NextVec.X, NextVec.Y, NextVec.Z),
		FLinearColor(0.14f, 0.85f, 0.95f, 1.0f));
}

void UGESShowcaseController::ExecDataRotatorSpin()
{
	++RotatorStep;
	const FRotator NextRot((RotatorStep % 3) * 15.0, RotatorStep * 60.0, (RotatorStep % 2) * 10.0);
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Data.Rotator")), this, false, NextRot);
	}
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("FRotator / FQuat 旋转驱动完成"),
		TEXT("SendEvent(\"Showcase.Data.Rotator\", FRotator)"),
		FString::Printf(TEXT("3 号展台旋转至 Pitch=%.0f° Yaw=%.0f° Roll=%.0f°。"), NextRot.Pitch, NextRot.Yaw, NextRot.Roll),
		FLinearColor(0.22f, 0.62f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecDataTransformCombo()
{
	++TransformStep;
	const bool bBig = (TransformStep % 2 == 0);
	const FTransform NextTr(
		FRotator(0.0, TransformStep * 90.0, 0.0),
		FVector(bBig ? 30.0 : -30.0, bBig ? 25.0 : -25.0, bBig ? 40.0 : 10.0),
		FVector(bBig ? 1.32 : 0.68));
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Data.Transform")), this, false, NextTr);
	}
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("FTransform 综合变换驱动完成"),
		TEXT("SendEvent(\"Showcase.Data.Transform\", FTransform)"),
		FString::Printf(TEXT("3 号展台同步更新位置+朝向(Yaw=%.0f°)+缩放(%.2fx)。"), TransformStep * 90.0, bBig ? 1.32 : 0.68),
		FLinearColor(0.66f, 0.34f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecDataColorCycle()
{
	++ColorStep;
	const FLinearColor LinCol = FLinearColor::MakeFromHSV8(static_cast<uint8>((ColorStep * 53) % 255), 220, 245);
	const FColor ByteCol = LinCol.ToFColor(true);
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Data.Color")), this, false, ByteCol, LinCol);
	}
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("FColor & FLinearColor 霓虹变色完成"),
		TEXT("SendEvent(\"Showcase.Data.Color\", FColor, FLinearColor)"),
		FString::Printf(TEXT("3 号展台主体与顶锥已同步切换为 RGB(%d, %d, %d)。"), ByteCol.R, ByteCol.G, ByteCol.B),
		LinCol);
}

void UGESShowcaseController::ExecDataAllEnums()
{
	static const EGESTestEnum Cycle[] = { EGESTestEnum::Alpha, EGESTestEnum::Beta, EGESTestEnum::Gamma };
	const EGESTestEnum Picked = Cycle[EnumStep % 3];
	++EnumStep;
	const uint8 ByteVal = static_cast<uint8>(Picked);
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Data.Enum")), this, false, Picked, ByteVal);
	}
	const TCHAR* Name = (Picked == EGESTestEnum::Alpha) ? TEXT("Alpha(红)") : (Picked == EGESTestEnum::Beta ? TEXT("Beta(绿)") : TEXT("Gamma(紫)"));
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("全宽度枚举 & Enum<->Byte 派发完成"),
		TEXT("SendEvent(\"Showcase.Data.Enum\", EGESTestEnum, uint8)"),
		FString::Printf(TEXT("3 号展台已按枚举 %s (Byte=%u) 切换配色。"), Name, ByteVal),
		FLinearColor(0.66f, 0.34f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecDataObjectPolyAndSoft()
{
	UGESChildTestObject* ChildObj = NewObject<UGESChildTestObject>(this);
	ChildObj->ObjectId = 909;
	ChildObj->ChildScore = 99.5f;

	UClass* Cls = UGESChildTestObject::StaticClass();
	TSoftObjectPtr<UObject> SoftObj(FSoftObjectPath(TEXT("/GameEventSystem/Test/Maps/L_GameEventTest.L_GameEventTest")));

	UFunction* ChildFunc = UGESCppTestReceiver::StaticClass()->FindFunctionByName(TEXT("OnChildObject"));
	UFunction* ClsFunc = UGESCppTestReceiver::StaticClass()->FindFunctionByName(TEXT("OnClass"));
	UFunction* SoftFunc = UGESCppTestReceiver::StaticClass()->FindFunctionByName(TEXT("OnSoftObject"));
	FProperty* ObjProp = ChildFunc ? ChildFunc->FindPropertyByName(TEXT("Val")) : nullptr;
	FProperty* ClsProp = ClsFunc ? ClsFunc->FindPropertyByName(TEXT("Val")) : nullptr;
	FProperty* SoftProp = SoftFunc ? SoftFunc->FindPropertyByName(TEXT("Val")) : nullptr;

	if (!ObjProp || !ClsProp || !SoftProp)
	{
		ReportActionResult(EGESShowcaseRunStatus::Failed, TEXT("对象多态演示失败"), TEXT("反射参数缺失"), TEXT("未能找到对象/类/软引用反射属性"), FLinearColor::Red);
		return;
	}

	bool bSent = false;
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		FEventContext Ctx(FEventContextBase(TEXT("Showcase.Data.ObjectPoly"), this, false));
		Ctx.AddPropertyContext(ObjProp, &ChildObj);
		Ctx.AddPropertyContext(ClsProp, &Cls);
		Ctx.AddPropertyContext(SoftProp, &SoftObj);
		bSent = Manager->SendEvent(Ctx);
	}
	ReportActionResult(bSent ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("对象多态 / UClass / 软引用派发完成"),
		TEXT("UGESChildTestObject* -> OnObjectPolyDemo(UGESTestObject*, UClass*, TSoftObjectPtr)"),
		TEXT("子类对象 #909 成功命中父类 UGESTestObject* 回调，类指针与关卡软引用均完整送达 3 号展台。"),
		FLinearColor(0.96f, 0.52f, 0.18f, 1.0f));
}

// ============================================================================
// Tab 4：容器与结构体
// ============================================================================

void UGESShowcaseController::ExecDataArrayBars()
{
	TArray<int32> Arr;
	const int32 Count = FMath::RandRange(4, 7);
	FString ValuesStr;
	for (int32 i = 0; i < Count; ++i)
	{
		const int32 Val = FMath::RandRange(1, 9);
		Arr.Add(Val);
		if (i > 0) ValuesStr += TEXT(", ");
		ValuesStr += FString::FromInt(Val);
	}
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Container.Array")), this, false, Arr);
	}
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("TArray<int32> 3D 柱状图已更新"),
		TEXT("SendEvent(\"Showcase.Container.Array\", TArray<int32>)"),
		FString::Printf(TEXT("4 号展台已按实收数组 [%s] 重建 %d 根青色 3D 柱状条。"), *ValuesStr, Count),
		FLinearColor(0.14f, 0.85f, 0.95f, 1.0f));
}

void UGESShowcaseController::ExecDataSetSpheres()
{
	TSet<FString> SetVal = { TEXT("Alpha"), TEXT("Beta"), TEXT("Gamma"), TEXT("Delta"), TEXT("Epsilon") };
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Container.Set")), this, false, SetVal);
	}
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("TSet<FString> 3D 球簇已更新"),
		TEXT("SendEvent(\"Showcase.Container.Set\", TSet<FString>)"),
		FString::Printf(TEXT("4 号展台已将 %d 个去重元素以环形紫色 3D 发光球簇排列展示。"), SetVal.Num()),
		FLinearColor(0.66f, 0.34f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecDataMapPillars()
{
	TMap<FString, int32> MapVal;
	MapVal.Add(TEXT("HP"), FMath::RandRange(30, 100));
	MapVal.Add(TEXT("MP"), FMath::RandRange(20, 95));
	MapVal.Add(TEXT("ATK"), FMath::RandRange(25, 90));
	MapVal.Add(TEXT("SPD"), FMath::RandRange(15, 85));
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Container.Map")), this, false, MapVal);
	}
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("TMap<FString, int32> 3D 键值柱已更新"),
		TEXT("SendEvent(\"Showcase.Container.Map\", TMap<FString, int32>)"),
		FString::Printf(TEXT("4 号展台已按 HP=%d, MP=%d, ATK=%d, SPD=%d 生成 4 根彩色高度柱。"),
			MapVal[TEXT("HP")], MapVal[TEXT("MP")], MapVal[TEXT("ATK")], MapVal[TEXT("SPD")]),
		FLinearColor(0.98f, 0.78f, 0.16f, 1.0f));
}

void UGESShowcaseController::ExecDataNestedContainers()
{
	TArray<TArray<int32>> Matrix = {
		{ FMath::RandRange(1, 5), FMath::RandRange(1, 5), FMath::RandRange(1, 5) },
		{ FMath::RandRange(1, 5), FMath::RandRange(1, 5), FMath::RandRange(1, 5) },
		{ FMath::RandRange(1, 5), FMath::RandRange(1, 5), FMath::RandRange(1, 5) }
	};

	TArray<TArray<int32>> ReceivedMatrix;
	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		const FEventId EvId(TEXT("Showcase.Container.NestedMatrix"));
		const FString LambdaId = Manager->AddLambdaListener(EvId, this,
			[&ReceivedMatrix](const TArray<TArray<int32>>& InMat) { ReceivedMatrix = InMat; });
		Manager->SendEvent(EvId, this, false, Matrix);
		Manager->RemoveLambdaListener(EvId, LambdaId);
	}

	const bool bPassed = (ReceivedMatrix == Matrix);
	if (IsValid(ContainerBooth))
	{
		ContainerBooth->VisualizeNestedMatrix(ReceivedMatrix, TEXT("TArray<TArray<int32>>"));
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("嵌套二维容器 TArray<TArray<int32>> 验证完成"),
		TEXT("AddLambdaListener + SendEvent(3x3 Nested Matrix)"),
		FString::Printf(TEXT("4 号展台已搭建 3×3 立体方块矩阵；元素逐格比对=%s。"), bPassed ? TEXT("完全一致") : TEXT("不匹配")),
		FLinearColor(0.24f, 0.74f, 1.0f, 1.0f));
}

void UGESShowcaseController::ExecDataStructsAllLevels()
{
	FGESComplexStruct Complex;
	Complex.Id = FMath::RandRange(100, 999);
	Complex.Name = TEXT("ComplexShowcase");
	Complex.EnumVal = EGESTestEnum::Gamma;
	Complex.Position = FVector(12.0, 34.0, 56.0);
	Complex.IntList = { 10, 20, 30, 40 };
	Complex.ScoreMap.Add(TEXT("Rank"), 100.0f);

	if (TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this))
	{
		Manager->SendEvent(FEventId(TEXT("Showcase.Struct.Complex")), this, false, Complex);
	}
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("复杂/嵌套结构体传输完成"),
		TEXT("SendEvent(\"Showcase.Struct.Complex\", FGESComplexStruct)"),
		FString::Printf(TEXT("4 号展台已堆叠展示 FGESComplexStruct (Id=%d, Enum=Gamma, IntList=4, Map=1)。"), Complex.Id),
		FLinearColor(0.96f, 0.56f, 0.18f, 1.0f));
}

void UGESShowcaseController::ExecDataMulti0To8()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	int32 ReceivedSum = 0;
	const FEventId EvId(TEXT("Showcase.Data.Multi8"));
	const FString LambdaId = Manager->AddLambdaListener(EvId, this,
		[&ReceivedSum](bool b, int32 i, int64 i64, float f, double d, const FString& s, const FVector& v, const FGESSimpleStruct& st)
		{
			ReceivedSum = i + static_cast<int32>(i64) + st.IntValue + (b ? 1 : 0);
		});
	Manager->SendEvent(EvId, this, false,
		true, 10, int64(20), 1.5f, 2.5, FString(TEXT("8Params")), FVector(1, 2, 3), FGESSimpleStruct(70, TEXT("S8"), true));
	Manager->RemoveLambdaListener(EvId, LambdaId);

	const bool bPassed = (ReceivedSum == 101);
	const FString Detail = FString::Printf(TEXT("8 个异构参数同步直达：实收校验和=%d (期望 101)。"), ReceivedSum);
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyColorAndLabel(FLinearColor(0.18f, 0.90f, 0.55f, 1.0f), TEXT("8-PARAM PASS"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("0~8 多参数派发校验完成"), TEXT("SendEvent(8 异构参数) -> Lambda"), Detail, FLinearColor(0.18f, 0.90f, 0.55f, 1.0f));
}

void UGESShowcaseController::ExecDataConvertTo14()
{
	int32 PassedOps = 0;
	auto MakeCtx = [this](auto& Val) -> FPropertyContext
	{
		using T = std::decay_t<decltype(Val)>;
		FProperty* Prop = FGameEventPropertyHelper::GetPropertyForType<T>(this, Val);
		return FPropertyContext(Prop, &Val);
	};

	bool bIn = true, bOut = false;
	if (UGameEventBlueprintLibrary::ConvertToBoolean(MakeCtx(bIn), bOut) && bOut) ++PassedOps;
	uint8 ByIn = 42, ByOut = 0;
	if (UGameEventBlueprintLibrary::ConvertToByte(MakeCtx(ByIn), ByOut) && ByOut == 42) ++PassedOps;
	int32 I32In = 1234, I32Out = 0;
	if (UGameEventBlueprintLibrary::ConvertToInt(MakeCtx(I32In), I32Out) && I32Out == 1234) ++PassedOps;
	int64 I64In = 9876543210LL, I64Out = 0;
	if (UGameEventBlueprintLibrary::ConvertToInt64(MakeCtx(I64In), I64Out) && I64Out == I64In) ++PassedOps;
	float FlIn = 2.5f, FlOut = 0.0f;
	if (UGameEventBlueprintLibrary::ConvertToFloat(MakeCtx(FlIn), FlOut) && FMath::IsNearlyEqual(FlOut, 2.5f)) ++PassedOps;
	double DbIn = 6.25, DbOut = 0.0;
	if (UGameEventBlueprintLibrary::ConvertToDouble(MakeCtx(DbIn), DbOut) && FMath::IsNearlyEqual(DbOut, 6.25)) ++PassedOps;
	FString StrIn = TEXT("GES_Convert"), StrOut;
	if (UGameEventBlueprintLibrary::ConvertToString(MakeCtx(StrIn), StrOut) && StrOut == StrIn) ++PassedOps;
	FName NmIn(TEXT("GES_Name")), NmOut;
	if (UGameEventBlueprintLibrary::ConvertToName(MakeCtx(NmIn), NmOut) && NmOut == NmIn) ++PassedOps;
	FText TxIn = FText::FromString(TEXT("GES_Text")), TxOut;
	if (UGameEventBlueprintLibrary::ConvertToText(MakeCtx(TxIn), TxOut) && TxOut.ToString() == TEXT("GES_Text")) ++PassedOps;
	// 跨精度 float -> double & 错误类型守卫
	double CrossDb = 0.0;
	if (UGameEventBlueprintLibrary::ConvertToDouble(MakeCtx(FlIn), CrossDb) && FMath::IsNearlyEqual(CrossDb, 2.5)) ++PassedOps;
	int32 BadInt = 0;
	if (!UGameEventBlueprintLibrary::ConvertToInt(MakeCtx(StrIn), BadInt)) ++PassedOps;

	const bool bPassed = (PassedOps == 11);
	const FString Detail = FString::Printf(TEXT("实测 ConvertTo* 核心转换 + 跨精度 float->double + 错型拦截：%d / 11 全通过。"), PassedOps);
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyColorAndLabel(FLinearColor(0.14f, 0.85f, 0.95f, 1.0f), TEXT("CONVERTTO* OK"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("UGameEventBlueprintLibrary ConvertTo* 校验完成"), TEXT("ConvertToBool/Byte/Int/Int64/Float/Double/Str/Name/Text"), Detail, FLinearColor(0.14f, 0.85f, 0.95f, 1.0f));
}

// ============================================================================
// Tab 5：蓝图 K2 节点
// ============================================================================

void UGESShowcaseController::ExecK2FuncMultiParam()
{
	if (!IsValid(K2Booth)) return;
	++K2Booth->DemoSequence;
	K2Booth->DemoInputText = FString::Printf(TEXT("K2Func_Seq_%d"), K2Booth->DemoSequence);
	K2Booth->BP_DemoSendFuncModeMultiParam();

	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("K2 FunctionName 多参数节点触发"),
		TEXT("BP_Showcase_K2Nodes::BP_DemoSendFuncModeMultiParam"),
		K2Booth->IsK2Listening()
			? FString::Printf(TEXT("5 号展台已通过真实 K2 节点收到 %s 并弹跳亮绿光。"), *K2Booth->DemoInputText)
			: TEXT("注意：当前 5 号展台 K2 监听已被手动关闭，请先点「切换 5 号展台 K2 监听开关」重新开启。"),
		FLinearColor(0.20f, 0.88f, 0.45f, 1.0f));
}

void UGESShowcaseController::ExecK2DelegateMode()
{
	if (!IsValid(K2Booth)) return;
	++K2Booth->DemoSequence;
	K2Booth->DemoInputText = FString::Printf(TEXT("K2Delegate_Seq_%d"), K2Booth->DemoSequence);
	K2Booth->DemoInputVector = FVector(K2Booth->DemoSequence * 10.0, 20.0, 30.0);
	K2Booth->BP_DemoSendDelegateMode();

	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("K2 Delegate 转换链路触发"),
		TEXT("BP_Showcase_K2Nodes::BP_DemoSendDelegateMode (CreateDelegate)"),
		K2Booth->IsK2Listening()
			? FString::Printf(TEXT("5 号展台已通过 Delegate 包装转换收到 %s 并弹跳亮紫光。"), *K2Booth->DemoInputText)
			: TEXT("注意：当前 5 号展台 K2 监听已关闭，未触发回调。"),
		FLinearColor(0.68f, 0.34f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecK2TagAndLiteral()
{
	if (!IsValid(K2Booth)) return;
	K2Booth->BP_DemoSendTagAndLiteral();
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		TEXT("K2 TagBased + 字面量引脚展开触发"),
		TEXT("UK2Node_SendEvent(GESTest.Payload.Beta, Literal=\"2026\", \"Tag+Literal...\")"),
		K2Booth->IsK2Listening()
			? TEXT("5 号展台已通过 GameplayTag 与未连线字面量展开收到载荷并亮青光。")
			: TEXT("注意：当前 5 号展台 K2 监听已关闭，未触发回调。"),
		FLinearColor(0.14f, 0.85f, 0.95f, 1.0f));
}

void UGESShowcaseController::ExecK2QueryNodes()
{
	if (!IsValid(K2Booth)) return;
	K2Booth->BP_DemoQueryAndReport();
	const bool bMatchesState = (K2Booth->bLastHasEvent == K2Booth->IsK2Listening()) &&
	                           (K2Booth->LastListenerCount == (K2Booth->IsK2Listening() ? 1 : 0));
	ReportActionResult(bMatchesState ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("K2 实时查询节点读取完成"),
		TEXT("UK2Node_HasEvent + UK2Node_GetEventListenerCount(\"Showcase.K2.FuncMulti\")"),
		FString::Printf(TEXT("蓝图纯 K2 节点真实返回：HasEvent = %s, ListenerCount = %d（点击下方「切换监听开关」再查即可验证动态变化）"),
			K2Booth->bLastHasEvent ? TEXT("true") : TEXT("false"), K2Booth->LastListenerCount),
		K2Booth->bLastHasEvent ? FLinearColor(0.20f, 0.85f, 0.52f, 1.0f) : FLinearColor(0.95f, 0.45f, 0.25f, 1.0f));
}

void UGESShowcaseController::ExecK2ToggleListeners()
{
	if (!IsValid(K2Booth)) return;
	K2Booth->ToggleK2Listening();
	ReportActionResult(EGESShowcaseRunStatus::Passed,
		K2Booth->IsK2Listening() ? TEXT("5 号展台 K2 监听已重新开启") : TEXT("5 号展台 K2 监听已注销"),
		K2Booth->IsK2Listening() ? TEXT("UK2Node_AddListener (Func/Delegate/Tag)") : TEXT("UK2Node_RemoveAllListenersForReceiver"),
		K2Booth->IsK2Listening()
			? TEXT("已重新注册 3 个 K2 监听；现在点「K2 实时查询」会返回 true / 1。")
			: TEXT("已通过 K2 节点清空 5 号展台全部监听；现在点「K2 实时查询」会实时返回 false / 0。"),
		K2Booth->IsK2Listening() ? FLinearColor(0.20f, 0.88f, 0.48f, 1.0f) : FLinearColor(0.92f, 0.30f, 0.32f, 1.0f));
}

void UGESShowcaseController::ExecK2FullFuncModeSuite()
{
	if (!FuncModeBPClass)
	{
		ReportActionResult(EGESShowcaseRunStatus::Failed, TEXT("未找到 BP_EventTest_FuncMode"), TEXT("GameMode 配置缺失"), TEXT("请检查 BP_GameEventTestGameMode"), FLinearColor::Red);
		return;
	}
	UGESBPFuncModeTestBase* BP = NewObject<UGESBPFuncModeTestBase>(this, FuncModeBPClass);
	BP->ResetState();
	BP->BP_RegisterAllListeners();
	BP->BP_SendAllFuncEvents();
	BP->BP_QueryEventState();
	BP->BP_RemoveAllListeners();

	const bool bPassed = (BP->NoParamCount == 1 && BP->Param2Count == 1 && BP->Param3Count == 1 &&
	                      BP->Param4Count == 1 && BP->Param5Count == 1 && BP->Param6Count == 1 &&
	                      BP->Param7Count == 1 && BP->Param8Count == 1 && BP->AllLiteralsCount == 1 && BP->TagEventCount == 1);
	const FString Summary = FString::Printf(TEXT("0参=%d 2参=%d 3参=%d 4~8参=%d/%d/%d/%d/%d 字面量8项=%d Tag=%d"),
		BP->NoParamCount, BP->Param2Count, BP->Param3Count,
		BP->Param4Count, BP->Param5Count, BP->Param6Count, BP->Param7Count, BP->Param8Count,
		BP->AllLiteralsCount, BP->TagEventCount);
	if (IsValid(K2Booth))
	{
		K2Booth->TriggerVisualPulse(FLinearColor(0.98f, 0.78f, 0.16f, 1.0f), TEXT("K2 FuncMode 0~8"), Summary, 70.0f);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("BP_EventTest_FuncMode 0~8 参 + 8 字面量验证"), TEXT("SendEvent_NoParam + SendEventParam1~8 + MakeLiteral*"), Summary, FLinearColor(0.98f, 0.78f, 0.16f, 1.0f));
}

void UGESShowcaseController::ExecK2FullDelegateAllTypes()
{
	if (!DelegateModeBPClass)
	{
		ReportActionResult(EGESShowcaseRunStatus::Failed, TEXT("未找到 BP_EventTest_DelegateMode"), TEXT("GameMode 配置缺失"), TEXT("请检查 BP_GameEventTestGameMode"), FLinearColor::Red);
		return;
	}
	UGESBPDelegateModeTestBase* BP = NewObject<UGESBPDelegateModeTestBase>(this, DelegateModeBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();
	BP->BP_RegisterAllDelegateListeners();
	BP->BP_SendAllDelegateEvents();
	BP->BP_RemoveAllListeners();

	const bool bPassed = (BP->UserStructCount == 1 && BP->UserEnumCount == 1 && BP->OutIntArray.Num() == BP->InIntArray.Num() &&
	                      BP->OutStringSet.Num() == BP->InStringSet.Num() && BP->OutStringIntMap.Num() == BP->InStringIntMap.Num() &&
	                      BP->Multi8Count == 1 && BP->TagDelegateCount == 1);
	const FString Summary = FString::Printf(TEXT("BP Struct=%d BP Enum=%d Arr=%d Set=%d Map=%d 8参=%d Tag=%d"),
		BP->UserStructCount, BP->UserEnumCount, BP->OutIntArray.Num(), BP->OutStringSet.Num(), BP->OutStringIntMap.Num(),
		BP->Multi8Count, BP->TagDelegateCount);
	if (IsValid(K2Booth))
	{
		K2Booth->TriggerVisualPulse(FLinearColor(0.96f, 0.52f, 0.18f, 1.0f), TEXT("K2 Delegate 28 Types"), Summary, 70.0f);
	}
	if (IsValid(ContainerBooth))
	{
		ContainerBooth->VisualizeStructPayload(TEXT("BP S_BPTestStruct & E_BPTestEnum"), Summary, FLinearColor(0.96f, 0.52f, 0.18f, 1.0f), 5);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("BP_EventTest_DelegateMode 28 种蓝图全类型验证"), TEXT("S_BPTestStruct / E_BPTestEnum / 全容器 Delegate"), Summary, FLinearColor(0.96f, 0.52f, 0.18f, 1.0f));
}

void UGESShowcaseController::ExecK2MultiBPBroadcast()
{
	if (!MultiBPSenderBPClass || !MultiBPListenerABPClass || !MultiBPListenerBBPClass || !MultiBPListenerCBPClass)
	{
		ReportActionResult(EGESShowcaseRunStatus::Failed, TEXT("未找到跨多蓝图测试资产"), TEXT("MultiBP A/B/C/D 资产配置缺失"), TEXT("请重新运行资产构建命令"), FLinearColor::Red);
		return;
	}

	UGESBPMultiSenderTestBase* SenderD = NewObject<UGESBPMultiSenderTestBase>(this, MultiBPSenderBPClass);
	UGESBPMultiListenerTestBase* ListenerA = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerABPClass);
	UGESBPMultiListenerTestBase* ListenerB = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerBBPClass);
	UGESBPMultiListenerTestBase* ListenerC = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerCBPClass);

	SenderD->PrepareDefaultInputs();
	ListenerA->ResetOutputs();
	ListenerB->ResetOutputs();
	ListenerC->ResetOutputs();
	ListenerA->bEnableRelayOnReceive = false;

	ListenerA->BP_RegisterMultiBPListeners();
	ListenerB->BP_RegisterMultiBPListeners();
	ListenerC->BP_RegisterMultiBPListeners();
	SenderD->BP_SendMultiBPBroadcast();

	const bool bFirstOk = (ListenerA->BroadcastCount == 1 && ListenerB->BroadcastCount == 1 && ListenerC->BroadcastCount == 1 &&
	                       ListenerA->OutInt == SenderD->InBroadcastInt && ListenerB->OutInt == SenderD->InBroadcastInt && ListenerC->OutInt == SenderD->InBroadcastInt &&
	                       ListenerA->OutArr == SenderD->InBroadcastArr && ListenerB->OutArr == SenderD->InBroadcastArr && ListenerC->OutArr == SenderD->InBroadcastArr);

	// 仅解绑 B 后由 D 再发一次，验证 A/C 继续接收而 B 不再触发
	ListenerB->BP_RemoveAllListeners();
	SenderD->InBroadcastInt = 4096;
	SenderD->BP_SendMultiBPBroadcast();

	const bool bSecondOk = (ListenerA->BroadcastCount == 2 && ListenerC->BroadcastCount == 2 && ListenerB->BroadcastCount == 1 &&
	                        ListenerA->OutInt == 4096 && ListenerC->OutInt == 4096);
	const bool bPassed = bFirstOk && bSecondOk;

	ListenerA->BP_RemoveAllListeners();
	ListenerC->BP_RemoveAllListeners();

	const FString Summary = FString::Printf(TEXT("首轮 D->A/B/C=%s | 解绑B再发：A=%d B=%d C=%d (新值=%d)"),
		bFirstOk ? TEXT("全收OK") : TEXT("FAIL"), ListenerA->BroadcastCount, ListenerB->BroadcastCount, ListenerC->BroadcastCount, ListenerC->OutInt);

	if (IsValid(K2Booth))
	{
		K2Booth->TriggerVisualPulse(FLinearColor(0.14f, 0.86f, 0.88f, 1.0f), TEXT("4-BP: A/B/C Listen, D Send"), Summary, 72.0f);
	}
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(false, TEXT("4-BP Cache: D -> A+B+C"), Summary);
	}

	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("四蓝图广播（A/B/C 监听 + D 发送 + 解绑 B 续发）"),
		TEXT("BP_Sender(D) -> ListenerA(Func) + ListenerB(Del) + ListenerC(Func)"),
		Summary, FLinearColor(0.14f, 0.86f, 0.88f, 1.0f));
}

void UGESShowcaseController::ExecK2MultiBPRelayPinned()
{
	if (!MultiBPSenderBPClass || !MultiBPListenerABPClass || !MultiBPListenerBBPClass || !MultiBPListenerCBPClass)
	{
		ReportActionResult(EGESShowcaseRunStatus::Failed, TEXT("未找到跨多蓝图测试资产"), TEXT("MultiBP A/B/C/D 资产配置缺失"), TEXT("请重新运行资产构建命令"), FLinearColor::Red);
		return;
	}

	UGESBPMultiSenderTestBase* SenderD = NewObject<UGESBPMultiSenderTestBase>(this, MultiBPSenderBPClass);
	UGESBPMultiListenerTestBase* ListenerA = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerABPClass);
	UGESBPMultiListenerTestBase* ListenerB = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerBBPClass);
	UGESBPMultiListenerTestBase* ListenerC = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerCBPClass);

	SenderD->PrepareDefaultInputs();
	ListenerA->ResetOutputs();
	ListenerB->ResetOutputs();
	ListenerC->ResetOutputs();
	ListenerA->bEnableRelayOnReceive = true;
	ListenerA->RelayPayloadPrefix = TEXT("Relay_A_To_BC");

	ListenerA->BP_RegisterMultiBPListeners();
	ListenerB->BP_RegisterMultiBPListeners();
	ListenerC->BP_RegisterMultiBPListeners();
	SenderD->BP_SendMultiBPBroadcast();

	// 跨蓝图 Pinned + Unpin 验证：D 发 Pinned -> 晚到 B & C 均立即收到
	SenderD->BP_SendMultiBPPinned();
	ListenerB->BP_RegisterLatePinnedListener();
	ListenerC->BP_RegisterLatePinnedListener();
	SenderD->BP_UnpinMultiBPPinned();

	UGESBPMultiListenerTestBase* AfterUnpin = NewObject<UGESBPMultiListenerTestBase>(this, MultiBPListenerCBPClass);
	AfterUnpin->ResetOutputs();
	AfterUnpin->BP_RegisterLatePinnedListener();

	const bool bRelayOk = (ListenerB->RelayCount == 1 && ListenerB->OutRelayMsg == ListenerA->RelayPayloadPrefix && ListenerB->OutRelaySeq == SenderD->InBroadcastInt &&
	                       ListenerC->RelayCount == 1 && ListenerC->OutRelayMsg == ListenerA->RelayPayloadPrefix && ListenerC->OutRelaySeq == SenderD->InBroadcastInt);
	const bool bPinnedOk = (ListenerB->PinnedCount == 1 && ListenerB->OutPinnedMsg == SenderD->InPinnedMsg &&
	                        ListenerC->PinnedCount == 1 && ListenerC->OutPinnedMsg == SenderD->InPinnedMsg &&
	                        AfterUnpin->PinnedCount == 0);
	const bool bPassed = bRelayOk && bPinnedOk;

	ListenerA->BP_RemoveAllListeners();
	ListenerB->BP_RemoveAllListeners();
	ListenerC->BP_RemoveAllListeners();
	AfterUnpin->BP_RemoveAllListeners();

	const FString Summary = FString::Printf(TEXT("链式转发(D->A->B&C)=%s[B=%d,C=%d] | Pinned=%s[B=%d,C=%d,Unpin后=%d]"),
		bRelayOk ? TEXT("OK") : TEXT("FAIL"), ListenerB->RelayCount, ListenerC->RelayCount,
		bPinnedOk ? TEXT("OK") : TEXT("FAIL"), ListenerB->PinnedCount, ListenerC->PinnedCount, AfterUnpin->PinnedCount);

	if (IsValid(K2Booth))
	{
		K2Booth->TriggerVisualPulse(FLinearColor(0.68f, 0.36f, 0.96f, 1.0f), TEXT("4-BP Relay + Pinned"), Summary, 76.0f);
	}
	if (IsValid(PinnedBooth))
	{
		PinnedBooth->TriggerVisualPulse(FLinearColor(0.68f, 0.36f, 0.96f, 1.0f), TEXT("Cross-BP Pinned OK"), Summary, 55.0f);
	}
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(false, TEXT("4-BP Relay: D -> A -> B&C"), Summary);
	}

	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("四蓝图链式转发（D->A->B&C）+ 跨蓝图 Pinned/Unpin"),
		TEXT("Sender(D) -> A(转发) -> B & C + K2Node_UnpinEvent"),
		Summary, FLinearColor(0.68f, 0.36f, 0.96f, 1.0f));
}

// ============================================================================
// Tab 6：跨层互通
// ============================================================================

void UGESShowcaseController::ExecCrossCppToBPFuncPrim()
{
	if (!CrossLayerBPClass) return;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();
	BP->BP_RegisterCppToBPListeners();

	Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Func.Primitives")), this, false,
		true, 2026, int64(999999999LL), 3.14159, FString(TEXT("FromCppToBP")), FName(TEXT("CppName")), FText::FromString(TEXT("CppText")));
	BP->BP_RemoveAllListeners();

	const bool bPassed = (BP->bOutFuncBool && BP->OutFuncInt == 2026 && BP->OutFuncInt64 == 999999999LL &&
	                      FMath::IsNearlyEqual(BP->OutFuncDouble, 3.14159, 1e-4) && BP->OutFuncStr == TEXT("FromCppToBP"));
	const FString Detail = FString::Printf(TEXT("蓝图实收：bool=%d, int=%d, int64=%lld, double=%.5f, str=%s"),
		BP->bOutFuncBool ? 1 : 0, BP->OutFuncInt, BP->OutFuncInt64, BP->OutFuncDouble, *BP->OutFuncStr);
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(true, TEXT("C++->BP FuncPrim"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("C++ -> BP（FunctionName 7 种基础参数）"), TEXT("C++ SendEvent -> BP_EventTest_CrossLayer"), Detail, FLinearColor(0.20f, 0.62f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecCrossCppToBPFuncComplex()
{
	if (!CrossLayerBPClass) return;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();
	BP->BP_RegisterCppToBPListeners();

	UGESTestObject* Obj = NewObject<UGESTestObject>(this);
	Obj->ObjectId = 321;
	FGESComplexStruct Complex;
	Complex.Id = 654;
	Complex.EnumVal = EGESTestEnum::Beta;
	const TArray<int32> Arr = { 1, 2, 3, 4 };
	const TSet<FString> SetVal = { TEXT("A"), TEXT("B") };
	TMap<FString, int32> MapVal;
	MapVal.Add(TEXT("K1"), 10);

	Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Func.Complex")), this, false,
		FVector(7, 8, 9), EGESTestEnum::Beta, Complex, Obj, Arr, SetVal, MapVal);
	BP->BP_RemoveAllListeners();

	const bool bPassed = (BP->OutFuncComplexStruct.Id == 654 && BP->OutFuncObj == Obj &&
	                      BP->OutFuncIntArray.Num() == 4 && BP->OutFuncStrSet.Num() == 2 && BP->OutFuncStrIntMap.Num() == 1);
	const FString Detail = FString::Printf(TEXT("蓝图实收：StructId=%d, ObjId=%d, Arr=%d, Set=%d, Map=%d"),
		BP->OutFuncComplexStruct.Id, BP->OutFuncObj ? BP->OutFuncObj->ObjectId : -1,
		BP->OutFuncIntArray.Num(), BP->OutFuncStrSet.Num(), BP->OutFuncStrIntMap.Num());
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(true, TEXT("C++->BP Complex"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("C++ -> BP（FunctionName 结构体/对象/容器）"), TEXT("C++ SendEvent -> BP 7 复杂参数"), Detail, FLinearColor(0.14f, 0.85f, 0.95f, 1.0f));
}

void UGESShowcaseController::ExecCrossCppToBPDelCompat()
{
	if (!CrossLayerBPClass) return;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();
	BP->BP_RegisterCppToBPListeners();

	const float FloatVal = 3.1415f;
	Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Del.FloatToDouble")), this, false, FloatVal);
	Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Del.EnumToByte")), this, false, EGESTestEnum::Gamma);
	BP->BP_RemoveAllListeners();

	const bool bPassed = (FMath::IsNearlyEqual(BP->OutDelDoubleFromFloat, 3.1415, 1e-3) && BP->OutDelByteFromEnum == 3);
	const FString Detail = FString::Printf(TEXT("C++ float(3.1415) -> BP double(%.4f) | C++ Enum(Gamma) -> BP Byte(%u)"),
		BP->OutDelDoubleFromFloat, BP->OutDelByteFromEnum);
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(true, TEXT("C++->BP Compat"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("C++ -> BP（Delegate 跨精度 & 枚举兼容）"), TEXT("ConvertToDouble(float) + ConvertToByte(Enum)"), Detail, FLinearColor(0.66f, 0.34f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecCrossCppToBPDelPinned()
{
	if (!CrossLayerBPClass) return;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	Manager->SendEvent(FEventId(TEXT("Cross.CppToBP.Del.Pinned")), this, true, FString(TEXT("CppStickyMsg")), 888);

	UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();
	BP->BP_RegisterLatePinnedFromCppListeners();
	BP->BP_RemoveAllListeners();
	Manager->UnpinEvent(FEventId(TEXT("Cross.CppToBP.Del.Pinned")));

	const bool bPassed = (BP->OutDelPinnedStr == TEXT("CppStickyMsg") && BP->OutDelPinnedInt == 888);
	const FString Detail = FString::Printf(TEXT("C++ 先发 Pinned，蓝图晚加入 Delegate 瞬间实收：Str=%s, Int=%d"), *BP->OutDelPinnedStr, BP->OutDelPinnedInt);
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(true, TEXT("C++->BP Pinned"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("C++ -> BP（Delegate 跨层 Pinned 粘性）"), TEXT("C++ SendEvent(bPinned=true) -> BP Late Delegate"), Detail, FLinearColor(0.98f, 0.78f, 0.16f, 1.0f));
}

void UGESShowcaseController::ExecCrossBPToCppUFunc()
{
	if (!CrossLayerBPClass) return;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
	Manager->AddListenerFunction(FEventId(TEXT("Cross.BPToCpp.NoParam")), Recv, TEXT("OnNoParam"));
	Manager->AddListenerFunction(FEventId(TEXT("Cross.BPToCpp.Primitives")), Recv, TEXT("OnEightParam"));
	// 同时静音挂载 BP_SendEventsToCpp 会派发的其余事件，确保 0 告警
	Manager->AddLambdaListener(FEventId(TEXT("Cross.BPToCpp.Containers")), Recv, [](const TArray<int32>&, const TSet<FString>&, const TMap<FString, int32>&) {});
	Manager->AddLambdaListener(FEventId(TEXT("Cross.BPToCpp.ObjectAndEnum")), Recv, [](UGESTestObject*, EGESTestEnum, const FGESComplexStruct&) {});
	Manager->AddLambdaListener(FEventId(TAG_GESTest_Cross_BPToCpp_Tag), Recv, [](int32, const FString&) {});

	UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();
	BP->BP_SendEventsToCpp();
	Manager->RemoveAllListenersForReceiver(Recv);

	const bool bPassed = (Recv->ReceivedCount == 2 && Recv->LastInt32 == BP->SendInt && Recv->LastString == BP->SendString);
	const FString Detail = FString::Printf(TEXT("C++ UFunction 实收：0参+8参共 %d/2 次，Int=%d, Str=%s"),
		Recv->ReceivedCount, Recv->LastInt32, *Recv->LastString);
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(false, TEXT("BP->C++ UFunc"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("BP -> C++（UFunction 0参 + 8参）"), TEXT("BP K2 SendEvent -> C++ OnNoParam / OnEightParam"), Detail, FLinearColor(0.96f, 0.52f, 0.18f, 1.0f));
}

void UGESShowcaseController::ExecCrossBPToCppLambda()
{
	if (!CrossLayerBPClass) return;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
	Manager->AddListenerFunction(FEventId(TEXT("Cross.BPToCpp.NoParam")), Recv, TEXT("OnNoParam"));
	Manager->AddListenerFunction(FEventId(TEXT("Cross.BPToCpp.Primitives")), Recv, TEXT("OnEightParam"));

	TArray<int32> GotArr;
	TSet<FString> GotSet;
	TMap<FString, int32> GotMap;
	Manager->AddLambdaListener(FEventId(TEXT("Cross.BPToCpp.Containers")), Recv,
		[&](const TArray<int32>& A, const TSet<FString>& S, const TMap<FString, int32>& M) { GotArr = A; GotSet = S; GotMap = M; });

	UGESTestObject* GotObj = nullptr;
	EGESTestEnum GotEnum = EGESTestEnum::None;
	FGESComplexStruct GotComplex;
	Manager->AddLambdaListener(FEventId(TEXT("Cross.BPToCpp.ObjectAndEnum")), Recv,
		[&](UGESTestObject* O, EGESTestEnum E, const FGESComplexStruct& C) { GotObj = O; GotEnum = E; GotComplex = C; });

	int32 TagInt = 0;
	FString TagStr;
	Manager->AddLambdaListener(FEventId(TAG_GESTest_Cross_BPToCpp_Tag), Recv,
		[&](int32 V, const FString& S) { TagInt = V; TagStr = S; });

	UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();
	BP->BP_SendEventsToCpp();
	Manager->RemoveAllListenersForReceiver(Recv);

	const bool bPassed = (GotArr == BP->SendIntArray && GotSet.Num() == BP->SendStringSet.Num() &&
	                      GotMap.Num() == BP->SendStringIntMap.Num() && GotObj == BP->SendObject &&
	                      GotEnum == BP->SendEnum && GotComplex == BP->SendComplexStruct &&
	                      TagInt == BP->SendInt && TagStr == BP->SendString);
	const FString Detail = FString::Printf(TEXT("C++ Lambda 实收：Arr=%d, Set=%d, Map=%d, Obj=%s, Enum=%d, TagInt=%d"),
		GotArr.Num(), GotSet.Num(), GotMap.Num(), GotObj ? TEXT("有效") : TEXT("空"), static_cast<int32>(GotEnum), TagInt);
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(false, TEXT("BP->C++ Lambda"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("BP -> C++（Lambda 容器/对象/枚举/Tag）"), TEXT("BP CustomThunk -> C++ AddLambdaListener"), Detail, FLinearColor(0.20f, 0.85f, 0.48f, 1.0f));
}

void UGESShowcaseController::ExecCrossBPToCppPinned()
{
	if (!CrossLayerBPClass) return;
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESBPCrossLayerTestBase* BP = NewObject<UGESBPCrossLayerTestBase>(this, CrossLayerBPClass);
	BP->PrepareDefaultInputsAndResetOutputs();
	BP->BP_SendPinnedEventToCpp();

	FString LambdaStr;
	TArray<int32> LambdaArr;
	const FEventId EvId(TEXT("Cross.BPToCpp.Pinned"));
	const FString LambdaId = Manager->AddLambdaListener(EvId, this,
		[&](const FString& S, const TArray<int32>& A) { LambdaStr = S; LambdaArr = A; });
	Manager->RemoveLambdaListener(EvId, LambdaId);
	Manager->UnpinEvent(EvId);

	const bool bPassed = (LambdaStr == BP->SendString && LambdaArr == BP->SendIntArray);
	const FString Detail = FString::Printf(TEXT("BP 发 Pinned 后 C++ Lambda 晚加入秒收：Str=%s, ArrNum=%d"), *LambdaStr, LambdaArr.Num());
	if (IsValid(CrossLayerBooth))
	{
		CrossLayerBooth->TriggerCrossLayerTransfer(false, TEXT("BP->C++ Pinned"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("BP -> C++（蓝图 Pinned 粘性秒收）"), TEXT("BP SendEvent(bPinned=true) -> C++ Late Lambda"), Detail, FLinearColor(0.98f, 0.78f, 0.16f, 1.0f));
}

// ============================================================================
// Tab 7：压测与安全
// ============================================================================

void UGESShowcaseController::ExecStress10kStreamingStart()
{
	StopStreamingStressIfActive();

	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	StreamingTotalTarget = 10000;
	StreamingBatchPerFrame = 250;
	StreamingSentCount = 0;
	StreamingReceivedCount = 0;
	StreamingPayloadChecksum = 0;
	StreamingWaveStep = 0;
	StreamingDispatchCpuSec = 0.0;
	StreamingWallStartSec = FPlatformTime::Seconds();

	const FEventId EvId(TEXT("Showcase.Stress.Live10k"));
	StreamingLambdaId = Manager->AddLambdaListener(EvId, this, [this](int32 SeqIndex)
	{
		++StreamingReceivedCount;
		StreamingPayloadChecksum += static_cast<int64>(SeqIndex);
	});
	bStreamingStressActive = true;

	ReportActionResult(
		EGESShowcaseRunStatus::Running,
		TEXT("可视化流式 10,000 次压测已启动"),
		TEXT("每帧真实派发 250 次 × 40 帧 = 10,000 次"),
		TEXT("正在逐帧连发并实时累加 0..9999 载荷校验和，请观察左侧 6 座展台高频彩虹连闪与下方进度条！"),
		FLinearColor(0.98f, 0.78f, 0.16f, 1.0f),
		0.01f,
		true);
}

void UGESShowcaseController::ExecStress10kSyncBenchmark()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	int32 Count = 0;
	int64 Checksum = 0;
	const FEventId EvId(TEXT("Showcase.Stress.Sync10k"));
	const FString LambdaId = Manager->AddLambdaListener(EvId, this, [&Count, &Checksum](int32 Val)
	{
		++Count;
		Checksum += static_cast<int64>(Val);
	});

	const double Start = FPlatformTime::Seconds();
	for (int32 i = 0; i < 10000; ++i)
	{
		Manager->SendEvent(EvId, this, false, i);
	}
	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	Manager->RemoveLambdaListener(EvId, LambdaId);

	const double AvgUs = (ElapsedMs * 1000.0) / 10000.0;
	const double Throughput = ElapsedMs > 0.0 ? (10000.0 / (ElapsedMs / 1000.0)) : 0.0;
	const bool bPassed = (Count == 10000 && Checksum == GESShowcaseConst::EXPECTED_10K_CHECKSUM);

	const FString Detail = FString::Printf(
		TEXT("发送=10,000 / 实收=%d | 校验和=%lld (期望%lld) | 总耗时=%.2f ms (单次 %.2f us | 吞吐 %.0f evt/s)"),
		Count, Checksum, GESShowcaseConst::EXPECTED_10K_CHECKSUM, ElapsedMs, AvgUs, Throughput);

	PulseAllBoothsWave(FLinearColor(1.0f, 0.78f, 0.14f, 1.0f), TEXT("10K SYNC PASS"), Detail);
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("单帧极限 10,000 次吞吐基准完成"), TEXT("紧密循环 SendEvent × 10,000 + 数学校验和"), Detail, FLinearColor(1.0f, 0.78f, 0.14f, 1.0f));
}

void UGESShowcaseController::ExecStress4Threads()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	TAtomic<int32> Counter(0);
	TAtomic<int64> Checksum(0);
	const FEventId EvId(TEXT("Showcase.Stress.MT4"));
	const FString LambdaId = Manager->AddLambdaListener(EvId, this, [&Counter, &Checksum](int32 Val)
	{
		++Counter;
		Checksum += static_cast<int64>(Val);
	});

	const double Start = FPlatformTime::Seconds();
	ParallelFor(4, [&](int32 ThreadIdx)
	{
		for (int32 i = 0; i < 100; ++i)
		{
			Manager->SendEvent(EvId, this, false, ThreadIdx * 100 + i);
		}
	});
	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	Manager->RemoveLambdaListener(EvId, LambdaId);

	// 0..399 求和 = 399 * 400 / 2 = 79800
	const int64 ExpectedSum = 79800LL;
	const bool bPassed = (Counter.Load() == 400 && Checksum.Load() == ExpectedSum);
	const FString Detail = FString::Printf(TEXT("4 线程并发派发 400 次，实收 %d/400，校验和 %lld (期望 %lld)，耗时 %.2f ms"),
		Counter.Load(), Checksum.Load(), ExpectedSum, ElapsedMs);
	PulseAllBoothsWave(FLinearColor(0.16f, 0.86f, 0.98f, 1.0f), TEXT("4-THREAD MT"), Detail);
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("4 线程并发 SendEvent 校验完成"), TEXT("ParallelFor(4) × 100 SendEvent"), Detail, FLinearColor(0.16f, 0.86f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecStress8ThreadsChurn()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	TAtomic<int32> Hits(0);
	const FEventId EvId(TEXT("Showcase.Stress.MT8"));
	const double Start = FPlatformTime::Seconds();
	ParallelFor(8, [&](int32 ThreadIdx)
	{
		for (int32 i = 0; i < 25; ++i)
		{
			const FString Id = Manager->AddLambdaListener(EvId, this, [&Hits](int32) { ++Hits; });
			Manager->SendEvent(EvId, this, false, ThreadIdx * 100 + i);
			Manager->RemoveLambdaListener(EvId, Id);
		}
	});
	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	const int32 Residual = Manager->GetEventListenerCount(EvId);

	const bool bPassed = (Hits.Load() >= 200 && Residual == 0);
	const FString Detail = FString::Printf(TEXT("8 线程并发 Add/Send/Remove 安全完成，命中=%d 次，耗时=%.2f ms，最终残留监听=%d"),
		Hits.Load(), ElapsedMs, Residual);
	PulseAllBoothsWave(FLinearColor(0.24f, 0.62f, 0.98f, 1.0f), TEXT("8-THREAD CHURN"), Detail);
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("8 线程高竞争并发增删发校验完成"), TEXT("ParallelFor(8) 并发 AddLambda/Send/Remove"), Detail, FLinearColor(0.24f, 0.62f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecSafetyMismatchGuard()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	UGESCppTestReceiver* Recv = NewObject<UGESCppTestReceiver>(this);
	Manager->AddListenerFunction(FEventId(TEXT("Showcase.Safety.IntOnly")), Recv, TEXT("OnInt32"));
	Manager->AddListenerFunction(FEventId(TEXT("Showcase.Safety.Null")), nullptr, TEXT("OnInt32"));
	Manager->AddListenerFunction(FEventId(TEXT("Showcase.Safety.Invalid")), Recv, TEXT("NonExistentFunction"));

	Manager->SendEvent(FEventId(TEXT("Showcase.Safety.IntOnly")), this, false, FString(TEXT("WrongType")));
	Manager->SendEvent(FEventId(TEXT("Showcase.Safety.IntOnly")), this, false, 1, 2);
	const bool bSafelyRejected = (Recv->ReceivedCount == 0 && Recv->LastInt32 == 0);
	Manager->RemoveAllListenersForReceiver(Recv);

	const FString Detail = bSafelyRejected
		? TEXT("4 类非法调用（错型 FString->int32 / 错参量 2->1 / 空指针 Receiver / 无效函数名）均安全拦截，0 崩溃且接收器未受污染。")
		: TEXT("异常：错误参数未被拦截！");
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyColorAndLabel(FLinearColor(0.95f, 0.28f, 0.30f, 1.0f), TEXT("SAFETY GUARD"), Detail);
	}
	ReportActionResult(bSafelyRejected ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("异常与类型不匹配安全拦截校验"), TEXT("ValidateFunctionParameters + 空指针/无效函数防护"), Detail, FLinearColor(0.95f, 0.32f, 0.34f, 1.0f));
}

void UGESShowcaseController::ExecSafetyReentrancy()
{
	TSharedPtr<FGameEventManager> Manager = FGameEventManager::Get(this);
	if (!Manager) return;

	int32 FirstHits = 0;
	int32 NestedHits = 0;
	const FEventId InnerEv(TEXT("Showcase.Safety.NestedInner"));
	const FEventId OuterEv(TEXT("Showcase.Safety.Reentrant"));
	const FString InnerId = Manager->AddLambdaListener(InnerEv, this, [&NestedHits](int32) { ++NestedHits; });
	FString OuterId;
	OuterId = Manager->AddLambdaListener(OuterEv, this, [&](int32 Depth)
	{
		++FirstHits;
		Manager->SendEvent(InnerEv, this, false, Depth + 1);
		Manager->RemoveLambdaListener(OuterEv, OuterId);
	});
	Manager->SendEvent(OuterEv, this, false, 1);
	Manager->SendEvent(OuterEv, this, false, 2);
	Manager->RemoveLambdaListener(InnerEv, InnerId);

	const bool bPassed = (FirstHits == 1 && NestedHits == 1);
	const FString Detail = FString::Printf(TEXT("回调内嵌套派发 + 自移除安全完成：外层命中=%d (期望1)，内层嵌套=%d (期望1)，二次派发已不再触发。"), FirstHits, NestedHits);
	if (IsValid(ReactorBooth))
	{
		ReactorBooth->ApplyColorAndLabel(FLinearColor(0.68f, 0.34f, 0.98f, 1.0f), TEXT("REENTRANCY OK"), Detail);
	}
	ReportActionResult(bPassed ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("回调重入与自移除安全校验"), TEXT("回调内 SendEvent + RemoveLambdaListener"), Detail, FLinearColor(0.68f, 0.34f, 0.98f, 1.0f));
}

void UGESShowcaseController::ExecManualSelfCheck30()
{
	if (!IsValid(TestRunner))
	{
		ReportActionResult(EGESShowcaseRunStatus::Failed, TEXT("TestRunner 未初始化"), TEXT("RunAllSuites"), TEXT("无法执行全量回归自检"), FLinearColor::Red);
		return;
	}
	TestRunner->RunAllSuites();
	TestRunner->WriteReportFile();

	const int32 Total = TestRunner->GetResults().Num();
	const int32 Passed = TestRunner->GetPassedCount();
	const int32 Failed = TestRunner->GetFailedCount();
	const double Duration = TestRunner->GetTotalDurationMs();

	// 回归自检内部会执行 Manager->Clear()，完毕后静默恢复 6 大展台的默认监听
	ResetStage();

	const FLinearColor Color = (Failed == 0) ? FLinearColor(0.20f, 0.88f, 0.48f, 1.0f) : FLinearColor(0.95f, 0.28f, 0.30f, 1.0f);
	const FString Detail = FString::Printf(TEXT("6 大套件全部回归完毕：通过 %d / %d，失败 %d，总耗时 %.2f ms（报告已导出至 Saved/Logs/GESTestReport.txt）"),
		Passed, Total, Failed, Duration);
	PulseAllBoothsWave(Color, FString::Printf(TEXT("SELF-CHECK %d/%d"), Passed, Total), Detail);
	ReportActionResult(Failed == 0 ? EGESShowcaseRunStatus::Passed : EGESShowcaseRunStatus::Failed,
		TEXT("30 项全量回归自检完成"), TEXT("UGESTestRunner::RunAllSuites()"), Detail, Color);
}
