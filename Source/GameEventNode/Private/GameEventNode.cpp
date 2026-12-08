#include "Modules/ModuleManager.h"
#include "GameEventNodeLog.h"
#include "GameEventTypeManager.h"
#include "GraphEditor/GraphNodeFactory.h"

DEFINE_LOG_CATEGORY(LogGameEventNode);

/** 编辑器蓝图节点模块，负责注册自定义图表节点工厂并管理事件类型缓存生命周期 */
class FGameEventNodeModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGameEventTypeManager::Get()->Initialize();

		GraphNodeFactory = MakeShared<FGameEventGraphNodeFactory>();
		FEdGraphUtilities::RegisterVisualNodeFactory(GraphNodeFactory);
	}

	virtual void ShutdownModule() override
	{
		if (GraphNodeFactory.IsValid())
		{
			FEdGraphUtilities::UnregisterVisualNodeFactory(GraphNodeFactory);
			GraphNodeFactory.Reset();
		}

		FGameEventTypeManager::Destroy();
	}

private:
	TSharedPtr<FGameEventGraphNodeFactory> GraphNodeFactory;
};

IMPLEMENT_MODULE(FGameEventNodeModule, GameEventNode);
