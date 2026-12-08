#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "GameEventTestAssetBuilderCommandlet.generated.h"

/** 编辑器资产构建命令，用于程序化生成并编译保存全部 GameEventSystem 测试蓝图、结构体、枚举、UMG 与关卡 */
UCLASS()
class GAMEEVENTSHOWCASE_API UGameEventTestAssetBuilderCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	/** 构造命令元信息 */
	UGameEventTestAssetBuilderCommandlet();

	/** 执行测试资产的创建、节点连线、编译校验与落盘保存 */
	virtual int32 Main(const FString& Params) override;
};
