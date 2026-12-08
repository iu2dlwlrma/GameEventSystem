#include "GameEventTestWidget.h"

#include "GameEventShowcaseController.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

void UGESTestWidget::BindShowcaseController(UGESShowcaseController* InController)
{
	if (Controller && StateChangedHandle.IsValid())
	{
		Controller->OnStateChanged.Remove(StateChangedHandle);
		StateChangedHandle.Reset();
	}

	Controller = InController;
	if (Controller)
	{
		StateChangedHandle = Controller->OnStateChanged.AddUObject(this, &UGESTestWidget::RefreshDynamicViews);
	}
	RebuildTabButtons();
	RebuildActionButtons();
	RefreshDynamicViews();
}

TSharedRef<SWidget> UGESTestWidget::RebuildWidget()
{
	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));

	TSharedRef<SOverlay> RootOverlay = SNew(SOverlay)

	// 1. 左上角极简状态徽章（不遮挡 3D 展台主体，已彻底去掉右下角日志面板）
	+ SOverlay::Slot()
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	.Padding(FMargin(16.0f, 14.0f, 0.0f, 0.0f))
	[
		SNew(SBorder)
		.BorderImage(WhiteBrush)
		.BorderBackgroundColor(FLinearColor(0.05f, 0.08f, 0.13f, 0.86f))
		.Padding(FMargin(14.0f, 8.0f))
		[
			SAssignNew(StatusBadgeText, STextBlock)
			.Text(FText::FromString(TEXT("准备就绪")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
			.ColorAndOpacity(FLinearColor(0.86f, 0.94f, 1.0f, 1.0f))
		]
	]

	// 2. 右侧 460px 半透明交互控制台（8 大细分功能页 + 清晰功能/现象双行说明 + 内嵌实时验证卡片）
	+ SOverlay::Slot()
	.HAlign(HAlign_Right)
	.VAlign(VAlign_Fill)
	.Padding(FMargin(0.0f, 14.0f, 14.0f, 14.0f))
	[
		SNew(SBox)
		.WidthOverride(460.0f)
		[
			SNew(SBorder)
			.BorderImage(WhiteBrush)
			.BorderBackgroundColor(FLinearColor(0.05f, 0.07f, 0.11f, 0.92f))
			.Padding(FMargin(12.0f))
			[
				SNew(SVerticalBox)

				// 顶部标题
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 0.0f, 0.0f, 8.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("GameEventSystem 交互功能展台")))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
						.ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("按 8 大功能分类细分：点击卡片即可实时触发左侧 3D 展台并验证结果")))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
						.ColorAndOpacity(FLinearColor(0.68f, 0.78f, 0.92f, 1.0f))
					]
				]

				// 8 个细分类目 Tab（2 行 × 4 列）
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 0.0f, 0.0f, 8.0f))
				[
					SAssignNew(TabContainer, SVerticalBox)
				]

				// 当前类目下的分组功能按钮列表
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(FLinearColor(0.03f, 0.04f, 0.07f, 0.78f))
					.Padding(FMargin(6.0f))
					[
						SAssignNew(ActionScrollBox, SScrollBox)
					]
				]

				// 内嵌实时验证结论卡片（显示每次点击的 PASS/FAIL、API、精确数据与流式压测进度条）
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
				[
					SNew(SBorder)
					.BorderImage(WhiteBrush)
					.BorderBackgroundColor(FLinearColor(0.07f, 0.10f, 0.16f, 0.96f))
					.Padding(FMargin(10.0f, 8.0f))
					[
						SNew(SVerticalBox)

						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							.AutoWidth()
							.VAlign(VAlign_Center)
							.Padding(FMargin(0.0f, 0.0f, 8.0f, 0.0f))
							[
								SAssignNew(ResultBadgeBorder, SBorder)
								.BorderImage(WhiteBrush)
								.BorderBackgroundColor(FLinearColor(0.16f, 0.56f, 0.36f, 1.0f))
								.Padding(FMargin(7.0f, 2.0f))
								[
									SAssignNew(ResultBadgeText, STextBlock)
									.Text(FText::FromString(TEXT("就绪")))
									.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
									.ColorAndOpacity(FLinearColor::White)
								]
							]
							+ SHorizontalBox::Slot()
							.FillWidth(1.0f)
							.VAlign(VAlign_Center)
							[
								SAssignNew(ResultTitleText, STextBlock)
								.Text(FText::FromString(TEXT("等待点击功能按钮")))
								.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
								.ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
								.AutoWrapText(true)
							]
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(0.0f, 4.0f, 0.0f, 0.0f))
						[
							SAssignNew(ResultApiText, STextBlock)
							.Text(FText::FromString(TEXT("API：--")))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
							.ColorAndOpacity(FLinearColor(0.54f, 0.78f, 0.98f, 1.0f))
							.AutoWrapText(true)
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(FMargin(0.0f, 5.0f, 0.0f, 5.0f))
						[
							SNew(SBox)
							.HeightOverride(7.0f)
							[
								SAssignNew(ResultProgressBar, SProgressBar)
								.Percent(0.0f)
								.FillColorAndOpacity(FLinearColor(0.20f, 0.85f, 0.50f, 1.0f))
							]
						]

						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SAssignNew(ResultDetailText, STextBlock)
							.Text(FText::FromString(TEXT("每次点击都会执行真实事件派发并给出明确校验结果。")))
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							.ColorAndOpacity(FLinearColor(0.86f, 0.90f, 0.96f, 1.0f))
							.AutoWrapText(true)
						]
					]
				]

				// 底部通用操作按钮（重置舞台 + 30 项全量回归自检）
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(FMargin(0.0f, 0.0f, 5.0f, 0.0f))
					[
						SNew(SButton)
						.ButtonColorAndOpacity(FLinearColor(0.18f, 0.38f, 0.66f, 1.0f))
						.OnClicked(FOnClicked::CreateUObject(this, &UGESTestWidget::HandleResetStage))
						.ContentPadding(FMargin(8.0f, 7.0f))
						[
							SNew(STextBlock)
							.Justification(ETextJustify::Center)
							.Text(FText::FromString(TEXT("重置全部 3D 展台")))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
							.ColorAndOpacity(FLinearColor::White)
						]
					]
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.Padding(FMargin(5.0f, 0.0f, 0.0f, 0.0f))
					[
						SNew(SButton)
						.ButtonColorAndOpacity(FLinearColor(0.14f, 0.56f, 0.34f, 1.0f))
						.OnClicked(FOnClicked::CreateUObject(this, &UGESTestWidget::HandleExecuteAction, FString(TEXT("Safety.SelfCheck30"))))
						.ContentPadding(FMargin(8.0f, 7.0f))
						[
							SNew(STextBlock)
							.Justification(ETextJustify::Center)
							.Text(FText::FromString(TEXT("30 项全量回归自检")))
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
							.ColorAndOpacity(FLinearColor::White)
						]
					]
				]
			]
		]
	];

	RebuildTabButtons();
	RebuildActionButtons();
	RefreshDynamicViews();
	return RootOverlay;
}

