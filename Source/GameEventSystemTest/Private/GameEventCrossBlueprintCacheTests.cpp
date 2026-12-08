// Copyright LetsGo. All Rights Reserved.

#if WITH_EDITOR

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "GameFramework/Actor.h"
#include "GameEventNodeTypes.h"
#include "GameEventNodeUtils.h"
#include "GameEventManager.h"
#include "GameEventTestObjects.h"
#include "GameEventTypeManager.h"
#include "K2Node/K2Node_AddListener.h"
#include "K2Node/K2Node_SendEvent.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_FunctionEntry.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/AssetRegistryTagsContext.h"
#include "UObject/Package.h"

namespace GESCrossBPCacheTest
{
	/** 创建临时内存蓝图，避免污染磁盘资产 */
	UBlueprint* CreateTransientBlueprint(const FString& Name, UClass* ParentClass = AActor::StaticClass())
	{
		UPackage* Pkg = GetTransientPackage();
		const FName UniqueName = MakeUniqueObjectName(Pkg, UBlueprint::StaticClass(), *Name);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			ParentClass,
			Pkg,
			UniqueName,
			BPTYPE_Normal,
			UBlueprint::StaticClass(),
			UBlueprintGeneratedClass::StaticClass());
		if (BP)
		{
			BP->SetFlags(RF_Transient);
			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
		}
		return BP;
	}

	/** 获取蓝图主事件图 */
	UEdGraph* GetEventGraph(UBlueprint* BP)
	{
		if (!BP)
		{
			return nullptr;
		}
		if (UEdGraph* Found = FBlueprintEditorUtils::FindEventGraph(BP))
		{
			return Found;
		}
		return BP->UbergraphPages.Num() > 0 ? BP->UbergraphPages[0].Get() : nullptr;
	}

	/** 在指定蓝图图中创建并配置 AddListener 节点（String 事件） */
	UK2Node_AddListener* SpawnAddListener(
		UEdGraph* Graph,
		const FString& EventName,
		EEventBindType BindType,
		const FString& FunctionName = FString())
	{
		UK2Node_AddListener* Node = NewObject<UK2Node_AddListener>(Graph);
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();

		if (UEdGraphPin* IdTypePin = Node->FindPin(TEXT("EventIdType")))
		{
			IdTypePin->DefaultValue = StaticEnum<EEventIdType>()->GetNameStringByValue(static_cast<int64>(EEventIdType::StringBased));
			Node->PinDefaultValueChanged(IdTypePin);
		}
		if (UEdGraphPin* BindTypePin = Node->FindPin(TEXT("EventBindType")))
		{
			BindTypePin->DefaultValue = StaticEnum<EEventBindType>()->GetNameStringByValue(static_cast<int64>(BindType));
			Node->PinDefaultValueChanged(BindTypePin);
		}
		if (UEdGraphPin* EventStrPin = Node->FindPin(TEXT("EventName")))
		{
			EventStrPin->DefaultValue = EventName;
			Node->PinDefaultValueChanged(EventStrPin);
		}
		if (BindType == EEventBindType::FunctionName && !FunctionName.IsEmpty())
		{
			if (UEdGraphPin* FuncPin = Node->FindPin(TEXT("FunctionName")))
			{
				FuncPin->DefaultValue = FunctionName;
				Node->PinDefaultValueChanged(FuncPin);
			}
		}
		return Node;
	}

	/** 为 Delegate 模式 AddListener 节点添加一个 DataType 引脚并触发签名更新 */
	UEdGraphPin* AddDelegateDataTypePin(UK2Node_AddListener* AddNode, int32 Index, const FEdGraphPinType& PinType)
	{
		const FName PinName = UGameEventNodeUtils::GetMultiParameterPinName(TEXT("DataType"), Index);
		UEdGraphPin* Pin = AddNode->CreatePin(EGPD_Input, PinType.PinCategory, PinName);
		Pin->PinType = PinType;
		Pin->bNotConnectable = true;
		AddNode->PinTypeChanged(Pin);
		return Pin;
	}

	/** 在指定蓝图图中创建并配置 SendEvent 节点（String 事件） */
	UK2Node_SendEvent* SpawnSendEvent(UEdGraph* Graph, const FString& EventName)
	{
		UK2Node_SendEvent* Node = NewObject<UK2Node_SendEvent>(Graph);
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();

		if (UEdGraphPin* IdTypePin = Node->FindPin(TEXT("EventIdType")))
		{
			IdTypePin->DefaultValue = StaticEnum<EEventIdType>()->GetNameStringByValue(static_cast<int64>(EEventIdType::StringBased));
			Node->PinDefaultValueChanged(IdTypePin);
		}
		if (UEdGraphPin* EventStrPin = Node->FindPin(TEXT("EventName")))
		{
			EventStrPin->DefaultValue = EventName;
			Node->PinDefaultValueChanged(EventStrPin);
		}
		return Node;
	}

	/** 按顺序收集 SendEvent 节点上所有 ParamData* 引脚（保持 Pins 数组原始顺序） */
	TArray<UEdGraphPin*> CollectOrderedParamPins(const UK2Node_SendEvent* SendNode)
	{
		TArray<UEdGraphPin*> Result;
		if (!SendNode)
		{
			return Result;
		}
		for (UEdGraphPin* Pin : SendNode->Pins)
		{
			if (!Pin)
			{
				continue;
			}
			const FString Name = Pin->PinName.ToString();
			if (Name == TEXT("ParamData") || (Name.StartsWith(TEXT("ParamData")) && Name.Mid(9).IsNumeric()))
			{
				Result.Add(Pin);
			}
		}
		return Result;
	}

	/** 在蓝图上创建一个带指定输入参数的自定义函数 */
	void AddBlueprintFunctionWithParams(UBlueprint* BP, const FName FuncName, const TArray<TPair<FName, FEdGraphPinType>>& Params)
	{
		UEdGraph* FuncGraph = FBlueprintEditorUtils::CreateNewGraph(
			BP,
			FuncName,
			UEdGraph::StaticClass(),
			UEdGraphSchema_K2::StaticClass());
		FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP, FuncGraph, /*bIsUserCreated=*/true, static_cast<UClass*>(nullptr));

		UK2Node_FunctionEntry* EntryNode = nullptr;
		for (UEdGraphNode* Node : FuncGraph->Nodes)
		{
			if (UK2Node_FunctionEntry* Entry = Cast<UK2Node_FunctionEntry>(Node))
			{
				EntryNode = Entry;
				break;
			}
		}
		if (EntryNode)
		{
			for (const TPair<FName, FEdGraphPinType>& Param : Params)
			{
				EntryNode->CreateUserDefinedPin(Param.Key, Param.Value, EGPD_Output);
			}
		}
		FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);
	}

	/** 从 UBlueprint 提取 GameEventSystem_EventSignatures 的 AssetRegistry 标签 JSON */
	FString ExtractSignatureTagJson(const UBlueprint* BP)
	{
		if (!BP)
		{
			return FString();
		}
		FAssetRegistryTagsContextData TagData(BP, EAssetRegistryTagsCaller::SavePackage);
		FAssetRegistryTagsContext Context(TagData);
		BP->GetAssetRegistryTags(Context);

		if (const UObject::FAssetRegistryTag* Tag = TagData.Tags.Find(FGameEventTypeManager::EventSignaturesAssetTagName))
		{
			return Tag->Value;
		}
		return FString();
	}
}

