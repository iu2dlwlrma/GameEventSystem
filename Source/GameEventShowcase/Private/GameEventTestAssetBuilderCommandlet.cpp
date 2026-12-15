#include "GameEventTestAssetBuilderCommandlet.h"

#if WITH_EDITOR

#include "GameEventTestBlueprintBase.h"
#include "GameEventTestGameMode.h"
#include "GameEventShowcaseActors.h"
#include "GameEventTestTypes.h"
#include "GameEventTestWidget.h"
#include "GameEventNodeTypes.h"
#include "GameEventNodeUtils.h"
#include "GameEventTypeManager.h"
#include "K2Node/K2Node_AddListener.h"
#include "K2Node/K2Node_GetEventListenerCount.h"
#include "K2Node/K2Node_HasEvent.h"
#include "K2Node/K2Node_RemoveAllListenersForReceiver.h"
#include "K2Node/K2Node_RemoveListener.h"
#include "K2Node/K2Node_SendEvent.h"
#include "K2Node/K2Node_UnpinEvent.h"
#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextRenderActor.h"
#include "Engine/UserDefinedEnum.h"
#include "StructUtils/UserDefinedStruct.h"
#include "Engine/World.h"
#include "Factories/WorldFactory.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "K2Node_CallFunction.h"
#include "K2Node_CreateDelegate.h"
#include "K2Node_CustomEvent.h"
#include "K2Node_Event.h"
#include "K2Node_IfThenElse.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/EnumEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/StructureEditorUtils.h"
#include "Misc/PackageName.h"
#include "UObject/AssetRegistryTagsContext.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "WidgetBlueprint.h"

namespace GESAssetBuilder
{
	/** 创建干净的目标 UPackage（清理磁盘旧文件与内存中已加载对象，支持幂等重建） */
	UPackage* CreateCleanPackage(const FString& PackageName, bool bIsMap = false)
	{
		const FString Extension = bIsMap ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension();
		const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, Extension);
		if (IFileManager::Get().FileExists(*Filename))
		{
			IFileManager::Get().Delete(*Filename, false, true, true);
		}