void UGESTestWidget::ReleaseSlateResources(bool bReleaseChildren)
{
	if (Controller && StateChangedHandle.IsValid())
	{
		Controller->OnStateChanged.Remove(StateChangedHandle);
		StateChangedHandle.Reset();
	}
	TabContainer.Reset();
	ActionScrollBox.Reset();
	StatusBadgeText.Reset();
	ResultBadgeBorder.Reset();
	ResultBadgeText.Reset();
	ResultTitleText.Reset();
	ResultApiText.Reset();
	ResultDetailText.Reset();
	ResultProgressBar.Reset();
	Super::ReleaseSlateResources(bReleaseChildren);
}

FReply UGESTestWidget::HandleSelectTab(int32 TabIndex)
{
	ActiveTabIndex = TabIndex;
	RebuildTabButtons();
	RebuildActionButtons();
	return FReply::Handled();
}

FReply UGESTestWidget::HandleExecuteAction(FString ActionId)
{
	if (Controller)
	{
		Controller->ExecuteAction(ActionId);
	}
	return FReply::Handled();
}

FReply UGESTestWidget::HandleResetStage()
{
	if (Controller)
	{
		Controller->ResetStage();
	}
	return FReply::Handled();
}

void UGESTestWidget::RebuildTabButtons()
{
	if (!TabContainer.IsValid())
	{
		return;
	}
	TabContainer->ClearChildren();

	const TArray<FString> Tabs = UGESShowcaseController::GetTabNames();
	for (int32 Row = 0; Row < 2; ++Row)
	{
		TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox);
		for (int32 Col = 0; Col < 4; ++Col)
		{
			const int32 TabIdx = Row * 4 + Col;
			if (!Tabs.IsValidIndex(TabIdx))
			{
				continue;
			}
			const bool bSelected = (TabIdx == ActiveTabIndex);
			const FLinearColor BtnColor = bSelected
				? FLinearColor(0.18f, 0.56f, 0.96f, 1.0f)
				: FLinearColor(0.13f, 0.16f, 0.23f, 1.0f);

			RowBox->AddSlot()
			.FillWidth(1.0f)
			.Padding(FMargin(2.0f))
			[
				SNew(SButton)
				.ButtonColorAndOpacity(BtnColor)
				.OnClicked(FOnClicked::CreateUObject(this, &UGESTestWidget::HandleSelectTab, TabIdx))
				.ContentPadding(FMargin(3.0f, 6.0f))
				[
					SNew(STextBlock)
					.Justification(ETextJustify::Center)
					.Text(FText::FromString(Tabs[TabIdx]))
					.Font(FCoreStyle::GetDefaultFontStyle(bSelected ? "Bold" : "Regular", 9))
					.ColorAndOpacity(bSelected ? FLinearColor::White : FLinearColor(0.76f, 0.82f, 0.90f, 1.0f))
				]
			];
		}
		TabContainer->AddSlot()
		.AutoHeight()
		[
			RowBox
		];
	}
}

