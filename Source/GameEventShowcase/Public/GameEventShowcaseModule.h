#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

/** GameEventSystem 交互案例演示模块入口 */
class FGameEventShowcaseModule : public IModuleInterface
{
public:
	virtual void StartupModule() override {}
	virtual void ShutdownModule() override {}
};