		UPackage* Package = CreatePackage(*PackageName);
		TArray<UObject*> ExistingObjects;
		GetObjectsWithPackage(Package, ExistingObjects, false);
		for (UObject* Obj : ExistingObjects)
		{
			if (IsValid(Obj))
			{
				Obj->ClearFlags(RF_Public | RF_Standalone);
				Obj->SetFlags(RF_Transient);
				const FName UniqueName = MakeUniqueObjectName(GetTransientPackage(), Obj->GetClass(), TEXT("GESTrash"));
				Obj->Rename(*UniqueName.ToString(), GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_ForceNoResetLoaders);
			}
		}
		return Package;
	}

	/** 将资产或关卡保存到磁盘并校验落盘结果 */
	bool SaveAssetPackage(UPackage* Package, UObject* Asset, bool bIsMap = false)
	{
		if (!Package || !Asset)
		{
			return false;
		}
		Package->MarkPackageDirty();
		const FString Extension = bIsMap ? FPackageName::GetMapPackageExtension() : FPackageName::GetAssetPackageExtension();
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), Extension);

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *Filename, SaveArgs);
		if (!bSaved)
		{
			UE_LOG(LogGESRuntimeTest, Error, TEXT("SaveAssetPackage: save failed, package=%s file=%s"), *Package->GetName(), *Filename);
		}
		else
		{
			UE_LOG(LogGESRuntimeTest, Display, TEXT("SaveAssetPackage: saved, file=%s"), *Filename);
		}
		return bSaved;
	}

	/** 编译蓝图并断言零错误零警告 */
	bool CompileAndVerifyBlueprint(UBlueprint* Blueprint)
	{
		if (!Blueprint)
		{
			return false;
		}
		FCompilerResultsLog Results;
		FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None, &Results);
		if (Results.NumErrors > 0 || Results.NumWarnings > 0 || Blueprint->Status == BS_Error)
		{
			UE_LOG(LogGESRuntimeTest, Error, TEXT("CompileAndVerifyBlueprint: compile failed, bp=%s errors=%d warnings=%d"),
			       *Blueprint->GetName(), Results.NumErrors, Results.NumWarnings);
			for (const TSharedRef<FTokenizedMessage>& Msg : Results.Messages)
			{
				if (Msg->GetSeverity() == EMessageSeverity::Error || Msg->GetSeverity() == EMessageSeverity::Warning)
				{
					UE_LOG(LogGESRuntimeTest, Error, TEXT("CompileAndVerifyBlueprint: diagnostic, bp=%s msg=%s"),
					       *Blueprint->GetName(), *Msg->ToText().ToString());
				}
			}
			return false;
		}
		UE_LOG(LogGESRuntimeTest, Display, TEXT("CompileAndVerifyBlueprint: compiled, bp=%s errors=0 warnings=0"), *Blueprint->GetName());
		return true;
	}

	/** 构造常用 FEdGraphPinType 的快捷函数 */
	FEdGraphPinType MakePinType(FName Category, FName SubCategory = NAME_None, UObject* SubCategoryObj = nullptr, EPinContainerType Container = EPinContainerType::None)
	{
		FEdGraphPinType Type;
		Type.PinCategory = Category;
		Type.PinSubCategory = SubCategory;
		Type.PinSubCategoryObject = SubCategoryObj;
		Type.ContainerType = Container;
		return Type;
	}

	/** 构造 Map 容器类型的 FEdGraphPinType */
	FEdGraphPinType MakeMapPinType(FName KeyCat, FName ValCat, UObject* ValSubObj = nullptr)
	{
		FEdGraphPinType Type;
		Type.PinCategory = KeyCat;
		Type.ContainerType = EPinContainerType::Map;
		Type.PinValueType.TerminalCategory = ValCat;
		Type.PinValueType.TerminalSubCategoryObject = ValSubObj;
		return Type;
	}

	/** 在指定图表创建指定类型的节点并初始化默认引脚 */
	template<typename TNode>
	TNode* SpawnNode(UEdGraph* Graph, int32 PosX, int32 PosY)
	{
		TNode* Node = NewObject<TNode>(Graph);
		Node->NodePosX = PosX;
		Node->NodePosY = PosY;
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	/** 为 BlueprintImplementableEvent 创建覆写入口事件节点 */
	UK2Node_Event* SpawnImplementableEvent(UEdGraph* Graph, UClass* ParentClass, FName FuncName, int32 PosX, int32 PosY)
	{
		UK2Node_Event* Node = NewObject<UK2Node_Event>(Graph);
		Node->EventReference.SetExternalMember(FuncName, ParentClass);
		Node->bOverrideFunction = true;
		Node->NodePosX = PosX;
		Node->NodePosY = PosY;
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		return Node;
	}

	/** 创建带自定义输出参数引脚的 UK2Node_CustomEvent */
	UK2Node_CustomEvent* SpawnCustomEvent(UEdGraph* Graph, FName EventName, const TArray<TPair<FName, FEdGraphPinType>>& Params, int32 PosX, int32 PosY)
	{
		UK2Node_CustomEvent* Node = NewObject<UK2Node_CustomEvent>(Graph);
		Node->CustomFunctionName = EventName;
		Node->NodePosX = PosX;
		Node->NodePosY = PosY;
		Graph->AddNode(Node, false, false);
		Node->CreateNewGuid();
		Node->PostPlacedNewNode();
		Node->AllocateDefaultPins();
		for (const TPair<FName, FEdGraphPinType>& Param : Params)
		{
			FEdGraphPinType PinType = Param.Value;
			if (PinType.ContainerType != EPinContainerType::None)
			{
				PinType.bIsConst = true;
				PinType.bIsReference = true;
			}
			Node->CreateUserDefinedPin(Param.Key, PinType, EGPD_Output);
		}
		return Node;
	}

	/** 配置任意 UK2Node_GameEventBase 子类的事件标识（StringBased 或 TagBased） */
	void ConfigureEventId(UK2Node_GameEventBase* Node, bool bUseTag, const FString& EventNameOrTag)
	{
		UEdGraphPin* IdTypePin = Node->FindPinChecked(TEXT("EventIdType"));
		IdTypePin->DefaultValue = bUseTag ? TEXT("TagBased") : TEXT("StringBased");
		Node->PinDefaultValueChanged(IdTypePin);

		if (bUseTag)
		{
			UEdGraphPin* TagPin = Node->FindPinChecked(TEXT("EventTag"));
			TagPin->DefaultValue = FString::Printf(TEXT("(TagName=\"%s\")"), *EventNameOrTag);
			Node->PinDefaultValueChanged(TagPin);
		}
		else
		{
			UEdGraphPin* StrPin = Node->FindPinChecked(TEXT("EventName"));
			StrPin->DefaultValue = EventNameOrTag;
			Node->PinDefaultValueChanged(StrPin);
		}
	}

	/** 生成读取自身成员变量的 VariableGet 节点并返回输出引脚 */
	UEdGraphPin* SpawnSelfVarGet(UEdGraph* Graph, FName VarName, int32 PosX, int32 PosY)
	{
		UK2Node_VariableGet* GetNode = NewObject<UK2Node_VariableGet>(Graph);
		GetNode->VariableReference.SetSelfMember(VarName);
		GetNode->NodePosX = PosX;
		GetNode->NodePosY = PosY;
		Graph->AddNode(GetNode, false, false);
		GetNode->CreateNewGuid();
		GetNode->PostPlacedNewNode();
		GetNode->AllocateDefaultPins();
		return GetNode->FindPinChecked(VarName);
	}

	/** 在执行链末尾追加变量赋值节点并返回新的 Then 引脚 */
	UEdGraphPin* AppendSetVarFromPin(UEdGraph* Graph, UEdGraphPin* PrevExec, FName VarName, UEdGraphPin* SourcePin, int32 PosX, int32 PosY)
	{
		UK2Node_VariableSet* SetNode = NewObject<UK2Node_VariableSet>(Graph);
		SetNode->VariableReference.SetSelfMember(VarName);
		SetNode->NodePosX = PosX;
		SetNode->NodePosY = PosY;
		Graph->AddNode(SetNode, false, false);
		SetNode->CreateNewGuid();
		SetNode->PostPlacedNewNode();
		SetNode->AllocateDefaultPins();

		PrevExec->MakeLinkTo(SetNode->GetExecPin());
		if (SourcePin)
		{
			UEdGraphPin* ValueInPin = SetNode->FindPinChecked(VarName);
			SourcePin->MakeLinkTo(ValueInPin);
		}
		return SetNode->GetThenPin();
	}

	/** 在执行链末尾追加整数计数器自增（Var = Var + 1）并返回新的 Then 引脚 */
	UEdGraphPin* AppendIncrementIntVar(UEdGraph* Graph, UEdGraphPin* PrevExec, FName VarName, int32 PosX, int32 PosY)
	{
		UEdGraphPin* CurrentValPin = SpawnSelfVarGet(Graph, VarName, PosX - 240, PosY + 80);

		UK2Node_CallFunction* AddNode = NewObject<UK2Node_CallFunction>(Graph);
		AddNode->FunctionReference.SetExternalMember(GET_FUNCTION_NAME_CHECKED(UKismetMathLibrary, Add_IntInt), UKismetMathLibrary::StaticClass());
		AddNode->NodePosX = PosX - 120;
		AddNode->NodePosY = PosY + 80;
		Graph->AddNode(AddNode, false, false);
		AddNode->CreateNewGuid();
		AddNode->PostPlacedNewNode();
		AddNode->AllocateDefaultPins();

		CurrentValPin->MakeLinkTo(AddNode->FindPinChecked(TEXT("A")));
		AddNode->FindPinChecked(TEXT("B"))->DefaultValue = TEXT("1");

		return AppendSetVarFromPin(Graph, PrevExec, VarName, AddNode->GetReturnValuePin(), PosX, PosY);
	}

	/** 在执行链上追加 UK2Node_AddListener（FunctionName 模式）并返回 Then 引脚 */
	UEdGraphPin* AppendAddListenerFunc(UEdGraph* Graph, UEdGraphPin* PrevExec, bool bUseTag, const FString& EventNameOrTag, const FString& FuncName, int32 PosX, int32 PosY)
	{
		UK2Node_AddListener* Node = SpawnNode<UK2Node_AddListener>(Graph, PosX, PosY);
		ConfigureEventId(Node, bUseTag, EventNameOrTag);

		UEdGraphPin* BindPin = Node->FindPinChecked(TEXT("EventBindType"));
		BindPin->DefaultValue = TEXT("FunctionName");
		Node->PinDefaultValueChanged(BindPin);

		UEdGraphPin* FuncPin = Node->FindPinChecked(TEXT("FunctionName"));
		FuncPin->DefaultValue = FuncName;
		Node->PinDefaultValueChanged(FuncPin);

		PrevExec->MakeLinkTo(Node->GetExecPin());
		return Node->GetThenPin();
	}

	/** 在执行链上追加 UK2Node_AddListener（Delegate 模式）并绑定对应 CustomEvent */
	UEdGraphPin* AppendAddListenerDelegate(
		UEdGraph* Graph,
		UEdGraphPin* PrevExec,
		bool bUseTag,
		const FString& EventNameOrTag,
		const TArray<FEdGraphPinType>& ParamPinTypes,
		UK2Node_CustomEvent* BoundCustomEvent,
		int32 PosX,
		int32 PosY)
	{
		UK2Node_AddListener* Node = SpawnNode<UK2Node_AddListener>(Graph, PosX, PosY);
		ConfigureEventId(Node, bUseTag, EventNameOrTag);

		UEdGraphPin* BindPin = Node->FindPinChecked(TEXT("EventBindType"));
		BindPin->DefaultValue = TEXT("Delegate");
		Node->PinDefaultValueChanged(BindPin);

		for (int32 i = 0; i < ParamPinTypes.Num(); ++i)
		{
			const FName PinName = UGameEventNodeUtils::GetMultiParameterPinName(TEXT("DataType"), i);
			UEdGraphPin* DataPin = Node->CreatePin(EGPD_Input, ParamPinTypes[i], PinName);
			DataPin->bNotConnectable = true;
			Node->PinTypeChanged(DataPin);
		}

		if (BoundCustomEvent)
		{
			UK2Node_CreateDelegate* CreateDelNode = SpawnNode<UK2Node_CreateDelegate>(Graph, PosX - 200, PosY + 140);
			CreateDelNode->SetFunction(BoundCustomEvent->CustomFunctionName);
			UEdGraphPin* DelegateOutPin = CreateDelNode->GetDelegateOutPin();
			UEdGraphPin* DelegateInPin = Node->FindPinChecked(TEXT("Delegate"));
			DelegateOutPin->MakeLinkTo(DelegateInPin);
		}

		PrevExec->MakeLinkTo(Node->GetExecPin());
		return Node->GetThenPin();
	}

	/** 在执行链上追加 UK2Node_SendEvent 并连接参数源引脚或填入字面量默认值 */
	UEdGraphPin* AppendSendEvent(
		UEdGraph* Graph,
		UEdGraphPin* PrevExec,
		bool bUseTag,
		const FString& EventNameOrTag,
		bool bPinned,
		const TArray<UEdGraphPin*>& SourcePins,
		const TArray<FString>& LiteralDefaults,
		int32 PosX,
		int32 PosY)
	{
		UK2Node_SendEvent* Node = SpawnNode<UK2Node_SendEvent>(Graph, PosX, PosY);
		ConfigureEventId(Node, bUseTag, EventNameOrTag);

		UEdGraphPin* PinnedPin = Node->FindPinChecked(TEXT("Pinned"));
		PinnedPin->DefaultValue = bPinned ? TEXT("true") : TEXT("false");

		const int32 MaxCount = FMath::Max(SourcePins.Num(), LiteralDefaults.Num());
		for (int32 i = 0; i < MaxCount; ++i)
		{
			const FName ParamPinName = UGameEventNodeUtils::GetMultiParameterPinName(TEXT("ParamData"), i);
			UEdGraphPin* ParamPin = Node->FindPin(ParamPinName);
			if (!ParamPin)
			{
				UE_LOG(LogGESRuntimeTest, Error, TEXT("AppendSendEvent: missing param pin, event=%s pin=%s"), *EventNameOrTag, *ParamPinName.ToString());
				continue;
			}
			if (SourcePins.IsValidIndex(i) && SourcePins[i] != nullptr)
			{
				SourcePins[i]->MakeLinkTo(ParamPin);
			}
			else if (LiteralDefaults.IsValidIndex(i) && !LiteralDefaults[i].IsEmpty())
			{
				ParamPin->DefaultValue = LiteralDefaults[i];
			}
		}

		PrevExec->MakeLinkTo(Node->GetExecPin());
		return Node->GetThenPin();
	}

	/** 创建并保存蓝图用户自定义枚举 E_BPTestEnum */
	UUserDefinedEnum* BuildUserDefinedEnum()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Enums/E_BPTestEnum");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UUserDefinedEnum* EnumAsset = Cast<UUserDefinedEnum>(FEnumEditorUtils::CreateUserDefinedEnum(Pkg, TEXT("E_BPTestEnum"), RF_Public | RF_Standalone));
		if (!EnumAsset)
		{
			return nullptr;
		}
		FEnumEditorUtils::AddNewEnumeratorForUserDefinedEnum(EnumAsset);
		FEnumEditorUtils::AddNewEnumeratorForUserDefinedEnum(EnumAsset);
		FEnumEditorUtils::AddNewEnumeratorForUserDefinedEnum(EnumAsset);
		FEnumEditorUtils::SetEnumeratorDisplayName(EnumAsset, 0, FText::FromString(TEXT("OptionA")));
		FEnumEditorUtils::SetEnumeratorDisplayName(EnumAsset, 1, FText::FromString(TEXT("OptionB")));
		FEnumEditorUtils::SetEnumeratorDisplayName(EnumAsset, 2, FText::FromString(TEXT("OptionC")));
		SaveAssetPackage(Pkg, EnumAsset);
		return EnumAsset;
	}

	/** 创建并保存蓝图用户自定义结构体 S_BPTestStruct */
	UUserDefinedStruct* BuildUserDefinedStruct()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Structs/S_BPTestStruct");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UUserDefinedStruct* StructAsset = FStructureEditorUtils::CreateUserDefinedStruct(Pkg, TEXT("S_BPTestStruct"), RF_Public | RF_Standalone);
		if (!StructAsset)
		{
			return nullptr;
		}
		// 默认会自带一个初始成员，再追加常用类型字段验证自定义蓝图结构体完整序列化
		FStructureEditorUtils::AddVariable(StructAsset, MakePinType(UEdGraphSchema_K2::PC_Int));
		FStructureEditorUtils::AddVariable(StructAsset, MakePinType(UEdGraphSchema_K2::PC_String));
		FStructureEditorUtils::AddVariable(StructAsset, MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get()));
		SaveAssetPackage(Pkg, StructAsset);
		return StructAsset;
	}

	/** 构建并保存 BP_EventTest_FuncMode 蓝图 */
	UBlueprint* BuildFuncModeBlueprint()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_EventTest_FuncMode");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			UGESBPFuncModeTestBase::StaticClass(), Pkg, TEXT("BP_EventTest_FuncMode"), BPTYPE_Normal);
		if (!BP || BP->UbergraphPages.Num() == 0)
		{
			return nullptr;
		}
		UEdGraph* Graph = BP->UbergraphPages[0];
		const FEdGraphPinType BoolT = MakePinType(UEdGraphSchema_K2::PC_Boolean);
		const FEdGraphPinType ByteT = MakePinType(UEdGraphSchema_K2::PC_Byte);
		const FEdGraphPinType EnumT = MakePinType(UEdGraphSchema_K2::PC_Byte, NAME_None, StaticEnum<EGESTestEnum>());
		const FEdGraphPinType IntT = MakePinType(UEdGraphSchema_K2::PC_Int);
		const FEdGraphPinType Int64T = MakePinType(UEdGraphSchema_K2::PC_Int64);
		const FEdGraphPinType DoubleT = MakePinType(UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double);
		const FEdGraphPinType StrT = MakePinType(UEdGraphSchema_K2::PC_String);
		const FEdGraphPinType NameT = MakePinType(UEdGraphSchema_K2::PC_Name);
		const FEdGraphPinType VecT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get());
		const FEdGraphPinType SimpleST = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESSimpleStruct::StaticStruct());

		// 1) 创建全部被 FunctionName 绑定的自定义事件接收器
		int32 RowY = 0;
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleNoParam"), {}, 0, RowY);
			AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("NoParamCount"), 400, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleTagEvent"), { { TEXT("InVal"), IntT } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("TagEventCount"), 400, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutTagInt"), Ev->FindPinChecked(TEXT("InVal")), 700, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleParam2"), { { TEXT("A"), IntT }, { TEXT("B"), StrT } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("Param2Count"), 400, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutParam2Int"), Ev->FindPinChecked(TEXT("A")), 700, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutParam2Str"), Ev->FindPinChecked(TEXT("B")), 1000, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleParam3"), { { TEXT("P0"), BoolT }, { TEXT("P1"), IntT }, { TEXT("P2"), DoubleT } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("Param3Count"), 400, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("bOutParam3Bool"), Ev->FindPinChecked(TEXT("P0")), 700, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutParam3Int"), Ev->FindPinChecked(TEXT("P1")), 1000, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutParam3Double"), Ev->FindPinChecked(TEXT("P2")), 1300, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleParam4"), { { TEXT("P0"), BoolT }, { TEXT("P1"), IntT }, { TEXT("P2"), StrT }, { TEXT("P3"), NameT } }, 0, RowY);
			AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("Param4Count"), 400, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleParam5"), { { TEXT("P0"), BoolT }, { TEXT("P1"), IntT }, { TEXT("P2"), StrT }, { TEXT("P3"), NameT }, { TEXT("P4"), VecT } }, 0, RowY);
			AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("Param5Count"), 400, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleParam6"), { { TEXT("P0"), BoolT }, { TEXT("P1"), IntT }, { TEXT("P2"), StrT }, { TEXT("P3"), NameT }, { TEXT("P4"), VecT }, { TEXT("P5"), EnumT } }, 0, RowY);
			AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("Param6Count"), 400, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleParam7"), { { TEXT("P0"), BoolT }, { TEXT("P1"), IntT }, { TEXT("P2"), StrT }, { TEXT("P3"), NameT }, { TEXT("P4"), VecT }, { TEXT("P5"), EnumT }, { TEXT("P6"), Int64T } }, 0, RowY);
			AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("Param7Count"), 400, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleParam8"),
				{ { TEXT("P0"), BoolT }, { TEXT("P1"), IntT }, { TEXT("P2"), Int64T }, { TEXT("P3"), DoubleT },
				  { TEXT("P4"), StrT }, { TEXT("P5"), NameT }, { TEXT("P6"), VecT }, { TEXT("P7"), SimpleST } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("Param8Count"), 400, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("bOutP8Bool"), Ev->FindPinChecked(TEXT("P0")), 700, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutP8Int"), Ev->FindPinChecked(TEXT("P1")), 950, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutP8Int64"), Ev->FindPinChecked(TEXT("P2")), 1200, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutP8Double"), Ev->FindPinChecked(TEXT("P3")), 1450, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutP8Str"), Ev->FindPinChecked(TEXT("P4")), 1700, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutP8Name"), Ev->FindPinChecked(TEXT("P5")), 1950, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutP8Vec"), Ev->FindPinChecked(TEXT("P6")), 2200, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutP8Struct"), Ev->FindPinChecked(TEXT("P7")), 2450, RowY);
			RowY += 280;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandleAllLiterals"),
				{ { TEXT("P0"), BoolT }, { TEXT("P1"), ByteT }, { TEXT("P2"), EnumT }, { TEXT("P3"), IntT },
				  { TEXT("P4"), Int64T }, { TEXT("P5"), DoubleT }, { TEXT("P6"), NameT }, { TEXT("P7"), StrT } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("AllLiteralsCount"), 400, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("bOutLitBool"), Ev->FindPinChecked(TEXT("P0")), 700, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutLitByte"), Ev->FindPinChecked(TEXT("P1")), 950, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutLitEnum"), Ev->FindPinChecked(TEXT("P2")), 1200, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutLitInt"), Ev->FindPinChecked(TEXT("P3")), 1450, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutLitInt64"), Ev->FindPinChecked(TEXT("P4")), 1700, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutLitDouble"), Ev->FindPinChecked(TEXT("P5")), 1950, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutLitName"), Ev->FindPinChecked(TEXT("P6")), 2200, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutLitStr"), Ev->FindPinChecked(TEXT("P7")), 2450, RowY);
			RowY += 280;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("HandlePinnedTagEvent"), { { TEXT("TextPayload"), StrT } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("PinnedTagCount"), 400, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutPinnedTagText"), Ev->FindPinChecked(TEXT("TextPayload")), 700, RowY);
			RowY += 220;
		}

		// 刷新 SkeletonClass，使后续 AddListener 节点可解析上述 CustomEvent 签名
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);

		// 2) 实现 BP_RegisterAllListeners
		{
			auto* Entry = SpawnImplementableEvent(Graph, UGESBPFuncModeTestBase::StaticClass(), TEXT("BP_RegisterAllListeners"), 0, RowY);
			UEdGraphPin* Exec = Entry->GetThenPin();
			int32 X = 350;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.NoParam"), TEXT("HandleNoParam"), X, RowY); X += 320;
			Exec = AppendAddListenerFunc(Graph, Exec, true, TEXT("GESTest.BP.FuncTag"), TEXT("HandleTagEvent"), X, RowY); X += 320;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.Param2"), TEXT("HandleParam2"), X, RowY); X += 320;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.Param3"), TEXT("HandleParam3"), X, RowY); X += 320;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.Param4"), TEXT("HandleParam4"), X, RowY); X += 320;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.Param5"), TEXT("HandleParam5"), X, RowY); X += 320;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.Param6"), TEXT("HandleParam6"), X, RowY); X += 320;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.Param7"), TEXT("HandleParam7"), X, RowY); X += 320;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.Param8"), TEXT("HandleParam8"), X, RowY); X += 320;
			AppendAddListenerFunc(Graph, Exec, false, TEXT("BP.Func.AllLiterals"), TEXT("HandleAllLiterals"), X, RowY);
			RowY += 320;
		}

		// 3) 实现 BP_SendAllFuncEvents（同时覆盖 0~8 参数、变量连线与全部 8 种未连线字面量）
		{
			auto* Entry = SpawnImplementableEvent(Graph, UGESBPFuncModeTestBase::StaticClass(), TEXT("BP_SendAllFuncEvents"), 0, RowY);
			UEdGraphPin* Exec = Entry->GetThenPin();
			int32 X = 350;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.NoParam"), false, {}, {}, X, RowY); X += 320;
			Exec = AppendSendEvent(Graph, Exec, true, TEXT("GESTest.BP.FuncTag"), false, { SpawnSelfVarGet(Graph, TEXT("InTagInt"), X - 120, RowY + 140) }, {}, X, RowY); X += 320;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.Param2"), false, {}, { TEXT("222"), TEXT("BP_Param2") }, X, RowY); X += 320;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.Param3"), false, {}, { TEXT("true"), TEXT("333"), TEXT("3.75") }, X, RowY); X += 320;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.Param4"), false, {}, { TEXT("true"), TEXT("444"), TEXT("P4"), TEXT("N4") }, X, RowY); X += 320;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.Param5"), false,
				{ nullptr, nullptr, nullptr, nullptr, SpawnSelfVarGet(Graph, TEXT("InVec"), X - 120, RowY + 180) },
				{ TEXT("true"), TEXT("555"), TEXT("P5"), TEXT("N5"), TEXT("") }, X, RowY); X += 340;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.Param6"), false,
				{ nullptr, nullptr, nullptr, nullptr, SpawnSelfVarGet(Graph, TEXT("InVec"), X - 120, RowY + 180), nullptr },
				{ TEXT("true"), TEXT("666"), TEXT("P6"), TEXT("N6"), TEXT(""), TEXT("Beta") }, X, RowY); X += 340;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.Param7"), false,
				{ nullptr, nullptr, nullptr, nullptr, SpawnSelfVarGet(Graph, TEXT("InVec"), X - 120, RowY + 180), nullptr, nullptr },
				{ TEXT("true"), TEXT("777"), TEXT("P7"), TEXT("N7"), TEXT(""), TEXT("Delta"), TEXT("7000000007") }, X, RowY); X += 340;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.Param8"), false,
				{ nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
				  SpawnSelfVarGet(Graph, TEXT("InVec"), X - 140, RowY + 200),
				  SpawnSelfVarGet(Graph, TEXT("InSimpleStruct"), X - 140, RowY + 260) },
				{ TEXT("true"), TEXT("808"), TEXT("8000000008"), TEXT("8.125"), TEXT("Param8_Str"), TEXT("Param8_Name"), TEXT(""), TEXT("") }, X, RowY); X += 380;
			AppendSendEvent(Graph, Exec, false, TEXT("BP.Func.AllLiterals"), false, {},
				{ TEXT("true"), TEXT("77"), TEXT("Gamma"), TEXT("1234"), TEXT("5678901234"), TEXT("9.5"), TEXT("LitName"), TEXT("LitString") }, X, RowY);
			RowY += 380;
		}

		// 4) 实现 BP_QueryEventState（HasEvent & GetEventListenerCount 的 String/Tag 双模式）
		{
			auto* Entry = SpawnImplementableEvent(Graph, UGESBPFuncModeTestBase::StaticClass(), TEXT("BP_QueryEventState"), 0, RowY);
			UEdGraphPin* Exec = Entry->GetThenPin();

			auto* HasStr = SpawnNode<UK2Node_HasEvent>(Graph, 250, RowY + 140);
			ConfigureEventId(HasStr, false, TEXT("BP.Func.NoParam"));
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("bOutHasStringEvent"), HasStr->FindPinChecked(TEXT("ReturnValue")), 450, RowY);

			auto* CountStr = SpawnNode<UK2Node_GetEventListenerCount>(Graph, 650, RowY + 140);
			ConfigureEventId(CountStr, false, TEXT("BP.Func.NoParam"));
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutStringListenerCount"), CountStr->FindPinChecked(TEXT("ReturnValue")), 850, RowY);

			auto* HasTag = SpawnNode<UK2Node_HasEvent>(Graph, 1050, RowY + 140);
			ConfigureEventId(HasTag, true, TEXT("GESTest.BP.FuncTag"));
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("bOutHasTagEvent"), HasTag->FindPinChecked(TEXT("ReturnValue")), 1250, RowY);

			auto* CountTag = SpawnNode<UK2Node_GetEventListenerCount>(Graph, 1450, RowY + 140);
			ConfigureEventId(CountTag, true, TEXT("GESTest.BP.FuncTag"));
			AppendSetVarFromPin(Graph, Exec, TEXT("OutTagListenerCount"), CountTag->FindPinChecked(TEXT("ReturnValue")), 1650, RowY);
			RowY += 300;
		}

		// 5) 实现 Pinned Tag 发送、后注册监听与 UnpinEvent
		{
			auto* RegEntry = SpawnImplementableEvent(Graph, UGESBPFuncModeTestBase::StaticClass(), TEXT("BP_RegisterLatePinnedTagListener"), 0, RowY);
			AppendAddListenerFunc(Graph, RegEntry->GetThenPin(), true, TEXT("GESTest.BP.PinnedTag"), TEXT("HandlePinnedTagEvent"), 350, RowY);
			RowY += 220;

			auto* SendEntry = SpawnImplementableEvent(Graph, UGESBPFuncModeTestBase::StaticClass(), TEXT("BP_SendPinnedTagEvent"), 0, RowY);
			AppendSendEvent(Graph, SendEntry->GetThenPin(), true, TEXT("GESTest.BP.PinnedTag"), true,
				{ SpawnSelfVarGet(Graph, TEXT("InPinnedText"), 200, RowY + 140) }, {}, 380, RowY);
			RowY += 240;

			auto* UnpinEntry = SpawnImplementableEvent(Graph, UGESBPFuncModeTestBase::StaticClass(), TEXT("BP_UnpinTagEvent"), 0, RowY);
			auto* UnpinNode = SpawnNode<UK2Node_UnpinEvent>(Graph, 350, RowY);
			ConfigureEventId(UnpinNode, true, TEXT("GESTest.BP.PinnedTag"));
			UnpinEntry->GetThenPin()->MakeLinkTo(UnpinNode->GetExecPin());
			RowY += 220;
		}

		// 6) 实现 RemoveListener 与 RemoveAllListenersForReceiver
		{
			auto* RemOne = SpawnImplementableEvent(Graph, UGESBPFuncModeTestBase::StaticClass(), TEXT("BP_RemoveSingleListener"), 0, RowY);
			auto* RemNode = SpawnNode<UK2Node_RemoveListener>(Graph, 350, RowY);
			ConfigureEventId(RemNode, false, TEXT("BP.Func.NoParam"));
			RemOne->GetThenPin()->MakeLinkTo(RemNode->GetExecPin());
			RowY += 220;

			auto* RemAll = SpawnImplementableEvent(Graph, UGESBPFuncModeTestBase::StaticClass(), TEXT("BP_RemoveAllListeners"), 0, RowY);
			auto* RemAllNode = SpawnNode<UK2Node_RemoveAllListenersForReceiver>(Graph, 350, RowY);
			RemAll->GetThenPin()->MakeLinkTo(RemAllNode->GetExecPin());
		}

		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, BP);
		return BP;
	}

	/** 构建并保存 BP_EventTest_DelegateMode 蓝图，覆盖全部蓝图数据结构与 UserDefinedStruct/Enum */
	UBlueprint* BuildDelegateModeBlueprint(UUserDefinedStruct* UserStruct, UUserDefinedEnum* UserEnum)
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_EventTest_DelegateMode");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			UGESBPDelegateModeTestBase::StaticClass(), Pkg, TEXT("BP_EventTest_DelegateMode"), BPTYPE_Normal);
		if (!BP || BP->UbergraphPages.Num() == 0)
		{
			return nullptr;
		}

		// 在蓝图内添加用户自定义结构体与用户自定义枚举的输入/输出成员变量
		const FEdGraphPinType UserStructPinType = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, UserStruct);
		const FEdGraphPinType UserEnumPinType = MakePinType(UEdGraphSchema_K2::PC_Byte, NAME_None, UserEnum);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("InBPUserStruct"), UserStructPinType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("OutBPUserStruct"), UserStructPinType);
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("InBPUserEnum"), UserEnumPinType, UserEnum->GetNameStringByIndex(1));
		FBlueprintEditorUtils::AddMemberVariable(BP, TEXT("OutBPUserEnum"), UserEnumPinType, UserEnum->GetNameStringByIndex(0));
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);

		UEdGraph* Graph = BP->UbergraphPages[0];

		struct FSingleTypeSpec
		{
			FString EventName;
			FName InVarName;
			FName OutVarName;
			FEdGraphPinType PinType;
			FName CountVarName = NAME_None;
		};

		const FEdGraphPinType BoolT = MakePinType(UEdGraphSchema_K2::PC_Boolean);
		const FEdGraphPinType ByteT = MakePinType(UEdGraphSchema_K2::PC_Byte);
		const FEdGraphPinType EnumT = MakePinType(UEdGraphSchema_K2::PC_Byte, NAME_None, StaticEnum<EGESTestEnum>());
		const FEdGraphPinType IntT = MakePinType(UEdGraphSchema_K2::PC_Int);
		const FEdGraphPinType Int64T = MakePinType(UEdGraphSchema_K2::PC_Int64);
		const FEdGraphPinType DoubleT = MakePinType(UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double);
		const FEdGraphPinType NameT = MakePinType(UEdGraphSchema_K2::PC_Name);
		const FEdGraphPinType StrT = MakePinType(UEdGraphSchema_K2::PC_String);
		const FEdGraphPinType TextT = MakePinType(UEdGraphSchema_K2::PC_Text);
		const FEdGraphPinType TagT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FGameplayTag>::Get());
		const FEdGraphPinType VecT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get());
		const FEdGraphPinType Vec2T = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector2D>::Get());
		const FEdGraphPinType RotT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FRotator>::Get());
		const FEdGraphPinType TransT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FTransform>::Get());
		const FEdGraphPinType ColT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FColor>::Get());
		const FEdGraphPinType LColT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FLinearColor>::Get());
		const FEdGraphPinType SimpleST = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESSimpleStruct::StaticStruct());
		const FEdGraphPinType ComplexST = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESComplexStruct::StaticStruct());
		const FEdGraphPinType NestedST = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESNestedStruct::StaticStruct());
		const FEdGraphPinType ObjT = MakePinType(UEdGraphSchema_K2::PC_Object, NAME_None, UObject::StaticClass());
		const FEdGraphPinType SoftObjT = MakePinType(UEdGraphSchema_K2::PC_SoftObject, NAME_None, UObject::StaticClass());
		const FEdGraphPinType ClassT = MakePinType(UEdGraphSchema_K2::PC_Class, NAME_None, UObject::StaticClass());
		const FEdGraphPinType SoftClassT = MakePinType(UEdGraphSchema_K2::PC_SoftClass, NAME_None, UObject::StaticClass());

		const TArray<FSingleTypeSpec> Specs = {
			{ TEXT("BP.Del.Bool"), TEXT("bInBool"), TEXT("bOutBool"), BoolT },
			{ TEXT("BP.Del.Byte"), TEXT("InByte"), TEXT("OutByte"), ByteT },
			{ TEXT("BP.Del.Enum"), TEXT("InEnum"), TEXT("OutEnum"), EnumT },
			{ TEXT("BP.Del.Int"), TEXT("InInt"), TEXT("OutInt"), IntT },
			{ TEXT("BP.Del.Int64"), TEXT("InInt64"), TEXT("OutInt64"), Int64T },
			{ TEXT("BP.Del.Double"), TEXT("InDouble"), TEXT("OutDouble"), DoubleT },
			{ TEXT("BP.Del.Name"), TEXT("InName"), TEXT("OutName"), NameT },
			{ TEXT("BP.Del.String"), TEXT("InString"), TEXT("OutString"), StrT },
			{ TEXT("BP.Del.Text"), TEXT("InText"), TEXT("OutText"), TextT },
			{ TEXT("BP.Del.Tag"), TEXT("InTag"), TEXT("OutTag"), TagT },
			{ TEXT("BP.Del.Vector"), TEXT("InVector"), TEXT("OutVector"), VecT },
			{ TEXT("BP.Del.Vector2D"), TEXT("InVector2D"), TEXT("OutVector2D"), Vec2T },
			{ TEXT("BP.Del.Rotator"), TEXT("InRotator"), TEXT("OutRotator"), RotT },
			{ TEXT("BP.Del.Transform"), TEXT("InTransform"), TEXT("OutTransform"), TransT },
			{ TEXT("BP.Del.Color"), TEXT("InColor"), TEXT("OutColor"), ColT },
			{ TEXT("BP.Del.LinearColor"), TEXT("InLinearColor"), TEXT("OutLinearColor"), LColT },
			{ TEXT("BP.Del.SimpleStruct"), TEXT("InSimpleStruct"), TEXT("OutSimpleStruct"), SimpleST },
			{ TEXT("BP.Del.ComplexStruct"), TEXT("InComplexStruct"), TEXT("OutComplexStruct"), ComplexST },
			{ TEXT("BP.Del.NestedStruct"), TEXT("InNestedStruct"), TEXT("OutNestedStruct"), NestedST },
			{ TEXT("BP.Del.BPUserStruct"), TEXT("InBPUserStruct"), TEXT("OutBPUserStruct"), UserStructPinType, TEXT("UserStructCount") },
			{ TEXT("BP.Del.BPUserEnum"), TEXT("InBPUserEnum"), TEXT("OutBPUserEnum"), UserEnumPinType, TEXT("UserEnumCount") },
			{ TEXT("BP.Del.Object"), TEXT("InObject"), TEXT("OutObject"), ObjT },
			{ TEXT("BP.Del.SoftObject"), TEXT("InSoftObject"), TEXT("OutSoftObject"), SoftObjT },
			{ TEXT("BP.Del.Class"), TEXT("InClass"), TEXT("OutClass"), ClassT },
			{ TEXT("BP.Del.SoftClass"), TEXT("InSoftClass"), TEXT("OutSoftClass"), SoftClassT },
			{ TEXT("BP.Del.IntArray"), TEXT("InIntArray"), TEXT("OutIntArray"), MakePinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Array) },
			{ TEXT("BP.Del.StringArray"), TEXT("InStringArray"), TEXT("OutStringArray"), MakePinType(UEdGraphSchema_K2::PC_String, NAME_None, nullptr, EPinContainerType::Array) },
			{ TEXT("BP.Del.StructArray"), TEXT("InStructArray"), TEXT("OutStructArray"), MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESSimpleStruct::StaticStruct(), EPinContainerType::Array) },
			{ TEXT("BP.Del.IntSet"), TEXT("InIntSet"), TEXT("OutIntSet"), MakePinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Set) },
			{ TEXT("BP.Del.StringSet"), TEXT("InStringSet"), TEXT("OutStringSet"), MakePinType(UEdGraphSchema_K2::PC_String, NAME_None, nullptr, EPinContainerType::Set) },
			{ TEXT("BP.Del.StringIntMap"), TEXT("InStringIntMap"), TEXT("OutStringIntMap"), MakeMapPinType(UEdGraphSchema_K2::PC_String, UEdGraphSchema_K2::PC_Int) },
			{ TEXT("BP.Del.StringStructMap"), TEXT("InStringStructMap"), TEXT("OutStringStructMap"), MakeMapPinType(UEdGraphSchema_K2::PC_String, UEdGraphSchema_K2::PC_Struct, FGESSimpleStruct::StaticStruct()) }
		};

		auto* RegEntry = SpawnImplementableEvent(Graph, UGESBPDelegateModeTestBase::StaticClass(), TEXT("BP_RegisterAllDelegateListeners"), 0, 0);
		UEdGraphPin* RegExec = RegEntry->GetThenPin();

		auto* SendEntry = SpawnImplementableEvent(Graph, UGESBPDelegateModeTestBase::StaticClass(), TEXT("BP_SendAllDelegateEvents"), 0, 600);
		UEdGraphPin* SendExec = SendEntry->GetThenPin();

		int32 CustomY = 1200;
		int32 RegX = 350;
		int32 SendX = 350;

		for (int32 i = 0; i < Specs.Num(); ++i)
		{
			const FSingleTypeSpec& Spec = Specs[i];
			const FName CustomName(*FString::Printf(TEXT("OnDel_%d"), i));
			auto* CustomEv = SpawnCustomEvent(Graph, CustomName, { { TEXT("Value"), Spec.PinType } }, 0, CustomY);
			UEdGraphPin* BodyExec = AppendSetVarFromPin(Graph, CustomEv->GetThenPin(), Spec.OutVarName, CustomEv->FindPinChecked(TEXT("Value")), 380, CustomY);
			if (!Spec.CountVarName.IsNone())
			{
				AppendIncrementIntVar(Graph, BodyExec, Spec.CountVarName, 700, CustomY);
			}

			RegExec = AppendAddListenerDelegate(Graph, RegExec, false, Spec.EventName, { Spec.PinType }, CustomEv, RegX, 0);
			UEdGraphPin* InPin = SpawnSelfVarGet(Graph, Spec.InVarName, SendX - 100, 760);
			SendExec = AppendSendEvent(Graph, SendExec, false, Spec.EventName, false, { InPin }, {}, SendX, 600);

			CustomY += 200;
			RegX += 320;
			SendX += 320;
		}

		// 0 参数 Delegate
		{
			auto* Ev0 = SpawnCustomEvent(Graph, TEXT("OnDel_NoParam"), {}, 0, CustomY);
			AppendIncrementIntVar(Graph, Ev0->GetThenPin(), TEXT("NoParamDelegateCount"), 380, CustomY);
			RegExec = AppendAddListenerDelegate(Graph, RegExec, false, TEXT("BP.Del.NoParam"), {}, Ev0, RegX, 0);
			SendExec = AppendSendEvent(Graph, SendExec, false, TEXT("BP.Del.NoParam"), false, {}, {}, SendX, 600);
			CustomY += 200; RegX += 320; SendX += 320;
		}

		// 3 参数 Delegate
		{
			const TArray<FEdGraphPinType> Types3 = { IntT, StrT, SimpleST };
			auto* Ev3 = SpawnCustomEvent(Graph, TEXT("OnDel_Multi3"),
				{ { TEXT("Value"), IntT }, { TEXT("Value1"), StrT }, { TEXT("Value2"), SimpleST } }, 0, CustomY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev3->GetThenPin(), TEXT("Multi3Count"), 380, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutMulti3Int"), Ev3->FindPinChecked(TEXT("Value")), 680, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutMulti3Str"), Ev3->FindPinChecked(TEXT("Value1")), 980, CustomY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutMulti3Struct"), Ev3->FindPinChecked(TEXT("Value2")), 1280, CustomY);

			RegExec = AppendAddListenerDelegate(Graph, RegExec, false, TEXT("BP.Del.Multi3"), Types3, Ev3, RegX, 0);
			SendExec = AppendSendEvent(Graph, SendExec, false, TEXT("BP.Del.Multi3"), false,
				{ SpawnSelfVarGet(Graph, TEXT("InInt"), SendX - 120, 760),
				  SpawnSelfVarGet(Graph, TEXT("InString"), SendX - 120, 810),
				  SpawnSelfVarGet(Graph, TEXT("InSimpleStruct"), SendX - 120, 860) },
				{}, SendX, 600);
			CustomY += 220; RegX += 340; SendX += 340;
		}

		// 8 参数 Delegate
		{
			const TArray<FEdGraphPinType> Types8 = { BoolT, ByteT, IntT, Int64T, DoubleT, StrT, VecT, SimpleST };
			auto* Ev8 = SpawnCustomEvent(Graph, TEXT("OnDel_Multi8"),
				{ { TEXT("Value"), BoolT }, { TEXT("Value1"), ByteT }, { TEXT("Value2"), IntT }, { TEXT("Value3"), Int64T },
				  { TEXT("Value4"), DoubleT }, { TEXT("Value5"), StrT }, { TEXT("Value6"), VecT }, { TEXT("Value7"), SimpleST } }, 0, CustomY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev8->GetThenPin(), TEXT("Multi8Count"), 380, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("bOutM8Bool"), Ev8->FindPinChecked(TEXT("Value")), 660, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutM8Byte"), Ev8->FindPinChecked(TEXT("Value1")), 920, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutM8Int"), Ev8->FindPinChecked(TEXT("Value2")), 1180, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutM8Int64"), Ev8->FindPinChecked(TEXT("Value3")), 1440, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutM8Double"), Ev8->FindPinChecked(TEXT("Value4")), 1700, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutM8Str"), Ev8->FindPinChecked(TEXT("Value5")), 1960, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutM8Vec"), Ev8->FindPinChecked(TEXT("Value6")), 2220, CustomY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutM8Struct"), Ev8->FindPinChecked(TEXT("Value7")), 2480, CustomY);

			RegExec = AppendAddListenerDelegate(Graph, RegExec, false, TEXT("BP.Del.Multi8"), Types8, Ev8, RegX, 0);
			SendExec = AppendSendEvent(Graph, SendExec, false, TEXT("BP.Del.Multi8"), false,
				{ SpawnSelfVarGet(Graph, TEXT("bInBool"), SendX - 120, 760),
				  SpawnSelfVarGet(Graph, TEXT("InByte"), SendX - 120, 800),
				  SpawnSelfVarGet(Graph, TEXT("InInt"), SendX - 120, 840),
				  SpawnSelfVarGet(Graph, TEXT("InInt64"), SendX - 120, 880),
				  SpawnSelfVarGet(Graph, TEXT("InDouble"), SendX - 120, 920),
				  SpawnSelfVarGet(Graph, TEXT("InString"), SendX - 120, 960),
				  SpawnSelfVarGet(Graph, TEXT("InVector"), SendX - 120, 1000),
				  SpawnSelfVarGet(Graph, TEXT("InSimpleStruct"), SendX - 120, 1040) },
				{}, SendX, 600);
			CustomY += 260; RegX += 360; SendX += 360;
		}

		// TagBased Delegate
		{
			const TArray<FEdGraphPinType> TagTypes = { StrT, IntT };
			auto* EvTag = SpawnCustomEvent(Graph, TEXT("OnDel_Tag"), { { TEXT("Value"), StrT }, { TEXT("Value1"), IntT } }, 0, CustomY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, EvTag->GetThenPin(), TEXT("TagDelegateCount"), 380, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutTagDelStr"), EvTag->FindPinChecked(TEXT("Value")), 680, CustomY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutTagDelInt"), EvTag->FindPinChecked(TEXT("Value1")), 980, CustomY);

			RegExec = AppendAddListenerDelegate(Graph, RegExec, true, TEXT("GESTest.BP.DelegateTag"), TagTypes, EvTag, RegX, 0);
			AppendSendEvent(Graph, SendExec, true, TEXT("GESTest.BP.DelegateTag"), false,
				{ SpawnSelfVarGet(Graph, TEXT("InString"), SendX - 120, 760),
				  SpawnSelfVarGet(Graph, TEXT("InInt"), SendX - 120, 810) },
				{}, SendX, 600);
			CustomY += 220;
		}

		// Pinned Delegate + Unpin + RemoveAll
		{
			const FEdGraphPinType IntArrT = MakePinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Array);
			auto* EvPinned = SpawnCustomEvent(Graph, TEXT("OnDel_Pinned"), { { TEXT("Value"), StrT }, { TEXT("Value1"), IntArrT } }, 0, CustomY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, EvPinned->GetThenPin(), TEXT("PinnedDelegateCount"), 380, CustomY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutPinnedDelStr"), EvPinned->FindPinChecked(TEXT("Value")), 680, CustomY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutPinnedDelArray"), EvPinned->FindPinChecked(TEXT("Value1")), 980, CustomY);
			CustomY += 220;

			auto* LateReg = SpawnImplementableEvent(Graph, UGESBPDelegateModeTestBase::StaticClass(), TEXT("BP_RegisterLatePinnedDelegateListener"), 0, CustomY);
			AppendAddListenerDelegate(Graph, LateReg->GetThenPin(), false, TEXT("BP.Del.Pinned"), { StrT, IntArrT }, EvPinned, 380, CustomY);
			CustomY += 240;

			auto* SendPinned = SpawnImplementableEvent(Graph, UGESBPDelegateModeTestBase::StaticClass(), TEXT("BP_SendPinnedDelegateEvent"), 0, CustomY);
			AppendSendEvent(Graph, SendPinned->GetThenPin(), false, TEXT("BP.Del.Pinned"), true,
				{ SpawnSelfVarGet(Graph, TEXT("InString"), 200, CustomY + 140),
				  SpawnSelfVarGet(Graph, TEXT("InIntArray"), 200, CustomY + 190) },
				{}, 380, CustomY);
			CustomY += 240;

			auto* UnpinEntry = SpawnImplementableEvent(Graph, UGESBPDelegateModeTestBase::StaticClass(), TEXT("BP_UnpinDelegateEvent"), 0, CustomY);
			auto* UnpinNode = SpawnNode<UK2Node_UnpinEvent>(Graph, 380, CustomY);
			ConfigureEventId(UnpinNode, false, TEXT("BP.Del.Pinned"));
			UnpinEntry->GetThenPin()->MakeLinkTo(UnpinNode->GetExecPin());
			CustomY += 220;

			auto* RemAll = SpawnImplementableEvent(Graph, UGESBPDelegateModeTestBase::StaticClass(), TEXT("BP_RemoveAllListeners"), 0, CustomY);
			auto* RemAllNode = SpawnNode<UK2Node_RemoveAllListenersForReceiver>(Graph, 380, CustomY);
			RemAll->GetThenPin()->MakeLinkTo(RemAllNode->GetExecPin());
		}

		// 给 InBPUserStruct 的反射属性赋非默认测试值，确保验证不是空默认值巧合通过
		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		if (UObject* CDO = BP->GeneratedClass ? BP->GeneratedClass->GetDefaultObject() : nullptr)
		{
			if (const FStructProperty* InStructProp = CastField<FStructProperty>(BP->GeneratedClass->FindPropertyByName(TEXT("InBPUserStruct"))))
			{
				void* StructPtr = InStructProp->ContainerPtrToValuePtr<void>(CDO);
				for (TFieldIterator<FProperty> FieldIt(InStructProp->Struct); FieldIt; ++FieldIt)
				{
					FProperty* Field = *FieldIt;
					if (FIntProperty* IntF = CastField<FIntProperty>(Field))
					{
						IntF->SetPropertyValue_InContainer(StructPtr, 4242);
					}
					else if (FStrProperty* StrF = CastField<FStrProperty>(Field))
					{
						StrF->SetPropertyValue_InContainer(StructPtr, TEXT("BPUserStruct_Hello"));
					}
					else if (FBoolProperty* BoolF = CastField<FBoolProperty>(Field))
					{
						BoolF->SetPropertyValue_InContainer(StructPtr, true);
					}
					else if (FStructProperty* VecF = CastField<FStructProperty>(Field); VecF && VecF->Struct == TBaseStructure<FVector>::Get())
					{
						*VecF->ContainerPtrToValuePtr<FVector>(StructPtr) = FVector(7.0, 8.0, 9.0);
					}
				}
			}
		}

		SaveAssetPackage(Pkg, BP);
		return BP;
	}

	/** 构建并保存 BP_EventTest_CrossLayer 蓝图，覆盖 C++ <-> 蓝图双向收发 */
	UBlueprint* BuildCrossLayerBlueprint()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_EventTest_CrossLayer");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			UGESBPCrossLayerTestBase::StaticClass(), Pkg, TEXT("BP_EventTest_CrossLayer"), BPTYPE_Normal);
		if (!BP || BP->UbergraphPages.Num() == 0)
		{
			return nullptr;
		}
		UEdGraph* Graph = BP->UbergraphPages[0];

		const FEdGraphPinType BoolT = MakePinType(UEdGraphSchema_K2::PC_Boolean);
		const FEdGraphPinType ByteT = MakePinType(UEdGraphSchema_K2::PC_Byte);
		const FEdGraphPinType EnumT = MakePinType(UEdGraphSchema_K2::PC_Byte, NAME_None, StaticEnum<EGESTestEnum>());
		const FEdGraphPinType IntT = MakePinType(UEdGraphSchema_K2::PC_Int);
		const FEdGraphPinType Int64T = MakePinType(UEdGraphSchema_K2::PC_Int64);
		const FEdGraphPinType DoubleT = MakePinType(UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double);
		const FEdGraphPinType StrT = MakePinType(UEdGraphSchema_K2::PC_String);
		const FEdGraphPinType NameT = MakePinType(UEdGraphSchema_K2::PC_Name);
		const FEdGraphPinType TextT = MakePinType(UEdGraphSchema_K2::PC_Text);
		const FEdGraphPinType VecT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get());
		const FEdGraphPinType SimpleST = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESSimpleStruct::StaticStruct());
		const FEdGraphPinType ComplexST = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESComplexStruct::StaticStruct());
		const FEdGraphPinType TestObjT = MakePinType(UEdGraphSchema_K2::PC_Object, NAME_None, UGESTestObject::StaticClass());
		const FEdGraphPinType IntArrT = MakePinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Array);
		const FEdGraphPinType StructArrT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESSimpleStruct::StaticStruct(), EPinContainerType::Array);
		const FEdGraphPinType IntSetT = MakePinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Set);
		const FEdGraphPinType StrSetT = MakePinType(UEdGraphSchema_K2::PC_String, NAME_None, nullptr, EPinContainerType::Set);
		const FEdGraphPinType StrIntMapT = MakeMapPinType(UEdGraphSchema_K2::PC_String, UEdGraphSchema_K2::PC_Int);

		int32 RowY = 0;

		// 1) C++ -> BP（FunctionName 模式）目标 CustomEvents
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("OnCppFuncPrimitives"),
				{ { TEXT("P0"), BoolT }, { TEXT("P1"), IntT }, { TEXT("P2"), Int64T }, { TEXT("P3"), DoubleT },
				  { TEXT("P4"), StrT }, { TEXT("P5"), NameT }, { TEXT("P6"), TextT } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("FuncPrimCount"), 380, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("bOutFuncBool"), Ev->FindPinChecked(TEXT("P0")), 660, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncInt"), Ev->FindPinChecked(TEXT("P1")), 920, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncInt64"), Ev->FindPinChecked(TEXT("P2")), 1180, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncDouble"), Ev->FindPinChecked(TEXT("P3")), 1440, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncStr"), Ev->FindPinChecked(TEXT("P4")), 1700, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncName"), Ev->FindPinChecked(TEXT("P5")), 1960, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncText"), Ev->FindPinChecked(TEXT("P6")), 2220, RowY);
			RowY += 260;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("OnCppFuncComplex"),
				{ { TEXT("P0"), VecT }, { TEXT("P1"), EnumT }, { TEXT("P2"), ComplexST }, { TEXT("P3"), TestObjT },
				  { TEXT("P4"), IntArrT }, { TEXT("P5"), StrSetT }, { TEXT("P6"), StrIntMapT } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("FuncComplexCount"), 380, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncVec"), Ev->FindPinChecked(TEXT("P0")), 660, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncEnum"), Ev->FindPinChecked(TEXT("P1")), 920, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncComplexStruct"), Ev->FindPinChecked(TEXT("P2")), 1180, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncObj"), Ev->FindPinChecked(TEXT("P3")), 1440, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncIntArray"), Ev->FindPinChecked(TEXT("P4")), 1700, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncStrSet"), Ev->FindPinChecked(TEXT("P5")), 1960, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncStrIntMap"), Ev->FindPinChecked(TEXT("P6")), 2220, RowY);
			RowY += 260;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("OnCppFuncTag"), { { TEXT("P0"), IntT }, { TEXT("P1"), StrT } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("FuncTagCount"), 380, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncTagInt"), Ev->FindPinChecked(TEXT("P0")), 660, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncTagStr"), Ev->FindPinChecked(TEXT("P1")), 940, RowY);
			RowY += 220;
		}
		{
			auto* Ev = SpawnCustomEvent(Graph, TEXT("OnCppFuncPinned"), { { TEXT("P0"), StrT }, { TEXT("P1"), SimpleST } }, 0, RowY);
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, Ev->GetThenPin(), TEXT("FuncPinnedCount"), 380, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncPinnedStr"), Ev->FindPinChecked(TEXT("P0")), 660, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutFuncPinnedStruct"), Ev->FindPinChecked(TEXT("P1")), 940, RowY);
			RowY += 220;
		}

		// 2) C++ -> BP（Delegate 模式）目标 CustomEvents
		auto* EvDelFloat = SpawnCustomEvent(Graph, TEXT("OnCppDelFloat"), { { TEXT("Value"), DoubleT } }, 0, RowY);
		{
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, EvDelFloat->GetThenPin(), TEXT("DelFloatToDoubleCount"), 380, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutDelDoubleFromFloat"), EvDelFloat->FindPinChecked(TEXT("Value")), 680, RowY);
			RowY += 200;
		}

		auto* EvDelEnum = SpawnCustomEvent(Graph, TEXT("OnCppDelEnum"), { { TEXT("Value"), ByteT } }, 0, RowY);
		{
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, EvDelEnum->GetThenPin(), TEXT("DelEnumToByteCount"), 380, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutDelByteFromEnum"), EvDelEnum->FindPinChecked(TEXT("Value")), 680, RowY);
			RowY += 200;
		}

		auto* EvDelContainers = SpawnCustomEvent(Graph, TEXT("OnCppDelContainers"),
			{ { TEXT("Value"), StructArrT }, { TEXT("Value1"), IntSetT }, { TEXT("Value2"), StrIntMapT } }, 0, RowY);
		{
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, EvDelContainers->GetThenPin(), TEXT("DelContainersCount"), 380, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutDelStructArray"), EvDelContainers->FindPinChecked(TEXT("Value")), 680, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutDelIntSet"), EvDelContainers->FindPinChecked(TEXT("Value1")), 980, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutDelStrIntMap"), EvDelContainers->FindPinChecked(TEXT("Value2")), 1280, RowY);
			RowY += 220;
		}

		auto* EvDelPinned = SpawnCustomEvent(Graph, TEXT("OnCppDelPinned"), { { TEXT("Value"), StrT }, { TEXT("Value1"), IntT } }, 0, RowY);
		{
			UEdGraphPin* Exec = AppendIncrementIntVar(Graph, EvDelPinned->GetThenPin(), TEXT("DelPinnedCount"), 380, RowY);
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutDelPinnedStr"), EvDelPinned->FindPinChecked(TEXT("Value")), 680, RowY);
			AppendSetVarFromPin(Graph, Exec, TEXT("OutDelPinnedInt"), EvDelPinned->FindPinChecked(TEXT("Value1")), 980, RowY);
			RowY += 220;
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);

		// 3) 注册常规 C++ -> BP 监听
		{
			auto* Entry = SpawnImplementableEvent(Graph, UGESBPCrossLayerTestBase::StaticClass(), TEXT("BP_RegisterCppToBPListeners"), 0, RowY);
			UEdGraphPin* Exec = Entry->GetThenPin();
			int32 X = 350;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("Cross.CppToBP.Func.Primitives"), TEXT("OnCppFuncPrimitives"), X, RowY); X += 340;
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("Cross.CppToBP.Func.Complex"), TEXT("OnCppFuncComplex"), X, RowY); X += 340;
			Exec = AppendAddListenerFunc(Graph, Exec, true, TEXT("GESTest.Cross.CppToBP.Tag"), TEXT("OnCppFuncTag"), X, RowY); X += 340;
			Exec = AppendAddListenerDelegate(Graph, Exec, false, TEXT("Cross.CppToBP.Del.FloatToDouble"), { DoubleT }, EvDelFloat, X, RowY); X += 340;
			Exec = AppendAddListenerDelegate(Graph, Exec, false, TEXT("Cross.CppToBP.Del.EnumToByte"), { ByteT }, EvDelEnum, X, RowY); X += 340;
			AppendAddListenerDelegate(Graph, Exec, false, TEXT("Cross.CppToBP.Del.Containers"), { StructArrT, IntSetT, StrIntMapT }, EvDelContainers, X, RowY);
			RowY += 300;
		}

		// 4) 注册后加入的 Pinned 监听（FunctionName + Delegate）
		{
			auto* Entry = SpawnImplementableEvent(Graph, UGESBPCrossLayerTestBase::StaticClass(), TEXT("BP_RegisterLatePinnedFromCppListeners"), 0, RowY);
			UEdGraphPin* Exec = Entry->GetThenPin();
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("Cross.CppToBP.Func.Pinned"), TEXT("OnCppFuncPinned"), 350, RowY);
			AppendAddListenerDelegate(Graph, Exec, false, TEXT("Cross.CppToBP.Del.Pinned"), { StrT, IntT }, EvDelPinned, 700, RowY);
			RowY += 260;
		}

		// 5) 在 FGameEventTypeManager 中预先注册 BP -> C++ 事件签名，以便 SendEvent 节点自动展开准确的参数引脚
		FGameEventTypeManager* TypeMgr = FGameEventTypeManager::Get();
		TypeMgr->RegisterEventType(TEXT("Cross.BPToCpp.NoParam"), FEventTypeInfo());
		TypeMgr->RegisterEventType(TEXT("Cross.BPToCpp.Primitives"), FEventTypeInfo({
			FEventParameterInfo(BoolT), FEventParameterInfo(IntT), FEventParameterInfo(Int64T), FEventParameterInfo(DoubleT),
			FEventParameterInfo(StrT), FEventParameterInfo(NameT), FEventParameterInfo(VecT), FEventParameterInfo(SimpleST)
		}));
		TypeMgr->RegisterEventType(TEXT("Cross.BPToCpp.Containers"), FEventTypeInfo({
			FEventParameterInfo(IntArrT), FEventParameterInfo(StrSetT), FEventParameterInfo(StrIntMapT)
		}));
		TypeMgr->RegisterEventType(TEXT("Cross.BPToCpp.ObjectAndEnum"), FEventTypeInfo({
			FEventParameterInfo(TestObjT), FEventParameterInfo(EnumT), FEventParameterInfo(ComplexST)
		}));
		TypeMgr->RegisterEventType(TEXT("GESTest.Cross.BPToCpp.Tag"), FEventTypeInfo({
			FEventParameterInfo(IntT), FEventParameterInfo(StrT)
		}));
		TypeMgr->RegisterEventType(TEXT("Cross.BPToCpp.Pinned"), FEventTypeInfo({
			FEventParameterInfo(StrT), FEventParameterInfo(IntArrT)
		}));

		// 6) 实现 BP_SendEventsToCpp & BP_SendPinnedEventToCpp
		{
			auto* Entry = SpawnImplementableEvent(Graph, UGESBPCrossLayerTestBase::StaticClass(), TEXT("BP_SendEventsToCpp"), 0, RowY);
			UEdGraphPin* Exec = Entry->GetThenPin();
			int32 X = 350;

			Exec = AppendSendEvent(Graph, Exec, false, TEXT("Cross.BPToCpp.NoParam"), false, {}, {}, X, RowY); X += 320;
			Exec = AppendSendEvent(Graph, Exec, false, TEXT("Cross.BPToCpp.Primitives"), false,
				{ SpawnSelfVarGet(Graph, TEXT("bSendBool"), X - 120, RowY + 150),
				  SpawnSelfVarGet(Graph, TEXT("SendInt"), X - 120, RowY + 190),
				  SpawnSelfVarGet(Graph, TEXT("SendInt64"), X - 120, RowY + 230),
				  SpawnSelfVarGet(Graph, TEXT("SendDouble"), X - 120, RowY + 270),
				  SpawnSelfVarGet(Graph, TEXT("SendString"), X - 120, RowY + 310),
				  SpawnSelfVarGet(Graph, TEXT("SendName"), X - 120, RowY + 350),
				  SpawnSelfVarGet(Graph, TEXT("SendVector"), X - 120, RowY + 390),
				  SpawnSelfVarGet(Graph, TEXT("SendSimpleStruct"), X - 120, RowY + 430) },
				{}, X, RowY); X += 380;

			Exec = AppendSendEvent(Graph, Exec, false, TEXT("Cross.BPToCpp.Containers"), false,
				{ SpawnSelfVarGet(Graph, TEXT("SendIntArray"), X - 120, RowY + 150),
				  SpawnSelfVarGet(Graph, TEXT("SendStringSet"), X - 120, RowY + 200),
				  SpawnSelfVarGet(Graph, TEXT("SendStringIntMap"), X - 120, RowY + 250) },
				{}, X, RowY); X += 360;

			Exec = AppendSendEvent(Graph, Exec, false, TEXT("Cross.BPToCpp.ObjectAndEnum"), false,
				{ SpawnSelfVarGet(Graph, TEXT("SendObject"), X - 120, RowY + 150),
				  SpawnSelfVarGet(Graph, TEXT("SendEnum"), X - 120, RowY + 200),
				  SpawnSelfVarGet(Graph, TEXT("SendComplexStruct"), X - 120, RowY + 250) },
				{}, X, RowY); X += 360;

			AppendSendEvent(Graph, Exec, true, TEXT("GESTest.Cross.BPToCpp.Tag"), false,
				{ SpawnSelfVarGet(Graph, TEXT("SendInt"), X - 120, RowY + 150),
				  SpawnSelfVarGet(Graph, TEXT("SendString"), X - 120, RowY + 200) },
				{}, X, RowY);
			RowY += 520;
		}

		{
			auto* Entry = SpawnImplementableEvent(Graph, UGESBPCrossLayerTestBase::StaticClass(), TEXT("BP_SendPinnedEventToCpp"), 0, RowY);
			AppendSendEvent(Graph, Entry->GetThenPin(), false, TEXT("Cross.BPToCpp.Pinned"), true,
				{ SpawnSelfVarGet(Graph, TEXT("SendString"), 200, RowY + 140),
				  SpawnSelfVarGet(Graph, TEXT("SendIntArray"), 200, RowY + 190) },
				{}, 380, RowY);
			RowY += 260;

			auto* RemAll = SpawnImplementableEvent(Graph, UGESBPCrossLayerTestBase::StaticClass(), TEXT("BP_RemoveAllListeners"), 0, RowY);
			auto* RemAllNode = SpawnNode<UK2Node_RemoveAllListenersForReceiver>(Graph, 380, RowY);
			RemAll->GetThenPin()->MakeLinkTo(RemAllNode->GetExecPin());
		}

		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, BP);
		return BP;
	}

	/** 创建并保存测试控制台 UMG 蓝图 WBP_GameEventTestHUD */
	UBlueprint* BuildHUDWidgetBlueprint()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/UI/WBP_GameEventTestHUD");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* WidgetBP = FKismetEditorUtilities::CreateBlueprint(
			UGESTestWidget::StaticClass(),
			Pkg,
			TEXT("WBP_GameEventTestHUD"),
			BPTYPE_Normal,
			UWidgetBlueprint::StaticClass(),
			UWidgetBlueprintGeneratedClass::StaticClass());
		if (!CompileAndVerifyBlueprint(WidgetBP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, WidgetBP);
		return WidgetBP;
	}

	/** 创建并保存支持动态变色与自发光闪烁的 M_ShowcaseSurface 演示材质 */
	UMaterial* BuildShowcaseMaterial()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Materials/M_ShowcaseSurface");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UMaterial* Mat = NewObject<UMaterial>(Pkg, TEXT("M_ShowcaseSurface"), RF_Public | RF_Standalone);

		UMaterialExpressionVectorParameter* BaseColorParam = NewObject<UMaterialExpressionVectorParameter>(Mat);
		BaseColorParam->ParameterName = TEXT("BaseColor");
		BaseColorParam->DefaultValue = FLinearColor(0.20f, 0.45f, 0.85f, 1.0f);

		UMaterialExpressionVectorParameter* EmissiveColorParam = NewObject<UMaterialExpressionVectorParameter>(Mat);
		EmissiveColorParam->ParameterName = TEXT("EmissiveColor");
		EmissiveColorParam->DefaultValue = FLinearColor(0.20f, 0.45f, 0.85f, 1.0f);

		UMaterialExpressionScalarParameter* EmissiveStrengthParam = NewObject<UMaterialExpressionScalarParameter>(Mat);
		EmissiveStrengthParam->ParameterName = TEXT("EmissiveStrength");
		EmissiveStrengthParam->DefaultValue = 0.35f;

		UMaterialExpressionMultiply* EmissiveMul = NewObject<UMaterialExpressionMultiply>(Mat);
		EmissiveMul->A.Expression = EmissiveColorParam;
		EmissiveMul->B.Expression = EmissiveStrengthParam;

		UMaterialExpressionScalarParameter* RoughnessParam = NewObject<UMaterialExpressionScalarParameter>(Mat);
		RoughnessParam->ParameterName = TEXT("Roughness");
		RoughnessParam->DefaultValue = 0.32f;

		UMaterialEditorOnlyData* EditorData = Mat->GetEditorOnlyData();
		EditorData->ExpressionCollection.AddExpression(BaseColorParam);
		EditorData->ExpressionCollection.AddExpression(EmissiveColorParam);
		EditorData->ExpressionCollection.AddExpression(EmissiveStrengthParam);
		EditorData->ExpressionCollection.AddExpression(EmissiveMul);
		EditorData->ExpressionCollection.AddExpression(RoughnessParam);

		EditorData->BaseColor.Expression = BaseColorParam;
		EditorData->EmissiveColor.Expression = EmissiveMul;
		EditorData->Roughness.Expression = RoughnessParam;

		Mat->PreEditChange(nullptr);
		Mat->PostEditChange();

		SaveAssetPackage(Pkg, Mat);
		return Mat;
	}

	/** 创建暗色展厅地板与背景墙材质实例 MI_ShowcaseStageDark */
	UMaterialInstanceConstant* BuildShowcaseStageDarkMaterial(UMaterial* ParentMat)
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Materials/MI_ShowcaseStageDark");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UMaterialInstanceConstant* MIC = NewObject<UMaterialInstanceConstant>(Pkg, TEXT("MI_ShowcaseStageDark"), RF_Public | RF_Standalone);
		MIC->SetParentEditorOnly(ParentMat);
		MIC->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColor")), FLinearColor(0.055f, 0.068f, 0.095f, 1.0f));
		MIC->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EmissiveColor")), FLinearColor::Black);
		MIC->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EmissiveStrength")), 0.0f);
		MIC->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Roughness")), 0.78f);
		MIC->PreEditChange(nullptr);
		MIC->PostEditChange();
		SaveAssetPackage(Pkg, MIC);
		return MIC;
	}

	/** 辅助：在事件链上追加调用 AGESShowcaseK2BoothActor::NotifyK2VisualEvent 节点 */
	UEdGraphPin* AppendNotifyK2Visual(
		UEdGraph* Graph,
		UEdGraphPin* PrevExec,
		const FString& ModeLabel,
		UEdGraphPin* SummarySourcePin,
		const FString& SummaryLiteral,
		const FLinearColor& FlashColor,
		int32 PosX,
		int32 PosY)
	{
		UK2Node_CallFunction* CallNode = SpawnNode<UK2Node_CallFunction>(Graph, PosX, PosY);
		CallNode->FunctionReference.SetExternalMember(
			GET_FUNCTION_NAME_CHECKED(AGESShowcaseK2BoothActor, NotifyK2VisualEvent),
			AGESShowcaseK2BoothActor::StaticClass());
		CallNode->AllocateDefaultPins();

		PrevExec->MakeLinkTo(CallNode->GetExecPin());
		CallNode->FindPinChecked(TEXT("ModeLabel"))->DefaultValue = ModeLabel;
		if (SummarySourcePin)
		{
			SummarySourcePin->MakeLinkTo(CallNode->FindPinChecked(TEXT("PayloadSummary")));
		}
		else
		{
			CallNode->FindPinChecked(TEXT("PayloadSummary"))->DefaultValue = SummaryLiteral;
		}
		CallNode->FindPinChecked(TEXT("FlashColor"))->DefaultValue = FString::Printf(
			TEXT("(R=%f,G=%f,B=%f,A=1.0)"), FlashColor.R, FlashColor.G, FlashColor.B);
		return CallNode->GetThenPin();
	}

	/** 创建并保存 5 号展台教学示例蓝图 BP_Showcase_K2Nodes（使用真实 GameEventNode K2 节点驱动 3D 变色与弹跳） */
	UBlueprint* BuildK2ShowcaseBoothBlueprint(UMaterialInterface* ShowcaseMat)
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_Showcase_K2Nodes");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			AGESShowcaseK2BoothActor::StaticClass(), Pkg, TEXT("BP_Showcase_K2Nodes"), BPTYPE_Normal);
		UEdGraph* Graph = BP->UbergraphPages[0];

		const FEdGraphPinType IntT = MakePinType(UEdGraphSchema_K2::PC_Int);
		const FEdGraphPinType StrT = MakePinType(UEdGraphSchema_K2::PC_String);
		const FEdGraphPinType VecT = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get());
		const FEdGraphPinType SimpleST = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, FGESSimpleStruct::StaticStruct());

		int32 RowY = 0;

		// 1) 回调自定义事件：FunctionName 多参 / Delegate 模式 / Tag+字面量
		{
			auto* EvFunc = SpawnCustomEvent(Graph, TEXT("OnShowcaseK2Func"),
				{ { TEXT("Seq"), IntT }, { TEXT("Msg"), StrT }, { TEXT("Data"), SimpleST } }, 0, RowY);
			AppendNotifyK2Visual(Graph, EvFunc->GetThenPin(), TEXT("K2 FunctionName"), EvFunc->FindPinChecked(TEXT("Msg")),
				TEXT(""), FLinearColor(0.18f, 0.90f, 0.45f, 1.0f), 420, RowY);
			RowY += 240;
		}

		auto* EvDel = SpawnCustomEvent(Graph, TEXT("OnShowcaseK2Delegate"),
			{ { TEXT("Value"), StrT }, { TEXT("Value1"), VecT } }, 0, RowY);
		{
			AppendNotifyK2Visual(Graph, EvDel->GetThenPin(), TEXT("K2 Delegate"), EvDel->FindPinChecked(TEXT("Value")),
				TEXT(""), FLinearColor(0.72f, 0.32f, 0.98f, 1.0f), 420, RowY);
			RowY += 240;
		}

		{
			auto* EvTag = SpawnCustomEvent(Graph, TEXT("OnShowcaseK2TagLiteral"),
				{ { TEXT("Code"), IntT }, { TEXT("LiteralText"), StrT } }, 0, RowY);
			AppendNotifyK2Visual(Graph, EvTag->GetThenPin(), TEXT("K2 Tag & Literal"), EvTag->FindPinChecked(TEXT("LiteralText")),
				TEXT(""), FLinearColor(0.14f, 0.85f, 0.95f, 1.0f), 420, RowY);
			RowY += 240;
		}

		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);

		// 2) BP_DemoRegisterListeners：注册 3 个真实 AddListener K2 节点
		{
			auto* Entry = SpawnImplementableEvent(Graph, AGESShowcaseK2BoothActor::StaticClass(), TEXT("BP_DemoRegisterListeners"), 0, RowY);
			UEdGraphPin* Exec = Entry->GetThenPin();
			Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("Showcase.K2.FuncMulti"), TEXT("OnShowcaseK2Func"), 360, RowY);
			Exec = AppendAddListenerDelegate(Graph, Exec, false, TEXT("Showcase.K2.Delegate"), { StrT, VecT }, EvDel, 760, RowY);
			AppendAddListenerFunc(Graph, Exec, true, TEXT("GESTest.Payload.Beta"), TEXT("OnShowcaseK2TagLiteral"), 1180, RowY);
			RowY += 320;
		}

		// 3) BP_DemoSendFuncModeMultiParam：发送 3 参 FunctionName 事件
		{
			auto* Entry = SpawnImplementableEvent(Graph, AGESShowcaseK2BoothActor::StaticClass(), TEXT("BP_DemoSendFuncModeMultiParam"), 0, RowY);
			AppendSendEvent(Graph, Entry->GetThenPin(), false, TEXT("Showcase.K2.FuncMulti"), false,
				{ SpawnSelfVarGet(Graph, TEXT("DemoSequence"), 180, RowY + 120),
				  SpawnSelfVarGet(Graph, TEXT("DemoInputText"), 180, RowY + 170),
				  SpawnSelfVarGet(Graph, TEXT("DemoInputStruct"), 180, RowY + 220) },
				{}, 420, RowY);
			RowY += 320;
		}

		// 4) BP_DemoSendDelegateMode：发送 Delegate 事件
		{
			auto* Entry = SpawnImplementableEvent(Graph, AGESShowcaseK2BoothActor::StaticClass(), TEXT("BP_DemoSendDelegateMode"), 0, RowY);
			AppendSendEvent(Graph, Entry->GetThenPin(), false, TEXT("Showcase.K2.Delegate"), false,
				{ SpawnSelfVarGet(Graph, TEXT("DemoInputText"), 180, RowY + 120),
				  SpawnSelfVarGet(Graph, TEXT("DemoInputVector"), 180, RowY + 170) },
				{}, 420, RowY);
			RowY += 280;
		}

		// 5) BP_DemoSendTagAndLiteral：TagBased + 未连线字面量展开
		{
			auto* Entry = SpawnImplementableEvent(Graph, AGESShowcaseK2BoothActor::StaticClass(), TEXT("BP_DemoSendTagAndLiteral"), 0, RowY);
			AppendSendEvent(Graph, Entry->GetThenPin(), true, TEXT("GESTest.Payload.Beta"), false,
				{}, { TEXT("2026"), TEXT("Tag+Literal Direct From K2Node!") }, 420, RowY);
			RowY += 280;
		}

		// 6) BP_DemoQueryAndReport：HasEvent + GetEventListenerCount 纯节点实时查询并上报真实字段
		{
			auto* Entry = SpawnImplementableEvent(Graph, AGESShowcaseK2BoothActor::StaticClass(), TEXT("BP_DemoQueryAndReport"), 0, RowY);
			UEdGraphPin* Exec = Entry->GetThenPin();

			auto* HasNode = SpawnNode<UK2Node_HasEvent>(Graph, 280, RowY + 150);
			ConfigureEventId(HasNode, false, TEXT("Showcase.K2.FuncMulti"));
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("bLastHasEvent"), HasNode->FindPinChecked(TEXT("ReturnValue")), 460, RowY);

			auto* CntNode = SpawnNode<UK2Node_GetEventListenerCount>(Graph, 700, RowY + 150);
			ConfigureEventId(CntNode, false, TEXT("Showcase.K2.FuncMulti"));
			Exec = AppendSetVarFromPin(Graph, Exec, TEXT("LastListenerCount"), CntNode->FindPinChecked(TEXT("ReturnValue")), 880, RowY);

			UK2Node_CallFunction* ReportNode = SpawnNode<UK2Node_CallFunction>(Graph, 1180, RowY);
			ReportNode->FunctionReference.SetExternalMember(
				GET_FUNCTION_NAME_CHECKED(AGESShowcaseK2BoothActor, NotifyK2QueryResult),
				AGESShowcaseK2BoothActor::StaticClass());
			ReportNode->AllocateDefaultPins();
			Exec->MakeLinkTo(ReportNode->GetExecPin());
			RowY += 300;
		}

		// 7) BP_DemoUnregisterAll：RemoveAllListenersForReceiver 节点
		{
			auto* Entry = SpawnImplementableEvent(Graph, AGESShowcaseK2BoothActor::StaticClass(), TEXT("BP_DemoUnregisterAll"), 0, RowY);
			auto* RemAll = SpawnNode<UK2Node_RemoveAllListenersForReceiver>(Graph, 360, RowY);
			Entry->GetThenPin()->MakeLinkTo(RemAll->GetExecPin());
		}

		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		if (AGESShowcaseK2BoothActor* CDO = BP->GeneratedClass ? Cast<AGESShowcaseK2BoothActor>(BP->GeneratedClass->GetDefaultObject()) : nullptr)
		{
			CDO->ShowcaseMaterial = ShowcaseMat;
		}
		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, BP);
		return BP;
	}

	/** 构建跨多蓝图监听端 B（BP_EventTest_MultiBP_ListenerB）：Delegate 模式同时监听 Broadcast / Relay / Pinned */
	UBlueprint* BuildMultiBPListenerBBlueprint()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_EventTest_MultiBP_ListenerB");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			UGESBPMultiListenerTestBase::StaticClass(), Pkg, TEXT("BP_EventTest_MultiBP_ListenerB"),
			BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (!BP)
		{
			return nullptr;
		}

		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
		UClass* ParentCls = UGESBPMultiListenerTestBase::StaticClass();

		const FEdGraphPinType IntType = MakePinType(UEdGraphSchema_K2::PC_Int);
		const FEdGraphPinType StrType = MakePinType(UEdGraphSchema_K2::PC_String);
		const FEdGraphPinType VecType = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get());
		const FEdGraphPinType IntArrType = MakePinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Array);

		// 1) Delegate 回调：接收 MultiBP.Broadcast（与 ListenerA FunctionName 同时接收同一事件）
		UK2Node_CustomEvent* BroadcastEvt = SpawnCustomEvent(Graph, TEXT("OnDelMultiBPBroadcast"),
			{ { TEXT("Value"), IntType }, { TEXT("Value1"), StrType }, { TEXT("Value2"), VecType }, { TEXT("Value3"), IntArrType } },
			0, 0);
		UEdGraphPin* Exec = BroadcastEvt->GetThenPin();
		Exec = AppendIncrementIntVar(Graph, Exec, TEXT("BroadcastCount"), 320, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutInt"), BroadcastEvt->FindPinChecked(TEXT("Value")), 580, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutMsg"), BroadcastEvt->FindPinChecked(TEXT("Value1")), 820, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutVec"), BroadcastEvt->FindPinChecked(TEXT("Value2")), 1060, 0);
		AppendSetVarFromPin(Graph, Exec, TEXT("OutArr"), BroadcastEvt->FindPinChecked(TEXT("Value3")), 1300, 0);

		// 2) Delegate 回调：接收由 ListenerA 链式转发的 MultiBP.Relay
		UK2Node_CustomEvent* RelayEvt = SpawnCustomEvent(Graph, TEXT("OnDelMultiBPRelay"),
			{ { TEXT("Value"), StrType }, { TEXT("Value1"), IntType } }, 0, 260);
		Exec = RelayEvt->GetThenPin();
		Exec = AppendIncrementIntVar(Graph, Exec, TEXT("RelayCount"), 320, 260);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutRelayMsg"), RelayEvt->FindPinChecked(TEXT("Value")), 580, 260);
		AppendSetVarFromPin(Graph, Exec, TEXT("OutRelaySeq"), RelayEvt->FindPinChecked(TEXT("Value1")), 820, 260);

		// 3) Delegate 回调：晚到接收跨蓝图 Pinned 事件
		UK2Node_CustomEvent* PinnedEvt = SpawnCustomEvent(Graph, TEXT("OnDelMultiBPPinned"),
			{ { TEXT("Value"), StrType } }, 0, 520);
		Exec = PinnedEvt->GetThenPin();
		Exec = AppendIncrementIntVar(Graph, Exec, TEXT("PinnedCount"), 320, 520);
		AppendSetVarFromPin(Graph, Exec, TEXT("OutPinnedMsg"), PinnedEvt->FindPinChecked(TEXT("Value")), 580, 520);

		FKismetEditorUtilities::CompileBlueprint(BP);

		// 4) 注册监听入口
		UK2Node_Event* RegEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_RegisterMultiBPListeners"), 0, 820);
		Exec = RegEvt->GetThenPin();
		Exec = AppendAddListenerDelegate(Graph, Exec, false, TEXT("MultiBP.Broadcast"),
			{ IntType, StrType, VecType, IntArrType }, BroadcastEvt, 320, 820);
		AppendAddListenerDelegate(Graph, Exec, false, TEXT("MultiBP.Relay"),
			{ StrType, IntType }, RelayEvt, 760, 820);

		UK2Node_Event* LatePinEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_RegisterLatePinnedListener"), 0, 1120);
		AppendAddListenerDelegate(Graph, LatePinEvt->GetThenPin(), false, TEXT("MultiBP.Pinned"),
			{ StrType }, PinnedEvt, 320, 1120);

		UK2Node_Event* RemAllEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_RemoveAllListeners"), 0, 1380);
		UK2Node_RemoveAllListenersForReceiver* RemAllNode = SpawnNode<UK2Node_RemoveAllListenersForReceiver>(Graph, 320, 1380);
		RemAllEvt->GetThenPin()->MakeLinkTo(RemAllNode->GetExecPin());

		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, BP);
		return BP;
	}

	/** 构建跨多蓝图监听端 A（BP_EventTest_MultiBP_ListenerA）：FunctionName 模式监听 Broadcast，并可链式发送 MultiBP.Relay */
	UBlueprint* BuildMultiBPListenerABlueprint()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_EventTest_MultiBP_ListenerA");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			UGESBPMultiListenerTestBase::StaticClass(), Pkg, TEXT("BP_EventTest_MultiBP_ListenerA"),
			BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (!BP)
		{
			return nullptr;
		}

		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
		UClass* ParentCls = UGESBPMultiListenerTestBase::StaticClass();

		const FEdGraphPinType IntType = MakePinType(UEdGraphSchema_K2::PC_Int);
		const FEdGraphPinType StrType = MakePinType(UEdGraphSchema_K2::PC_String);
		const FEdGraphPinType VecType = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get());
		const FEdGraphPinType IntArrType = MakePinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Array);

		// 1) FunctionName 回调：接收 MultiBP.Broadcast，若开启 bEnableRelayOnReceive 则跨蓝图链式转发 MultiBP.Relay
		UK2Node_CustomEvent* BroadcastEvt = SpawnCustomEvent(Graph, TEXT("OnFuncMultiBPBroadcast"),
			{ { TEXT("V0"), IntType }, { TEXT("V1"), StrType }, { TEXT("V2"), VecType }, { TEXT("V3"), IntArrType } },
			0, 0);
		UEdGraphPin* Exec = BroadcastEvt->GetThenPin();
		Exec = AppendIncrementIntVar(Graph, Exec, TEXT("BroadcastCount"), 320, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutInt"), BroadcastEvt->FindPinChecked(TEXT("V0")), 580, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutMsg"), BroadcastEvt->FindPinChecked(TEXT("V1")), 820, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutVec"), BroadcastEvt->FindPinChecked(TEXT("V2")), 1060, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutArr"), BroadcastEvt->FindPinChecked(TEXT("V3")), 1300, 0);

		UK2Node_IfThenElse* BranchNode = SpawnNode<UK2Node_IfThenElse>(Graph, 1560, 0);
		Exec->MakeLinkTo(BranchNode->GetExecPin());
		SpawnSelfVarGet(Graph, TEXT("bEnableRelayOnReceive"), 1340, 120)->MakeLinkTo(BranchNode->GetConditionPin());

		AppendSendEvent(Graph, BranchNode->GetThenPin(), false, TEXT("MultiBP.Relay"), false,
			{ SpawnSelfVarGet(Graph, TEXT("RelayPayloadPrefix"), 1680, 180), SpawnSelfVarGet(Graph, TEXT("OutInt"), 1680, 240) },
			{}, 1920, 0);

		FKismetEditorUtilities::CompileBlueprint(BP);

		// 2) 注册 FunctionName 监听与移除监听
		UK2Node_Event* RegEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_RegisterMultiBPListeners"), 0, 380);
		AppendAddListenerFunc(Graph, RegEvt->GetThenPin(), false, TEXT("MultiBP.Broadcast"), TEXT("OnFuncMultiBPBroadcast"), 320, 380);

		UK2Node_Event* RemAllEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_RemoveAllListeners"), 0, 620);
		UK2Node_RemoveAllListenersForReceiver* RemAllNode = SpawnNode<UK2Node_RemoveAllListenersForReceiver>(Graph, 320, 620);
		RemAllEvt->GetThenPin()->MakeLinkTo(RemAllNode->GetExecPin());

		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, BP);
		return BP;
	}

	/** 构建跨多蓝图监听端 C（BP_EventTest_MultiBP_ListenerC）：第 3 个独立监听蓝图，混用 FunctionName（Broadcast）与 Delegate（Relay/Pinned） */
	UBlueprint* BuildMultiBPListenerCBlueprint()
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_EventTest_MultiBP_ListenerC");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			UGESBPMultiListenerTestBase::StaticClass(), Pkg, TEXT("BP_EventTest_MultiBP_ListenerC"),
			BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (!BP)
		{
			return nullptr;
		}

		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
		UClass* ParentCls = UGESBPMultiListenerTestBase::StaticClass();

		const FEdGraphPinType IntType = MakePinType(UEdGraphSchema_K2::PC_Int);
		const FEdGraphPinType StrType = MakePinType(UEdGraphSchema_K2::PC_String);
		const FEdGraphPinType VecType = MakePinType(UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FVector>::Get());
		const FEdGraphPinType IntArrType = MakePinType(UEdGraphSchema_K2::PC_Int, NAME_None, nullptr, EPinContainerType::Array);

		UK2Node_CustomEvent* BroadcastEvt = SpawnCustomEvent(Graph, TEXT("OnFuncMultiBPBroadcastC"),
			{ { TEXT("C0"), IntType }, { TEXT("C1"), StrType }, { TEXT("C2"), VecType }, { TEXT("C3"), IntArrType } },
			0, 0);
		UEdGraphPin* Exec = BroadcastEvt->GetThenPin();
		Exec = AppendIncrementIntVar(Graph, Exec, TEXT("BroadcastCount"), 320, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutInt"), BroadcastEvt->FindPinChecked(TEXT("C0")), 580, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutMsg"), BroadcastEvt->FindPinChecked(TEXT("C1")), 820, 0);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutVec"), BroadcastEvt->FindPinChecked(TEXT("C2")), 1060, 0);
		AppendSetVarFromPin(Graph, Exec, TEXT("OutArr"), BroadcastEvt->FindPinChecked(TEXT("C3")), 1300, 0);

		UK2Node_CustomEvent* RelayEvt = SpawnCustomEvent(Graph, TEXT("OnDelMultiBPRelayC"),
			{ { TEXT("Value"), StrType }, { TEXT("Value1"), IntType } }, 0, 260);
		Exec = RelayEvt->GetThenPin();
		Exec = AppendIncrementIntVar(Graph, Exec, TEXT("RelayCount"), 320, 260);
		Exec = AppendSetVarFromPin(Graph, Exec, TEXT("OutRelayMsg"), RelayEvt->FindPinChecked(TEXT("Value")), 580, 260);
		AppendSetVarFromPin(Graph, Exec, TEXT("OutRelaySeq"), RelayEvt->FindPinChecked(TEXT("Value1")), 820, 260);

		UK2Node_CustomEvent* PinnedEvt = SpawnCustomEvent(Graph, TEXT("OnDelMultiBPPinnedC"),
			{ { TEXT("Value"), StrType } }, 0, 520);
		Exec = PinnedEvt->GetThenPin();
		Exec = AppendIncrementIntVar(Graph, Exec, TEXT("PinnedCount"), 320, 520);
		AppendSetVarFromPin(Graph, Exec, TEXT("OutPinnedMsg"), PinnedEvt->FindPinChecked(TEXT("Value")), 580, 520);

		FKismetEditorUtilities::CompileBlueprint(BP);

		UK2Node_Event* RegEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_RegisterMultiBPListeners"), 0, 820);
		Exec = RegEvt->GetThenPin();
		Exec = AppendAddListenerFunc(Graph, Exec, false, TEXT("MultiBP.Broadcast"), TEXT("OnFuncMultiBPBroadcastC"), 320, 820);
		AppendAddListenerDelegate(Graph, Exec, false, TEXT("MultiBP.Relay"), { StrType, IntType }, RelayEvt, 760, 820);

		UK2Node_Event* LatePinEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_RegisterLatePinnedListener"), 0, 1120);
		AppendAddListenerDelegate(Graph, LatePinEvt->GetThenPin(), false, TEXT("MultiBP.Pinned"), { StrType }, PinnedEvt, 320, 1120);

		UK2Node_Event* RemAllEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_RemoveAllListeners"), 0, 1380);
		UK2Node_RemoveAllListenersForReceiver* RemAllNode = SpawnNode<UK2Node_RemoveAllListenersForReceiver>(Graph, 320, 1380);
		RemAllEvt->GetThenPin()->MakeLinkTo(RemAllNode->GetExecPin());

		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, BP);
		return BP;
	}

	/** 构建跨多蓝图独立发送端 D（BP_EventTest_MultiBP_Sender）：清空内存缓存后仅凭 A/B/C 的 AssetRegistry 标签恢复签名，验证零本地 AddListener 跨蓝图编译 */
	UBlueprint* BuildMultiBPSenderBlueprint(UBlueprint* ListenerABP, UBlueprint* ListenerBBP, UBlueprint* ListenerCBP)
	{
		// 实测跨蓝图节点持久化缓存恢复链路：提取 A/B/C 的 AssetRegistry 标签 -> 清空内存缓存 -> 仅用标签恢复 -> 构造 Sender D 节点
		TMap<FString, FEventTypeInfo> RestoredFromTags;
		auto GatherTagsFromBP = [&RestoredFromTags](const UBlueprint* SourceBP)
		{
			if (!SourceBP)
			{
				return;
			}
			FAssetRegistryTagsContextData TagData(SourceBP, EAssetRegistryTagsCaller::SavePackage);
			FAssetRegistryTagsContext Context(TagData);
			SourceBP->GetAssetRegistryTags(Context);
			if (const UObject::FAssetRegistryTag* Tag = TagData.Tags.Find(FGameEventTypeManager::EventSignaturesAssetTagName))
			{
				TMap<FString, FEventTypeInfo> Parsed;
				if (FGameEventTypeManager::DeserializeEventSignaturesFromJson(Tag->Value, Parsed))
				{
					for (TPair<FString, FEventTypeInfo>& Pair : Parsed)
					{
						Pair.Value.ResolveObjects();
						RestoredFromTags.Add(Pair.Key, MoveTemp(Pair.Value));
					}
				}
			}
		};

		GatherTagsFromBP(ListenerABP);
		GatherTagsFromBP(ListenerBBP);
		GatherTagsFromBP(ListenerCBP);

		FGameEventTypeManager::Get()->ClearAllEventTypes();
		for (const TPair<FString, FEventTypeInfo>& Pair : RestoredFromTags)
		{
			FGameEventTypeManager::Get()->RegisterEventType(Pair.Key, Pair.Value);
		}

		if (!FGameEventTypeManager::Get()->IsEventRegistered(TEXT("MultiBP.Broadcast")) ||
		    !FGameEventTypeManager::Get()->IsEventRegistered(TEXT("MultiBP.Pinned")))
		{
			UE_LOG(LogGESRuntimeTest, Error, TEXT("BuildMultiBPSenderBlueprint: tag restore failed, missing=MultiBP.Broadcast|MultiBP.Pinned"));
			return nullptr;
		}

		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_EventTest_MultiBP_Sender");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* BP = FKismetEditorUtilities::CreateBlueprint(
			UGESBPMultiSenderTestBase::StaticClass(), Pkg, TEXT("BP_EventTest_MultiBP_Sender"),
			BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());
		if (!BP)
		{
			return nullptr;
		}

		UEdGraph* Graph = FBlueprintEditorUtils::FindEventGraph(BP);
		UClass* ParentCls = UGESBPMultiSenderTestBase::StaticClass();

		// 1) BP_SendMultiBPBroadcast：仅放 SendEvent，4 个参数引脚全部由跨蓝图缓存自动派生
		UK2Node_Event* SendBroadEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_SendMultiBPBroadcast"), 0, 0);
		AppendSendEvent(Graph, SendBroadEvt->GetThenPin(), false, TEXT("MultiBP.Broadcast"), false,
			{
				SpawnSelfVarGet(Graph, TEXT("InBroadcastInt"), 140, 140),
				SpawnSelfVarGet(Graph, TEXT("InBroadcastMsg"), 140, 200),
				SpawnSelfVarGet(Graph, TEXT("InBroadcastVec"), 140, 260),
				SpawnSelfVarGet(Graph, TEXT("InBroadcastArr"), 140, 320)
			},
			{}, 380, 0);

		// 2) BP_SendMultiBPPinned：跨蓝图发送 Pinned 粘性事件
		UK2Node_Event* SendPinEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_SendMultiBPPinned"), 0, 440);
		AppendSendEvent(Graph, SendPinEvt->GetThenPin(), false, TEXT("MultiBP.Pinned"), true,
			{ SpawnSelfVarGet(Graph, TEXT("InPinnedMsg"), 140, 560) }, {}, 380, 440);

		// 3) BP_UnpinMultiBPPinned：通过 K2Node_UnpinEvent 取消粘性
		UK2Node_Event* UnpinEvt = SpawnImplementableEvent(Graph, ParentCls, TEXT("BP_UnpinMultiBPPinned"), 0, 720);
		UK2Node_UnpinEvent* UnpinNode = SpawnNode<UK2Node_UnpinEvent>(Graph, 380, 720);
		ConfigureEventId(UnpinNode, false, TEXT("MultiBP.Pinned"));
		UnpinEvt->GetThenPin()->MakeLinkTo(UnpinNode->GetExecPin());

		if (!CompileAndVerifyBlueprint(BP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, BP);
		return BP;
	}

	/** 创建并保存绑定全部测试与演示蓝图引用的 BP_GameEventTestGameMode */
	UBlueprint* BuildGameModeBlueprint(
		UBlueprint* FuncBP,
		UBlueprint* DelBP,
		UBlueprint* CrossBP,
		UBlueprint* MultiSenderBP,
		UBlueprint* MultiListenerABP,
		UBlueprint* MultiListenerBBP,
		UBlueprint* MultiListenerCBP,
		UBlueprint* K2BoothBP,
		UBlueprint* HUDBP,
		UMaterialInterface* ShowcaseMat)
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Blueprints/BP_GameEventTestGameMode");
		UPackage* Pkg = CreateCleanPackage(PkgName);
		UBlueprint* GMBP = FKismetEditorUtilities::CreateBlueprint(
			AGameEventTestGameMode::StaticClass(), Pkg, TEXT("BP_GameEventTestGameMode"), BPTYPE_Normal);
		if (!CompileAndVerifyBlueprint(GMBP))
		{
			return nullptr;
		}

		if (AGameEventTestGameMode* CDO = GMBP->GeneratedClass ? Cast<AGameEventTestGameMode>(GMBP->GeneratedClass->GetDefaultObject()) : nullptr)
		{
			CDO->FuncModeBPClass = FuncBP ? FuncBP->GeneratedClass.Get() : nullptr;
			CDO->DelegateModeBPClass = DelBP ? DelBP->GeneratedClass.Get() : nullptr;
			CDO->CrossLayerBPClass = CrossBP ? CrossBP->GeneratedClass.Get() : nullptr;
			CDO->MultiBPSenderBPClass = MultiSenderBP ? MultiSenderBP->GeneratedClass.Get() : nullptr;
			CDO->MultiBPListenerABPClass = MultiListenerABP ? MultiListenerABP->GeneratedClass.Get() : nullptr;
			CDO->MultiBPListenerBBPClass = MultiListenerBBP ? MultiListenerBBP->GeneratedClass.Get() : nullptr;
			CDO->MultiBPListenerCBPClass = MultiListenerCBP ? MultiListenerCBP->GeneratedClass.Get() : nullptr;
			CDO->K2BoothBPClass = K2BoothBP ? K2BoothBP->GeneratedClass.Get() : nullptr;
			CDO->ShowcaseMaterial = ShowcaseMat;
			CDO->HUDWidgetClass = HUDBP ? HUDBP->GeneratedClass.Get() : nullptr;
		}

		if (!CompileAndVerifyBlueprint(GMBP))
		{
			return nullptr;
		}
		SaveAssetPackage(Pkg, GMBP);
		return GMBP;
	}

	/** 创建并保存带灯光、地板、固定俯视机位与 6 大 3D 交互展台的演示主关卡 L_GameEventTest.umap */
	bool BuildTestLevel(UBlueprint* GameModeBP, UBlueprint* K2BoothBP, UMaterialInterface* ShowcaseMat, UMaterialInterface* StageDarkMat)
	{
		const FString PkgName = TEXT("/GameEventSystem/Test/Maps/L_GameEventTest");
		UPackage* Pkg = CreateCleanPackage(PkgName, true);

		UWorldFactory* WorldFactory = NewObject<UWorldFactory>();
		WorldFactory->WorldType = EWorldType::Inactive;
		WorldFactory->bInformEngineOfWorld = false;
		UWorld* NewWorld = Cast<UWorld>(WorldFactory->FactoryCreateNew(
			UWorld::StaticClass(), Pkg, TEXT("L_GameEventTest"), RF_Public | RF_Standalone, nullptr, GWarn));
		if (!NewWorld)
		{
			UE_LOG(LogGESRuntimeTest, Error, TEXT("BuildTestLevel: world creation failed, map=L_GameEventTest"));
			return false;
		}

		if (AWorldSettings* WS = NewWorld->GetWorldSettings())
		{
			WS->DefaultGameMode = GameModeBP ? GameModeBP->GeneratedClass.Get() : AGameEventTestGameMode::StaticClass();
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// 1) 主灯光、天光与展台补光（确保 PIE 与打包客户端画面明亮清晰）
		if (ADirectionalLight* DirLight = NewWorld->SpawnActor<ADirectionalLight>(FVector(0.0, 0.0, 700.0), FRotator(-48.0f, 35.0f, 0.0f), SpawnParams))
		{
			if (UDirectionalLightComponent* Comp = Cast<UDirectionalLightComponent>(DirLight->GetLightComponent()))
			{
				Comp->SetMobility(EComponentMobility::Movable);
				Comp->SetIntensity(3.2f);
				Comp->SetLightColor(FLinearColor(0.95f, 0.97f, 1.0f));
			}
		}
		if (ASkyLight* Sky = NewWorld->SpawnActor<ASkyLight>(FVector(0.0, 0.0, 600.0), FRotator::ZeroRotator, SpawnParams))
		{
			if (USkyLightComponent* Comp = Sky->GetLightComponent())
			{
				Comp->SetMobility(EComponentMobility::Movable);
				Comp->bRealTimeCapture = false;
				Comp->SetIntensity(1.3f);
				Comp->SetLightColor(FLinearColor(0.75f, 0.85f, 1.0f));
			}
		}
		const FVector AccentLightLocs[] = { FVector(-120.0, 80.0, 460.0), FVector(520.0, 120.0, 460.0) };
		for (const FVector& LightLoc : AccentLightLocs)
		{
			if (APointLight* Pt = NewWorld->SpawnActor<APointLight>(LightLoc, FRotator::ZeroRotator, SpawnParams))
			{
				if (UPointLightComponent* Comp = Pt->PointLightComponent)
				{
					Comp->SetMobility(EComponentMobility::Movable);
					Comp->SetIntensity(45000.0f);
					Comp->SetAttenuationRadius(1800.0f);
					Comp->SetLightColor(FLinearColor(0.88f, 0.94f, 1.0f));
				}
			}
		}

		// 2) 展厅地板与背景墙 + 3D 主标题横幅
		UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		if (AStaticMeshActor* Floor = NewWorld->SpawnActor<AStaticMeshActor>(FVector(200.0, 80.0, 0.0), FRotator::ZeroRotator, SpawnParams))
		{
			Floor->GetStaticMeshComponent()->SetStaticMesh(PlaneMesh);
			Floor->GetStaticMeshComponent()->SetRelativeScale3D(FVector(28.0, 28.0, 1.0));
			if (StageDarkMat) Floor->GetStaticMeshComponent()->SetMaterial(0, StageDarkMat);
		}
		if (AStaticMeshActor* BackWall = NewWorld->SpawnActor<AStaticMeshActor>(FVector(820.0, 80.0, 260.0), FRotator::ZeroRotator, SpawnParams))
		{
			BackWall->GetStaticMeshComponent()->SetStaticMesh(CubeMesh);
			BackWall->GetStaticMeshComponent()->SetRelativeScale3D(FVector(0.3, 20.0, 5.4));
			if (StageDarkMat) BackWall->GetStaticMeshComponent()->SetMaterial(0, StageDarkMat);
		}
		if (ATextRenderActor* Banner = NewWorld->SpawnActor<ATextRenderActor>(FVector(780.0, 90.0, 410.0), FRotator(8.0f, 180.0f, 0.0f), SpawnParams))
		{
			if (UTextRenderComponent* Txt = Banner->GetTextRender())
			{
				Txt->SetHorizontalAlignment(EHTA_Center);
				Txt->SetVerticalAlignment(EVRTA_TextCenter);
				Txt->SetWorldSize(54.0f);
				Txt->SetTextRenderColor(FColor(120, 215, 255));
				Txt->SetText(FText::FromString(TEXT("GAME EVENT SYSTEM - 3D INTERACTIVE SHOWCASE")));
			}
		}

		// 3) 展厅固定俯视摄像机（右侧预留给 460px 控制面板，左侧 70% 完整居中展示全部 6 个展台）
		NewWorld->SpawnActor<ACameraActor>(FVector(-820.0, 235.0, 495.0), FRotator(-23.0f, 4.0f, 0.0f), SpawnParams);

		// 4) 前排 3 个展台：1号 SpecificTarget 3 根柱子 + 2号 Pinned & GC + 3号 Transform & Types
		for (int32 i = 0; i < 3; ++i)
		{
			if (AGESShowcaseTargetPillarActor* Pillar = NewWorld->SpawnActor<AGESShowcaseTargetPillarActor>(
				FVector(40.0, -450.0 + i * 115.0, 0.0), FRotator::ZeroRotator, SpawnParams))
			{
				Pillar->PillarIndex = i + 1;
				Pillar->BoothTitle = FString::Printf(TEXT("Pillar #%d"), i + 1);
				Pillar->ShowcaseMaterial = ShowcaseMat;
			}
		}
		if (AGESShowcasePinnedBoothActor* Pinned = NewWorld->SpawnActor<AGESShowcasePinnedBoothActor>(FVector(40.0, 90.0, 0.0), FRotator::ZeroRotator, SpawnParams))
		{
			Pinned->ShowcaseMaterial = ShowcaseMat;
		}
		if (AGESShowcaseReactorActor* Reactor = NewWorld->SpawnActor<AGESShowcaseReactorActor>(FVector(40.0, 480.0, 0.0), FRotator::ZeroRotator, SpawnParams))
		{
			Reactor->ShowcaseMaterial = ShowcaseMat;
		}

		// 5) 后排 3 个展台：4号 Containers & Struct + 5号 Blueprint K2 Nodes + 6号 C++ <-> BP Bridge
		if (AGESShowcaseContainerBoothActor* Container = NewWorld->SpawnActor<AGESShowcaseContainerBoothActor>(FVector(430.0, -330.0, 0.0), FRotator::ZeroRotator, SpawnParams))
		{
			Container->ShowcaseMaterial = ShowcaseMat;
		}
		UClass* K2Class = (K2BoothBP && K2BoothBP->GeneratedClass) ? K2BoothBP->GeneratedClass.Get() : AGESShowcaseK2BoothActor::StaticClass();
		if (AGESShowcaseK2BoothActor* K2Actor = NewWorld->SpawnActor<AGESShowcaseK2BoothActor>(K2Class, FVector(430.0, 90.0, 0.0), FRotator::ZeroRotator, SpawnParams))
		{
			K2Actor->ShowcaseMaterial = ShowcaseMat;
		}
		if (AGESShowcaseCrossLayerBoothActor* Cross = NewWorld->SpawnActor<AGESShowcaseCrossLayerBoothActor>(FVector(430.0, 480.0, 0.0), FRotator::ZeroRotator, SpawnParams))
		{
			Cross->ShowcaseMaterial = ShowcaseMat;
		}

		return SaveAssetPackage(Pkg, NewWorld, true);
	}
}

