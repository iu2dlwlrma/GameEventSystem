#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GameEventTestWidget.generated.h"

class UGESShowcaseController;
class SVerticalBox;
class STextBlock;
class SScrollBox;
class SBorder;
class SProgressBar;

/** GameEventSystem 3D 交互演示控制台 HUD：右侧 460px 细分功能面板 + 左上极简状态条（已移除右下角日志框，保留完整 3D 展示视野） */
UCLASS(Blueprintable, BlueprintType)
class GAMEEVENTSHOWCASE_API UGESTestWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 绑定交互演示总控并刷新全部面板内容 */
	void BindShowcaseController(UGESShowcaseController* InController);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	/** 切换当前激活的演示分组标签页（0~7） */
	FReply HandleSelectTab(int32 TabIndex);

	/** 点击单个细分功能演示按钮后触发真实事件派发 */
	FReply HandleExecuteAction(FString ActionId);

	/** 点击重置 3D 舞台按钮 */
	FReply HandleResetStage();

	/** 刷新左上状态条与右侧面板实时验证结论卡片 */
	void RefreshDynamicViews();

	/** 重建当前分组下的细分动作按钮列表（含分组标题、功能说明与 3D 观察提示） */
	void RebuildActionButtons();

	/** 重建顶部分组标签按钮（2 行 × 4 列） */
	void RebuildTabButtons();

	UPROPERTY(Transient)
	TObjectPtr<UGESShowcaseController> Controller = nullptr;

	FDelegateHandle StateChangedHandle;
	int32 ActiveTabIndex = 0;

	TSharedPtr<SVerticalBox> TabContainer;
	TSharedPtr<SScrollBox> ActionScrollBox;
	TSharedPtr<STextBlock> StatusBadgeText;

	// 右侧面板内嵌的实时验证结论卡片控件
	TSharedPtr<SBorder> ResultBadgeBorder;
	TSharedPtr<STextBlock> ResultBadgeText;
	TSharedPtr<STextBlock> ResultTitleText;
	TSharedPtr<STextBlock> ResultApiText;
	TSharedPtr<STextBlock> ResultDetailText;
	TSharedPtr<SProgressBar> ResultProgressBar;
};
