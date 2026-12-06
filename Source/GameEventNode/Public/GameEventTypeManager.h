#pragma once

#include "CoreMinimal.h"
#include "GameEventNodeTypes.h"
#include "UObject/AssetRegistryTagsContext.h"

struct FAssetData;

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

	void RegisterEventType(const FString& EventName, const FEventTypeInfo& TypeInfo);
	bool GetEventTypeInfo(const FString& EventName, FEventTypeInfo& OutTypeInfo) const;
	bool IsEventRegistered(const FString& EventName) const;
	void UnregisterEventType(const FString& EventName);
	void ClearAllEventTypes();
	TArray<FString> GetAllRegisteredEventNames() const;

	bool AnalyzeAndRegisterFunctionType(const FString& EventName, const UClass* Receiver, const FString& FunctionName);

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

	void ProcessAssetData(const FAssetData& AssetData, bool bNotifyListeners);
	void RemoveAssetSignaturesByKey(const FName AssetKey, bool bNotifyListeners);
	void RebuildPersistedEventIndexLocked(TSet<FString>* OutChangedEvents = nullptr);

	mutable FCriticalSection RegistryCriticalSection;

	/** Live in-memory edits from currently open Blueprints (highest priority while editing). */
	FEventTypeRegistry TypeRegistry;

	/** Persisted per-Blueprint signatures loaded from AssetRegistry metadata tags (Key = Asset SoftObjectPath FName). */
	TMap<FName, TMap<FString, FEventTypeInfo>> AssetEventSignatures;

	/** Flattened index built from AssetEventSignatures for O(1) lookup. */
	TMap<FString, FEventTypeInfo> PersistedEventMap;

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

	static TSharedPtr<FGameEventTypeManager> TypeManagerPtr;
};