void UGESTestWidget::RebuildActionButtons()
{
	if (!ActionScrollBox.IsValid())
	{
		return;
	}
	ActionScrollBox->ClearChildren();

	const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("GenericWhiteBox"));
	const TArray<FGESShowcaseActionDesc> Actions = UGESShowcaseController::GetActionsForTab(ActiveTabIndex);

	FString LastGroupName;
	for (const FGESShowcaseActionDesc& Act : Actions)
	{
		// 分组标题条：清晰区分每个功能区对应的机制与 3D 展台
		if (Act.GroupName != LastGroupName)
		{
			LastGroupName = Act.GroupName;
			ActionScrollBox->AddSlot()
			.Padding(FMargin(2.0f, LastGroupName.IsEmpty() ? 2.0f : 8.0f, 2.0f, 4.0f))
			[
				SNew(SBorder)
				.BorderImage(WhiteBrush)
				.BorderBackgroundColor(FLinearColor(0.10f, 0.15f, 0.24f, 0.90f))
				.Padding(FMargin(8.0f, 4.0f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("▍ %s"), *Act.GroupName)))
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 9))
					.ColorAndOpacity(FLinearColor(0.62f, 0.84f, 1.0f, 1.0f))
					.AutoWrapText(true)
				]
			];
		}

		// 单个细分功能卡片：左侧彩色竖条 + 清晰标题 + 「功能」「现象」双行指引
		ActionScrollBox->AddSlot()
		.Padding(FMargin(2.0f, 3.0f))
		[
			SNew(SButton)
			.ButtonColorAndOpacity(FLinearColor(0.11f, 0.14f, 0.20f, 0.96f))
			.OnClicked(FOnClicked::CreateUObject(this, &UGESTestWidget::HandleExecuteAction, Act.ActionId))
			.ContentPadding(FMargin(0.0f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox)
					.WidthOverride(5.0f)
					[
						SNew(SBorder)
						.BorderImage(WhiteBrush)
						.BorderBackgroundColor(Act.AccentColor)
					]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				.Padding(FMargin(9.0f, 6.0f, 8.0f, 6.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot()
					.AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(Act.Title))
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity(FLinearColor(0.96f, 0.98f, 1.0f, 1.0f))
						.AutoWrapText(true)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(FMargin(0.0f, 3.0f, 0.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("功能：%s"), *Act.FeatureDesc)))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(FLinearColor(0.68f, 0.80f, 0.94f, 1.0f))
						.AutoWrapText(true)
					]
					+ SVerticalBox::Slot()
					.AutoHeight()
					.Padding(FMargin(0.0f, 2.0f, 0.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("现象：%s"), *Act.VisualHint)))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
						.ColorAndOpacity(FLinearColor(0.95f, 0.82f, 0.52f, 1.0f))
						.AutoWrapText(true)
					]
				]
			]
		];
	}
}

void UGESTestWidget::RefreshDynamicViews()
{
	if (!Controller)
	{
		return;
	}

	if (StatusBadgeText.IsValid())
	{
		const int32 TargetListeners = Controller->GetTargetDemoListenerCount();
		const bool bPinned = Controller->IsPinnedDemoActive();
		const int32 TotalDispatched = Controller->GetTotalDispatchedCount();
		StatusBadgeText->SetText(FText::FromString(FString::Printf(
			TEXT("1号区监听柱：%d/3  |  2号区 Pinned：%s  |  累计操作：%d 次"),
			TargetListeners, bPinned ? TEXT("已固定") : TEXT("未固定"), TotalDispatched)));
	}

	const FGESShowcaseLastResult& Res = Controller->GetLastResult();
	FString BadgeLabel = TEXT("就绪");
	FLinearColor BadgeColor(0.24f, 0.42f, 0.64f, 1.0f);
	if (Res.Status == EGESShowcaseRunStatus::Running)
	{
		BadgeLabel = TEXT("压测中");
		BadgeColor = FLinearColor(0.92f, 0.64f, 0.12f, 1.0f);
	}
	else if (Res.Status == EGESShowcaseRunStatus::Passed)
	{
		BadgeLabel = TEXT("PASS");
		BadgeColor = FLinearColor(0.14f, 0.66f, 0.36f, 1.0f);
	}
	else if (Res.Status == EGESShowcaseRunStatus::Failed)
	{
		BadgeLabel = TEXT("FAIL");
		BadgeColor = FLinearColor(0.86f, 0.20f, 0.24f, 1.0f);
	}

	if (ResultBadgeBorder.IsValid()) ResultBadgeBorder->SetBorderBackgroundColor(BadgeColor);
	if (ResultBadgeText.IsValid()) ResultBadgeText->SetText(FText::FromString(BadgeLabel));
	if (ResultTitleText.IsValid()) ResultTitleText->SetText(FText::FromString(Res.FeatureTitle));
	if (ResultApiText.IsValid()) ResultApiText->SetText(FText::FromString(FString::Printf(TEXT("调用：%s"), *Res.ApiUsed)));
	if (ResultDetailText.IsValid()) ResultDetailText->SetText(FText::FromString(Res.VerifyDetail));
	if (ResultProgressBar.IsValid())
	{
		ResultProgressBar->SetPercent(Res.ProgressRatio);
		ResultProgressBar->SetFillColorAndOpacity(Res.AccentColor);
	}
}
