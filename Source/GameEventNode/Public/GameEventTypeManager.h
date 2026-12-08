#pragma once

#include "CoreMinimal.h"
#include "GameEventNodeTypes.h"
#include "UObject/AssetRegistryTagsContext.h"

struct FAssetData;

/** 描述某个事件在另一蓝图或另一节点上的冲突签名来源 */
struct GAMEEVENTNODE_API FEventSignatureConflict
{
	FString SourcePath;
	FEventTypeInfo TypeInfo;
};

class GAMEEVENTNODE_API FGameEventTypeManager
{
public:
	static const FName EventSignaturesAssetTagName;

	FGameEventTypeManager();
	~FGameEventTypeManager();

	static FGameEventTypeManager* Get();
	static FGameEventTypeManager* TryGet();
	static void Destroy();

	void Initialize();
	void Shutdown();

	static void GetPinTypeFromProperty(FProperty* Property, FName& OutPinCategory, FName& OutPinSubCategory, UObject*& OutSubCategoryObject, FEdGraphTerminalType& OutPinValueType, EPinContainerType& OutContainerType);
	static void AddTypeInfoFromProperty(FProperty* Property, FEventTypeInfo& OutTypeInfo);
	static bool AnalyzeUFunctionParameters(const UFunction* Function, FEventTypeInfo& OutTypeInfo);
	static bool AnalyzeFunctionSignature(const UClass* ObjectClass, const FString& FunctionName, FEventTypeInfo& OutTypeInfo);

	static FString SerializeEventSignaturesToJson(const TMap<FString, FEventTypeInfo>& Signatures);
	static bool DeserializeEventSignaturesFromJson(const FString& JsonString, TMap<FString, FEventTypeInfo>& OutSignatures);

	/** 规范化事件签名中的蓝图类引用，消除瞬态 SKEL_* 骨架类路径 */
	static void NormalizeEventTypeInfo(FEventTypeInfo& TypeInfo);

	void RegisterEventType(const FString& EventName, const FEventTypeInfo& TypeInfo);

	/** 按 AddListener 节点维度注册实时事件签名，自动清理该节点旧事件名残留并支持多蓝图共享同一事件 */
	void RegisterNodeEventType(int32 NodeUniqueID, const FString& EventName, const FEventTypeInfo& TypeInfo, FName OwnerAssetKey = NAME_None);

	/** 在 AddListener 节点销毁或清空事件名时注销该节点的实时签名（其他蓝图仍有同事件监听时予以保留） */
	void UnregisterNodeEventType(int32 NodeUniqueID);

	/** 检查指定事件在全工程（在线节点 + AssetRegistry 磁盘蓝图）中是否存在与 ExpectedTypeInfo 冲突的其他监听声明 */
	bool FindEventSignatureConflicts(
		const FString& EventName,
		const FEventTypeInfo& ExpectedTypeInfo,
		TArray<FEventSignatureConflict>& OutConflicts,
		int32 IgnoreNodeUniqueID = INDEX_NONE,
		FName IgnoreAssetKey = NAME_None) const;

	/** 检查指定事件在全工程所有监听源之间是否互相存在签名分歧（供 SendEvent 编译期校验使用） */
	bool HasAnyEventSignatureConflict(const FString& EventName, TArray<FEventSignatureConflict>& OutSources) const;

	/** 一次性校验全工程所有已知事件（在线蓝图 + 磁盘资产 + C++ 自动观测）是否存在跨源签名冲突，供提交前/CI 检查使用 */
	bool ValidateAllEventSignatures(TArray<FString>& OutConflictReports) const;

	/** 清除自动观测到的 C++ 原生事件签名缓存（供单元测试或 PIE 重置使用） */
	void ClearNativeEventSignatures();

	bool GetEventTypeInfo(const FString& EventName, FEventTypeInfo& OutTypeInfo) const;
	bool IsEventRegistered(const FString& EventName) const;
	void UnregisterEventType(const FString& EventName);
	void ClearAllEventTypes();
	TArray<FString> GetAllRegisteredEventNames() const;

	bool AnalyzeAndRegisterFunctionType(const FString& EventName, const UClass* Receiver, const FString& FunctionName);

	/** 按节点维度分析函数签名并注册到实时缓存 */
	bool AnalyzeAndRegisterNodeFunctionType(int32 NodeUniqueID, const FString& EventName, const UClass* Receiver, const FString& FunctionName, FName OwnerAssetKey = NAME_None);