/**
 * 跨多蓝图与 K2Node 数据缓存专项自动化测试：
 * 覆盖实时同步、参数热变更与 Pin 顺序、SKEL_* 骨架类路径安全、节点删除/改名缓存清理、
 * 多蓝图共享同一事件不误删、AssetRegistry 持久化恢复及折叠子图扫描。
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGameEventCrossBlueprintNodeCacheTest,
	"GameEventSystem.CrossBlueprintNodeCache",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FGameEventCrossBlueprintNodeCacheTest::RunTest(const FString& Parameters)
{
	using namespace GESCrossBPCacheTest;

	FGameEventTypeManager* TypeMgr = FGameEventTypeManager::Get();
	TestNotNull(TEXT("FGameEventTypeManager 实例应有效"), TypeMgr);
	if (!TypeMgr)
	{
		return false;
	}
	TypeMgr->Initialize();
	TypeMgr->ClearAllEventTypes();

	UBlueprint* BP_PayloadActor = CreateTransientBlueprint(TEXT("BP_CacheTest_PayloadActor"));
	UBlueprint* BP_ListenerA = CreateTransientBlueprint(TEXT("BP_CacheTest_ListenerA"));
	UBlueprint* BP_ListenerB = CreateTransientBlueprint(TEXT("BP_CacheTest_ListenerB"));
	UBlueprint* BP_SenderC = CreateTransientBlueprint(TEXT("BP_CacheTest_SenderC"));
	UBlueprint* BP_SenderD = CreateTransientBlueprint(TEXT("BP_CacheTest_SenderD"));

	TestTrue(TEXT("5 个测试蓝图均应创建成功"),
		BP_PayloadActor && BP_ListenerA && BP_ListenerB && BP_SenderC && BP_SenderD);
	if (!BP_PayloadActor || !BP_ListenerA || !BP_ListenerB || !BP_SenderC || !BP_SenderD)
	{
		return false;
	}

	UEdGraph* GraphA = GetEventGraph(BP_ListenerA);
	UEdGraph* GraphB = GetEventGraph(BP_ListenerB);
	UEdGraph* GraphC = GetEventGraph(BP_SenderC);
	UEdGraph* GraphD = GetEventGraph(BP_SenderD);

	// =========================================================================
	// 用例 1：跨多蓝图实时签名同步（BP_ListenerA 声明 -> BP_SenderC & BP_SenderD 自动同步）
	// =========================================================================
	{
		const FString EventName = TEXT("CrossCache.BasicMultiBP");
		UK2Node_AddListener* AddA = SpawnAddListener(GraphA, EventName, EEventBindType::Delegate);

		FEdGraphPinType IntType;
		IntType.PinCategory = UEdGraphSchema_K2::PC_Int;
		FEdGraphPinType StrType;
		StrType.PinCategory = UEdGraphSchema_K2::PC_String;
		FEdGraphPinType VecArrType;
		VecArrType.PinCategory = UEdGraphSchema_K2::PC_Struct;
		VecArrType.PinSubCategoryObject = TBaseStructure<FVector>::Get();
		VecArrType.ContainerType = EPinContainerType::Array;

		AddDelegateDataTypePin(AddA, 0, IntType);
		AddDelegateDataTypePin(AddA, 1, StrType);
		AddDelegateDataTypePin(AddA, 2, VecArrType);

		UK2Node_SendEvent* SendC = SpawnSendEvent(GraphC, EventName);
		UK2Node_SendEvent* SendD = SpawnSendEvent(GraphD, EventName);

		const TArray<UEdGraphPin*> PinsC = CollectOrderedParamPins(SendC);
		const TArray<UEdGraphPin*> PinsD = CollectOrderedParamPins(SendD);
		TestEqual(TEXT("[1] BP_SenderC 应同步出 3 个参数引脚"), PinsC.Num(), 3);
		TestEqual(TEXT("[1] BP_SenderD 应同步出 3 个参数引脚"), PinsD.Num(), 3);
		if (PinsC.Num() == 3)
		{
			TestEqual(TEXT("[1] Param0 应为 int"), PinsC[0]->PinType.PinCategory, UEdGraphSchema_K2::PC_Int);
			TestEqual(TEXT("[1] Param1 应为 string"), PinsC[1]->PinType.PinCategory, UEdGraphSchema_K2::PC_String);
			TestEqual(TEXT("[1] Param2 应为 Array<FVector>"), PinsC[2]->PinType.ContainerType, EPinContainerType::Array);
		}

		// =====================================================================
		// 用例 2：热修改第 0 个参数类型（int -> bool），验证通知生效且 Pins 视觉顺序不打乱
		// =====================================================================
		if (UEdGraphPin* DataType0 = AddA->FindPin(TEXT("DataType")))
		{
			DataType0->PinType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
			DataType0->PinType.PinSubCategory = NAME_None;
			DataType0->PinType.PinSubCategoryObject = nullptr;
			AddA->PinTypeChanged(DataType0);
		}

		const TArray<UEdGraphPin*> UpdatedPinsC = CollectOrderedParamPins(SendC);
		TestEqual(TEXT("[2] 热变更后 BP_SenderC 仍应有 3 个参数引脚"), UpdatedPinsC.Num(), 3);
		if (UpdatedPinsC.Num() == 3)
		{
			TestEqual(TEXT("[2] 热变更后 Pins 顺序第 0 位仍应是 ParamData（不乱序）"), UpdatedPinsC[0]->PinName, FName(TEXT("ParamData")));
			TestEqual(TEXT("[2] 热变更后 Pins 顺序第 1 位仍应是 ParamData1"), UpdatedPinsC[1]->PinName, FName(TEXT("ParamData1")));
			TestEqual(TEXT("[2] 热变更后 Pins 顺序第 2 位仍应是 ParamData2"), UpdatedPinsC[2]->PinName, FName(TEXT("ParamData2")));
			TestEqual(TEXT("[2] ParamData 新类型应更新为 bool"), UpdatedPinsC[0]->PinType.PinCategory, UEdGraphSchema_K2::PC_Boolean);
		}

		SendC->DestroyNode();
		SendD->DestroyNode();
		AddA->DestroyNode();
	}

	// =========================================================================
	// 用例 3：蓝图自定义类参数（SKEL_* 骨架类路径污染检查）
	// =========================================================================
	{
		const FString EventName = TEXT("CrossCache.BPClassParam");
		FEdGraphPinType BPActorParamType;
		BPActorParamType.PinCategory = UEdGraphSchema_K2::PC_Object;
		BPActorParamType.PinSubCategoryObject = BP_PayloadActor->GeneratedClass;

		AddBlueprintFunctionWithParams(BP_ListenerA, TEXT("OnReceiveBPActor"), { { TEXT("PayloadActor"), BPActorParamType } });

		UK2Node_AddListener* AddFuncA = SpawnAddListener(GraphA, EventName, EEventBindType::FunctionName, TEXT("OnReceiveBPActor"));

		FEventTypeInfo Info;
		const bool bFound = TypeMgr->GetEventTypeInfo(EventName, Info);
		TestTrue(TEXT("[3] 蓝图类参数事件应注册成功"), bFound);
		if (bFound && Info.GetParameterCount() == 1)
		{
			const FEventParameterInfo* P0 = Info.GetParameterInfo(0);
			const FString ObjPathStr = P0 ? P0->GetEffectiveSubCategoryObjectPath().ToString() : FString();
			const UObject* ObjPtr = P0 ? P0->PinSubCategoryObject.Get() : nullptr;

			TestFalse(TEXT("[3] 注册缓存的 SubCategoryObjectPath 不得包含瞬态 SKEL_ 类路径"),
				ObjPathStr.Contains(TEXT("SKEL_")));
			TestTrue(TEXT("[3] 注册缓存的 SubCategoryObject 应规范化为正式 GeneratedClass"),
				ObjPtr == BP_PayloadActor->GeneratedClass);
		}

		const FString TagJson = ExtractSignatureTagJson(BP_ListenerA);
		TestFalse(TEXT("[3] AssetRegistry 持久化 JSON 不得包含 SKEL_ 瞬态类路径"),
			TagJson.Contains(TEXT("SKEL_")));

		// 3b：显式传入瞬态 SkeletonGeneratedClass（SKEL_*）到 Delegate DataType 引脚，验证自动规范化为正式 GeneratedClass
		if (BP_PayloadActor->SkeletonGeneratedClass)
		{
			const FString SkelEvent = TEXT("CrossCache.SkelCanonicalize");
			UK2Node_AddListener* AddSkel = SpawnAddListener(GraphA, SkelEvent, EEventBindType::Delegate);
			FEdGraphPinType SkelObjType;
			SkelObjType.PinCategory = UEdGraphSchema_K2::PC_Object;
			SkelObjType.PinSubCategoryObject = BP_PayloadActor->SkeletonGeneratedClass;
			AddDelegateDataTypePin(AddSkel, 0, SkelObjType);

			FEventTypeInfo SkelInfo;
			TestTrue(TEXT("[3b] SKEL_* 绑定事件应注册成功"), TypeMgr->GetEventTypeInfo(SkelEvent, SkelInfo));
			if (SkelInfo.GetParameterCount() == 1)
			{
				const FEventParameterInfo* SP0 = SkelInfo.GetParameterInfo(0);
				TestTrue(TEXT("[3b] SKEL_* 应被规范化为 GeneratedClass"),
					SP0 && SP0->PinSubCategoryObject.Get() == BP_PayloadActor->GeneratedClass);
				TestFalse(TEXT("[3b] 规范化后的软路径不得包含 SKEL_"),
					SP0 && SP0->GetEffectiveSubCategoryObjectPath().ToString().Contains(TEXT("SKEL_")));
			}

			const FString SkelTagJson = ExtractSignatureTagJson(BP_ListenerA);
			TestFalse(TEXT("[3b] AssetRegistry JSON 不得残留 SKEL_ 路径"), SkelTagJson.Contains(TEXT("SKEL_")));
			AddSkel->DestroyNode();
		}

		AddFuncA->DestroyNode();
	}

	// =========================================================================
	// 用例 4：节点改名与删除后的缓存失效（不得在 TypeRegistry 永久残留）
	// =========================================================================
	{
		const FString OldEvent = TEXT("CrossCache.OldName");
		const FString NewEvent = TEXT("CrossCache.NewName");

		UK2Node_AddListener* AddA = SpawnAddListener(GraphA, OldEvent, EEventBindType::Delegate);
		FEdGraphPinType IntType;
		IntType.PinCategory = UEdGraphSchema_K2::PC_Int;
		AddDelegateDataTypePin(AddA, 0, IntType);

		TestTrue(TEXT("[4] 改名前 OldEvent 应已注册"), TypeMgr->IsEventRegistered(OldEvent));

		if (UEdGraphPin* EventStrPin = AddA->FindPin(TEXT("EventName")))
		{
			EventStrPin->DefaultValue = NewEvent;
			AddA->PinDefaultValueChanged(EventStrPin);
		}

		TestTrue(TEXT("[4] 改名后 NewEvent 应已注册"), TypeMgr->IsEventRegistered(NewEvent));
		TestFalse(TEXT("[4] 改名后旧事件名 OldEvent 应从内存缓存清理（无残留）"), TypeMgr->IsEventRegistered(OldEvent));

		AddA->DestroyNode();
		TestFalse(TEXT("[4] 删除唯一 AddListener 节点后 NewEvent 应从内存缓存清理（无残留）"), TypeMgr->IsEventRegistered(NewEvent));
	}

	// =========================================================================
	// 用例 5：多蓝图（BP_ListenerA + BP_ListenerB）共享同一事件，删一保一、全删清空
	// =========================================================================
	{
		const FString SharedEvent = TEXT("CrossCache.SharedEvent");
		UK2Node_AddListener* AddA = SpawnAddListener(GraphA, SharedEvent, EEventBindType::Delegate);
		UK2Node_AddListener* AddB = SpawnAddListener(GraphB, SharedEvent, EEventBindType::Delegate);

		FEdGraphPinType IntType;
		IntType.PinCategory = UEdGraphSchema_K2::PC_Int;
		AddDelegateDataTypePin(AddA, 0, IntType);
		AddDelegateDataTypePin(AddB, 0, IntType);

		TestTrue(TEXT("[5] 双蓝图注册后 SharedEvent 应存在"), TypeMgr->IsEventRegistered(SharedEvent));

		AddA->DestroyNode();
		TestTrue(TEXT("[5] 仅删除 BP_ListenerA 节点后，BP_ListenerB 持有的 SharedEvent 应仍保留"),
			TypeMgr->IsEventRegistered(SharedEvent));

		AddB->DestroyNode();
		TestFalse(TEXT("[5] 删除 BP_ListenerB 节点后，SharedEvent 应彻底清除"),
			TypeMgr->IsEventRegistered(SharedEvent));
	}

	// =========================================================================
	// 用例 6：折叠子图（SubGraphs）内 AddListener 的 AssetRegistry 标签采集
	// =========================================================================
	{
		const FString SubGraphEvent = TEXT("CrossCache.CollapsedSubGraph");
		UEdGraph* SubGraph = NewObject<UEdGraph>(GraphA, TEXT("CollapsedSubGraph_Test"));
		SubGraph->Schema = UEdGraphSchema_K2::StaticClass();
		GraphA->SubGraphs.Add(SubGraph);

		UK2Node_AddListener* SubAdd = SpawnAddListener(SubGraph, SubGraphEvent, EEventBindType::Delegate);
		FEdGraphPinType StrType;
		StrType.PinCategory = UEdGraphSchema_K2::PC_String;
		AddDelegateDataTypePin(SubAdd, 0, StrType);

		const FString TagJson = ExtractSignatureTagJson(BP_ListenerA);
		TestTrue(TEXT("[6] 折叠子图 SubGraphs 内的 AddListener 签名应被 AssetRegistry 标签采集"),
			TagJson.Contains(SubGraphEvent));

		SubAdd->DestroyNode();
		GraphA->SubGraphs.Remove(SubGraph);
	}

	// =========================================================================
	// 用例 7：模拟重启编辑器（清空 TypeRegistry -> JSON 标签反序列化恢复 -> 跨蓝图校验）
	// =========================================================================
	{
		const FString PersistEvent = TEXT("CrossCache.PersistRestart");
		UK2Node_AddListener* AddB = SpawnAddListener(GraphB, PersistEvent, EEventBindType::Delegate);

		FEdGraphPinType StrType;
		StrType.PinCategory = UEdGraphSchema_K2::PC_String;
		FEdGraphPinType MapType;
		MapType.PinCategory = UEdGraphSchema_K2::PC_String;
		MapType.ContainerType = EPinContainerType::Map;
		MapType.PinValueType.TerminalCategory = UEdGraphSchema_K2::PC_Struct;
		MapType.PinValueType.TerminalSubCategoryObject = TBaseStructure<FVector>::Get();

		AddDelegateDataTypePin(AddB, 0, StrType);
		AddDelegateDataTypePin(AddB, 1, MapType);

		const FString TagJson = ExtractSignatureTagJson(BP_ListenerB);
		TestTrue(TEXT("[7] 保存期 AssetRegistry 标签应包含 PersistEvent"), TagJson.Contains(PersistEvent));

		TMap<FString, FEventTypeInfo> Restored;
		const bool bDeserialized = FGameEventTypeManager::DeserializeEventSignaturesFromJson(TagJson, Restored);
		TestTrue(TEXT("[7] JSON 标签反序列化应成功"), bDeserialized);
		TestTrue(TEXT("[7] 反序列化结果应含 PersistEvent"), Restored.Contains(PersistEvent));

		// 模拟重启：清空内存缓存，再验证恢复后跨蓝图 SendEvent 自动同步
		TypeMgr->ClearAllEventTypes();
		TestFalse(TEXT("[7] 清空内存缓存后未恢复前应查不到 PersistEvent"), TypeMgr->IsEventRegistered(PersistEvent));

		if (FEventTypeInfo* RestoredInfo = Restored.Find(PersistEvent))
		{
			RestoredInfo->ResolveObjects();
			TypeMgr->RegisterEventType(PersistEvent, *RestoredInfo);
		}

		UK2Node_SendEvent* SendD = SpawnSendEvent(GraphD, PersistEvent);
		const TArray<UEdGraphPin*> PinsD = CollectOrderedParamPins(SendD);
		TestEqual(TEXT("[7] 恢复签名后 BP_SenderD 应自动生成 2 个参数引脚"), PinsD.Num(), 2);
		if (PinsD.Num() == 2)
		{
			TestEqual(TEXT("[7] Pin0 应为 FString"), PinsD[0]->PinType.PinCategory, UEdGraphSchema_K2::PC_String);
			TestEqual(TEXT("[7] Pin1 应为 TMap"), PinsD[1]->PinType.ContainerType, EPinContainerType::Map);
			TestTrue(TEXT("[7] Pin1 Value 类型应恢复为 FVector"),
				PinsD[1]->PinType.PinValueType.TerminalSubCategoryObject == TBaseStructure<FVector>::Get());
		}

		SendD->DestroyNode();
		AddB->DestroyNode();
	}

	// =========================================================================
	// 用例 8：A / B / C 三蓝图同时监听同一事件，D 蓝图发送（缓存归属、热回退与逐一删除校验）
	// =========================================================================
	{
		UBlueprint* BP_ListenerC = CreateTransientBlueprint(TEXT("BP_CacheTest_ListenerC"));
		TestNotNull(TEXT("[8] BP_ListenerC 应创建成功"), BP_ListenerC);
		UEdGraph* GraphListenerC = GetEventGraph(BP_ListenerC);

		const FString AbcEvent = TEXT("CrossCache.ABC_Listen_D_Send");
		FEdGraphPinType IntType;
		IntType.PinCategory = UEdGraphSchema_K2::PC_Int;
		FEdGraphPinType StrType;
		StrType.PinCategory = UEdGraphSchema_K2::PC_String;
		FEdGraphPinType BoolType;
		BoolType.PinCategory = UEdGraphSchema_K2::PC_Boolean;

		UK2Node_AddListener* AddA = SpawnAddListener(GraphA, AbcEvent, EEventBindType::Delegate);
		AddDelegateDataTypePin(AddA, 0, IntType);
		AddDelegateDataTypePin(AddA, 1, StrType);

		UK2Node_AddListener* AddB = SpawnAddListener(GraphB, AbcEvent, EEventBindType::Delegate);
		AddDelegateDataTypePin(AddB, 0, IntType);
		AddDelegateDataTypePin(AddB, 1, StrType);

		UK2Node_AddListener* AddC = SpawnAddListener(GraphListenerC, AbcEvent, EEventBindType::Delegate);
		AddDelegateDataTypePin(AddC, 0, IntType);
		AddDelegateDataTypePin(AddC, 1, StrType);

		UK2Node_SendEvent* SendD = SpawnSendEvent(GraphD, AbcEvent);
		const TArray<UEdGraphPin*> InitialPinsD = CollectOrderedParamPins(SendD);
		TestEqual(TEXT("[8] A/B/C 三蓝图监听后，D 蓝图 SendEvent 应自动生成 2 个参数引脚"), InitialPinsD.Num(), 2);

		// 修改 A 为 3 参数 -> D 自动同步为 3 参数；随后删除 A -> 应自动回退到 B/C 的 2 参数签名并通知 D
		AddDelegateDataTypePin(AddA, 2, BoolType);
		TestEqual(TEXT("[8] A 增参后 D 蓝图 SendEvent 应实时同步为 3 参数"), CollectOrderedParamPins(SendD).Num(), 3);

		AddA->DestroyNode();
		TestTrue(TEXT("[8] 删除 A 后（B/C 仍在）事件应继续保持注册"), TypeMgr->IsEventRegistered(AbcEvent));
		TestEqual(TEXT("[8] 删除 A 后 D 蓝图 SendEvent 应自动回退为 B/C 的 2 参数签名"), CollectOrderedParamPins(SendD).Num(), 2);

		AddB->DestroyNode();
		TestTrue(TEXT("[8] 再删除 B 后（C 仍在）事件应继续保持注册"), TypeMgr->IsEventRegistered(AbcEvent));

		AddC->DestroyNode();
		TestFalse(TEXT("[8] A/B/C 全部删除后事件应从内存缓存彻底清理"), TypeMgr->IsEventRegistered(AbcEvent));

		SendD->DestroyNode();
	}

	// =========================================================================
	// 用例 9：跨蓝图签名冲突编译报错（A 改 3 参，B/C 仍 2 参 -> A/B/C/D 全部编译报错并点名冲突蓝图 -> B/C 一键同步后恢复零错误）
	// =========================================================================
	{
		UBlueprint* BP_ConfA = CreateTransientBlueprint(TEXT("BP_Conflict_ListenerA"));
		UBlueprint* BP_ConfB = CreateTransientBlueprint(TEXT("BP_Conflict_ListenerB"));
		UBlueprint* BP_ConfC = CreateTransientBlueprint(TEXT("BP_Conflict_ListenerC"));
		UBlueprint* BP_ConfD = CreateTransientBlueprint(TEXT("BP_Conflict_SenderD"));

		UEdGraph* GA = GetEventGraph(BP_ConfA);
		UEdGraph* GB = GetEventGraph(BP_ConfB);
		UEdGraph* GC = GetEventGraph(BP_ConfC);
		UEdGraph* GD = GetEventGraph(BP_ConfD);

		const FString ConfEvent = TEXT("CrossCache.ConflictCompileError");
		FEdGraphPinType IntType;
		IntType.PinCategory = UEdGraphSchema_K2::PC_Int;
		FEdGraphPinType StrType;
		StrType.PinCategory = UEdGraphSchema_K2::PC_String;
		FEdGraphPinType BoolType;
		BoolType.PinCategory = UEdGraphSchema_K2::PC_Boolean;

		auto WireDelegateListener = [&](UBlueprint* BP, UEdGraph* Graph, const FName EntryName, const FName CustomEvtName) -> UK2Node_AddListener*
		{
			UK2Node_CustomEvent* EntryEvt = NewObject<UK2Node_CustomEvent>(Graph);
			EntryEvt->CustomFunctionName = EntryName;
			Graph->AddNode(EntryEvt, false, false);
			EntryEvt->CreateNewGuid();
			EntryEvt->PostPlacedNewNode();
			EntryEvt->AllocateDefaultPins();

			UK2Node_CustomEvent* CallbackEvt = NewObject<UK2Node_CustomEvent>(Graph);
			CallbackEvt->CustomFunctionName = CustomEvtName;
			Graph->AddNode(CallbackEvt, false, false);
			CallbackEvt->CreateNewGuid();
			CallbackEvt->PostPlacedNewNode();
			CallbackEvt->AllocateDefaultPins();
			CallbackEvt->CreateUserDefinedPin(TEXT("Value"), IntType, EGPD_Output);
			CallbackEvt->CreateUserDefinedPin(TEXT("Value1"), StrType, EGPD_Output);

			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection);

			UK2Node_AddListener* AddNode = SpawnAddListener(Graph, ConfEvent, EEventBindType::Delegate);
			AddDelegateDataTypePin(AddNode, 0, IntType);
			AddDelegateDataTypePin(AddNode, 1, StrType);
			EntryEvt->GetThenPin()->MakeLinkTo(AddNode->GetExecPin());
			CallbackEvt->FindPinChecked(UK2Node_Event::DelegateOutputName)->MakeLinkTo(AddNode->FindPinChecked(TEXT("Delegate")));
			return AddNode;
		};

		UK2Node_AddListener* NodeA = WireDelegateListener(BP_ConfA, GA, TEXT("EntryA"), TEXT("OnConfA"));
		UK2Node_AddListener* NodeB = WireDelegateListener(BP_ConfB, GB, TEXT("EntryB"), TEXT("OnConfB"));
		UK2Node_AddListener* NodeC = WireDelegateListener(BP_ConfC, GC, TEXT("EntryC"), TEXT("OnConfC"));

		UK2Node_CustomEvent* SendEntryD = NewObject<UK2Node_CustomEvent>(GD);
		SendEntryD->CustomFunctionName = TEXT("EntrySendD");
		GD->AddNode(SendEntryD, false, false);
		SendEntryD->CreateNewGuid();
		SendEntryD->PostPlacedNewNode();
		SendEntryD->AllocateDefaultPins();

		UK2Node_SendEvent* SendNodeD = SpawnSendEvent(GD, ConfEvent);
		SendEntryD->GetThenPin()->MakeLinkTo(SendNodeD->GetExecPin());
		if (UEdGraphPin* P0 = SendNodeD->FindPin(TEXT("ParamData"))) P0->DefaultValue = TEXT("42");
		if (UEdGraphPin* P1 = SendNodeD->FindPin(TEXT("ParamData1"))) P1->DefaultValue = TEXT("Hello");

		auto CompileAndCountErrors = [](UBlueprint* BP, FString& OutErrorText) -> int32
		{
			FCompilerResultsLog Results;
			FKismetEditorUtilities::CompileBlueprint(BP, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
			OutErrorText.Empty();
			for (const TSharedRef<FTokenizedMessage>& Msg : Results.Messages)
			{
				if (Msg->GetSeverity() == EMessageSeverity::Error)
				{
					OutErrorText += Msg->ToText().ToString() + TEXT("\n");
				}
			}
			return Results.NumErrors;
		};

		// 1) A/B/C 签名一致（均 2 参）-> A/B/C/D 全部 0 错误编译通过
		FString ErrText;
		TestEqual(TEXT("[9] 初始一致时 BP_A 编译应无错误"), CompileAndCountErrors(BP_ConfA, ErrText), 0);
		TestEqual(TEXT("[9] 初始一致时 BP_B 编译应无错误"), CompileAndCountErrors(BP_ConfB, ErrText), 0);
		TestEqual(TEXT("[9] 初始一致时 BP_C 编译应无错误"), CompileAndCountErrors(BP_ConfC, ErrText), 0);
		TestEqual(TEXT("[9] 初始一致时 BP_D 编译应无错误"), CompileAndCountErrors(BP_ConfD, ErrText), 0);

		// 2) 将 A 改为 3 参数（B/C 仍为 2 参）-> A/B/C/D 编译全部必须报错，且点名冲突蓝图
		AddDelegateDataTypePin(NodeA, 2, BoolType);
		if (UEdGraphPin* P2 = SendNodeD->FindPin(TEXT("ParamData2"))) P2->DefaultValue = TEXT("true");

		AddExpectedError(TEXT("signature conflict!"), EAutomationExpectedErrorFlags::Contains, 3);
		AddExpectedError(TEXT("has conflicting listener signatures"), EAutomationExpectedErrorFlags::Contains, 1);

		FString ErrA, ErrB, ErrC, ErrD;
		TestTrue(TEXT("[9] A 改 3 参后编译 A 应报签名冲突错误"), CompileAndCountErrors(BP_ConfA, ErrA) > 0);
		TestTrue(TEXT("[9] A 的报错信息应直接点名冲突蓝图 B 与 C"),
			ErrA.Contains(TEXT("BP_Conflict_ListenerB")) && ErrA.Contains(TEXT("BP_Conflict_ListenerC")));

		TestTrue(TEXT("[9] A 改 3 参后编译 B 应报签名冲突错误"), CompileAndCountErrors(BP_ConfB, ErrB) > 0);
		TestTrue(TEXT("[9] B 的报错信息应直接点名冲突蓝图 A"), ErrB.Contains(TEXT("BP_Conflict_ListenerA")));

		TestTrue(TEXT("[9] A 改 3 参后编译 C 应报签名冲突错误"), CompileAndCountErrors(BP_ConfC, ErrC) > 0);
		TestTrue(TEXT("[9] 监听端存在冲突时编译 D(SendEvent) 也应直接报错"), CompileAndCountErrors(BP_ConfD, ErrD) > 0);

		// 3) 对 B/C 执行一键同步 SyncDataTypePinsFromRegisteredEvent -> 冲突消除，A/B/C/D 全部恢复 0 错误编译通过
		TestTrue(TEXT("[9] B 一键同步事件签名应成功"), NodeB->SyncDataTypePinsFromRegisteredEvent());
		TestTrue(TEXT("[9] C 一键同步事件签名应成功"), NodeC->SyncDataTypePinsFromRegisteredEvent());

		TestEqual(TEXT("[9] 全员统一 3 参后 BP_A 编译应恢复 0 错误"), CompileAndCountErrors(BP_ConfA, ErrText), 0);
		TestEqual(TEXT("[9] 全员统一 3 参后 BP_B 编译应恢复 0 错误"), CompileAndCountErrors(BP_ConfB, ErrText), 0);
		TestEqual(TEXT("[9] 全员统一 3 参后 BP_C 编译应恢复 0 错误"), CompileAndCountErrors(BP_ConfC, ErrText), 0);
		TestEqual(TEXT("[9] 全员统一 3 参后 BP_D 编译应恢复 0 错误"), CompileAndCountErrors(BP_ConfD, ErrText), 0);

		NodeA->DestroyNode();
		NodeB->DestroyNode();
		NodeC->DestroyNode();
		SendNodeD->DestroyNode();
	}

	// =========================================================================
	// 用例 10：零建表 C++ 签名自动上报 + 全工程一键冲突扫描 ValidateAllEventSignatures
	// =========================================================================
	{
		TypeMgr->ClearAllEventTypes();

		const FString NativeEventName = TEXT("ArchTest.NativeAutoDiscovered");
		UGameEventTestReceiver* DummyReceiver = NewObject<UGameEventTestReceiver>(GetTransientPackage());
		TSharedPtr<FGameEventManager> NativeBus = MakeShared<FGameEventManager>();

		// 1) C++ 侧直接注册 Lambda（无需建表/宏），编辑器 FGameEventTypeManager 应自动观测到 (int32, float) 签名
		NativeBus->AddLambdaListener(FEventId(NativeEventName), DummyReceiver, [](int32 /*Score*/, float /*Ratio*/) {});

		FEventTypeInfo DiscoveredSig;
		TestTrue(TEXT("[10] C++ 注册 Lambda 后 FGameEventTypeManager 应自动发现其事件签名"),
			TypeMgr->GetEventTypeInfo(NativeEventName, DiscoveredSig));
		TestEqual(TEXT("[10] 自动发现的 C++ 签名应包含 2 个参数"), DiscoveredSig.GetParameterCount(), 2);

		// 2) 蓝图 SendEvent 无需任何蓝图 AddListener 即可自动生成 2 个匹配引脚
		UBlueprint* BP_NativeSender = CreateTransientBlueprint(TEXT("BP_Test_NativeAutoSender"));
		UEdGraph* GNativeSend = GetEventGraph(BP_NativeSender);
		UK2Node_SendEvent* NativeSendNode = SpawnSendEvent(GNativeSend, NativeEventName);
		TestEqual(TEXT("[10] SendEvent 应自动从 C++ 签名推导 2 个 ParamData 引脚"),
			CollectOrderedParamPins(NativeSendNode).Num(), 2);

		// 3) 若蓝图 AddListener 对同一事件声明了冲突的 1 参签名，ValidateAllEventSignatures 应立刻检出并点名 Native(C++)
		UBlueprint* BP_BadListener = CreateTransientBlueprint(TEXT("BP_Test_NativeConflictListener"));
		UEdGraph* GBadListener = GetEventGraph(BP_BadListener);
		FEdGraphPinType ConflictStrType;
		ConflictStrType.PinCategory = UEdGraphSchema_K2::PC_String;
		UK2Node_AddListener* BadNode = SpawnAddListener(GBadListener, NativeEventName, EEventBindType::Delegate);
		AddDelegateDataTypePin(BadNode, 0, ConflictStrType);

		TArray<FString> ValidationReports;
		const bool bAllValid = TypeMgr->ValidateAllEventSignatures(ValidationReports);
		TestFalse(TEXT("[10] C++ 与蓝图签名冲突时 ValidateAllEventSignatures 应返回 false"), bAllValid);
		bool bMentionsNative = false;
		for (const FString& Report : ValidationReports)
		{
			if (Report.Contains(NativeEventName) && Report.Contains(TEXT("Native(C++)")))
			{
				bMentionsNative = true;
				break;
			}
		}
		TestTrue(TEXT("[10] 校验报告应明确列出冲突事件与 Native(C++) 来源"), bMentionsNative);

		BadNode->DestroyNode();
		NativeSendNode->DestroyNode();
		NativeBus->Clear();
	}

	TypeMgr->ClearAllEventTypes();
	return true;
}

#endif // WITH_EDITOR