#endif

UGameEventTestAssetBuilderCommandlet::UGameEventTestAssetBuilderCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
	ShowErrorCount = true;
}

int32 UGameEventTestAssetBuilderCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	UE_LOG(LogGESRuntimeTest, Display, TEXT("Main: asset build started, target=GameEventShowcase"));

	UMaterial* ShowcaseMat = GESAssetBuilder::BuildShowcaseMaterial();
	UMaterialInstanceConstant* StageDarkMat = ShowcaseMat ? GESAssetBuilder::BuildShowcaseStageDarkMaterial(ShowcaseMat) : nullptr;
	UUserDefinedEnum* UserEnum = GESAssetBuilder::BuildUserDefinedEnum();
	UUserDefinedStruct* UserStruct = GESAssetBuilder::BuildUserDefinedStruct();
	if (!ShowcaseMat || !StageDarkMat || !UserEnum || !UserStruct)
	{
		UE_LOG(LogGESRuntimeTest, Error, TEXT("Main: base asset creation failed, mat=%d dark_mat=%d enum=%d struct=%d"),
		       ShowcaseMat ? 1 : 0, StageDarkMat ? 1 : 0, UserEnum ? 1 : 0, UserStruct ? 1 : 0);
		return 1;
	}

	UBlueprint* FuncBP = GESAssetBuilder::BuildFuncModeBlueprint();
	UBlueprint* DelBP = GESAssetBuilder::BuildDelegateModeBlueprint(UserStruct, UserEnum);
	UBlueprint* CrossBP = GESAssetBuilder::BuildCrossLayerBlueprint();
	UBlueprint* MultiListenerBBP = GESAssetBuilder::BuildMultiBPListenerBBlueprint();
	UBlueprint* MultiListenerABP = GESAssetBuilder::BuildMultiBPListenerABlueprint();
	UBlueprint* MultiListenerCBP = GESAssetBuilder::BuildMultiBPListenerCBlueprint();
	UBlueprint* MultiSenderBP = GESAssetBuilder::BuildMultiBPSenderBlueprint(MultiListenerABP, MultiListenerBBP, MultiListenerCBP);
	UBlueprint* K2BoothBP = GESAssetBuilder::BuildK2ShowcaseBoothBlueprint(ShowcaseMat);
	UBlueprint* HUDBP = GESAssetBuilder::BuildHUDWidgetBlueprint();

	if (!FuncBP || !DelBP || !CrossBP || !MultiListenerBBP || !MultiListenerABP || !MultiListenerCBP || !MultiSenderBP || !K2BoothBP || !HUDBP)
	{
		UE_LOG(LogGESRuntimeTest, Error, TEXT("Main: blueprint build failed, func=%d del=%d cross=%d multi_a=%d multi_b=%d multi_c=%d multi_s=%d k2_booth=%d hud=%d"),
		       FuncBP ? 1 : 0, DelBP ? 1 : 0, CrossBP ? 1 : 0, MultiListenerABP ? 1 : 0,
		       MultiListenerBBP ? 1 : 0, MultiListenerCBP ? 1 : 0, MultiSenderBP ? 1 : 0,
		       K2BoothBP ? 1 : 0, HUDBP ? 1 : 0);
		return 1;
	}

	UBlueprint* GMBP = GESAssetBuilder::BuildGameModeBlueprint(
		FuncBP, DelBP, CrossBP, MultiSenderBP, MultiListenerABP, MultiListenerBBP, MultiListenerCBP, K2BoothBP, HUDBP, ShowcaseMat);
	if (!GMBP || !GESAssetBuilder::BuildTestLevel(GMBP, K2BoothBP, ShowcaseMat, StageDarkMat))
	{
		UE_LOG(LogGESRuntimeTest, Error, TEXT("Main: level build failed, gamemode=%d map=L_GameEventTest"), GMBP ? 1 : 0);
		return 1;
	}

	UE_LOG(LogGESRuntimeTest, Display, TEXT("Main: asset build completed, status=ok"));
	return 0;
#else
	return 0;
#endif
}