	bool BindEventTypeNotify(const FString& EventName, const int32 UniqueID, const TFunction<void()>& Function);
	bool UnBindEventTypeNotify(const FString& EventName, const int32 UniqueID);
	void StartEventTypeNotify(const FString& EventName);

	/** Trigger a full scan of AssetRegistry tags to restore persisted Blueprint event signatures. */
	void ScanAllBlueprintEventSignatures();

protected:
	void HandleGetExtraObjectTags(FAssetRegistryTagsContext Context) const;
	void HandleFilesLoaded();
	void HandleAssetAddedOrUpdated(const FAssetData& AssetData);
	void HandleAssetRemoved(const FAssetData& AssetData);
	void HandleAssetRenamed(const FAssetData& AssetData, const FString& OldObjectPath);

	/** 响应运行期 C++ 侧自动上报的事件签名（零建表：自动让蓝图节点感知 C++ 事件参数） */
	void HandleNativeEventSignatureObserved(const FString& EventName, TArrayView<const FProperty* const> ParamProperties);
	/** 比较两份事件签名是否兼容（放行 C++ float 与 UE5 蓝图 double 之间的浮点互通） */
	static bool AreEventSignaturesCompatible(const FEventTypeInfo& A, const FEventTypeInfo& B);

	void ProcessAssetData(const FAssetData& AssetData, bool bNotifyListeners);
	void RemoveAssetSignaturesByKey(const FName AssetKey, bool bNotifyListeners);
	/** 增量更新或移除单个资产的持久化事件签名，并同步维护事件名倒排索引，返回受影响的事件名集合 */
	void UpdateAssetSignaturesLocked(FName AssetKey, TMap<FString, FEventTypeInfo>&& NewSignatures, TSet<FString>* OutChangedEvents);
	/** 单个在线节点变更后刷新该事件在实时表中的有效签名 */
	bool RefreshLiveEventEntryLocked(const FString& EventName);

	/** 记录单个在线 AddListener 节点注册的实时事件名、所属资产路径与参数签名 */
	struct FLiveNodeSignature
	{
		FString EventName;
		FName OwnerAssetKey;
		FEventTypeInfo TypeInfo;
	};

	mutable FCriticalSection RegistryCriticalSection;

	/** 当前已打开蓝图的实时签名表（编辑期优先级最高） */
	FEventTypeRegistry TypeRegistry;

	/** 按 AddListener 节点 UniqueID 维护的实时签名归属表，用于改名/删节点时精准回收旧缓存 */
	TMap<int32, FLiveNodeSignature> LiveNodeSignatures;

	/** 按事件名建立的在线节点倒排索引（EventName -> NodeUniqueID 集合），冲突查询与节点回收均为 O(1+K) */
	TMap<FString, TSet<int32>> LiveEventToNodes;

	/** 按资产路径维护的持久化事件签名（Key = 资产 SoftObjectPath），用于单资产更新/删除时 O(k) 增量回收 */
	TMap<FName, TMap<FString, FEventTypeInfo>> AssetEventSignatures;

	/** 按事件名建立的持久化蓝图倒排索引（EventName -> { AssetKey -> 签名 }），查询与冲突检测均为 O(1+K) */
	TMap<FString, TMap<FName, FEventTypeInfo>> PersistedEventSources;

	/** 运行期自动观测到的 C++ 事件签名缓存（零建表，辅助蓝图推导参数并做跨 C++/BP 冲突提示） */
	TMap<FString, FEventTypeInfo> NativeEventSignatures;

	/** GameThread 热路径去重缓存（EventName -> FProperty* 原始指针哈希），避免高频 SendEvent 重复解析与加锁 */
	TMap<FString, uint64> ObservedNativeRawSignatureCache;

	/** Registered SendEvent node change listeners keyed by EventName -> NodeUniqueID -> Callback. */
	TMap<FString, TMap<int32, TFunction<void()>>> EventTypeNotifyGroup;

private:
	bool bInitialized = false;
	FDelegateHandle ExtraTagsDelegateHandle;
	FDelegateHandle FilesLoadedDelegateHandle;
	FDelegateHandle AssetAddedDelegateHandle;
	FDelegateHandle AssetUpdatedDelegateHandle;
	FDelegateHandle AssetUpdatedOnDiskDelegateHandle;
	FDelegateHandle AssetRemovedDelegateHandle;
	FDelegateHandle AssetRenamedDelegateHandle;
	FDelegateHandle NativeSignatureObservedHandle;
	class IConsoleObject* ValidateSignaturesConsoleCmd = nullptr;

	static TSharedPtr<FGameEventTypeManager> TypeManagerPtr;
};
