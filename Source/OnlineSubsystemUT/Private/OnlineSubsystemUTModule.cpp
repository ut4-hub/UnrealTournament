// Module + factory registration for the UT OnlineSubsystem.
#include "Modules/ModuleManager.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemModule.h"
#include "OnlineSubsystemUT.h"
#include "Misc/CoreDelegates.h"

// Platform-service name. UT4's DefaultEngine.ini must set
// [OnlineSubsystem] DefaultPlatformService=UT to select it.
#ifndef UT_SUBSYSTEM
#define UT_SUBSYSTEM FName(TEXT("UT"))
#endif

class FOnlineFactoryUT : public IOnlineFactory
{
public:
	FOnlineFactoryUT() {}
	virtual ~FOnlineFactoryUT() {}

	virtual IOnlineSubsystemPtr CreateSubsystem(FName InstanceName) override
	{
		FOnlineSubsystemUTPtr OnlineSub = MakeShared<FOnlineSubsystemUT, ESPMode::ThreadSafe>(InstanceName);
		if (OnlineSub->IsEnabled())
		{
			if (!OnlineSub->Init())
			{
				UE_LOG_ONLINE(Warning, TEXT("OnlineSubsystemUT failed to initialize!"));
				OnlineSub->Shutdown();
				OnlineSub = nullptr;
			}
		}
		else
		{
			UE_LOG_ONLINE(Warning, TEXT("OnlineSubsystemUT is disabled."));
			OnlineSub->Shutdown();
			OnlineSub = nullptr;
		}
		return OnlineSub;
	}
};

class FOnlineSubsystemUTModule : public IModuleInterface
{
private:
	FOnlineFactoryUT* UTFactory = nullptr;

public:
	virtual void StartupModule() override
	{
		UTFactory = new FOnlineFactoryUT();
		// IMPORTANT: use GetModulePtr, not LoadModuleChecked. When OnlineSubsystem
		// loads us (via AdditionalModulesToLoad / LoadSubsystemModule) it is MID
		// StartupModule; LoadModuleChecked would re-enter and make it resolve the
		// default platform service BEFORE we register [UT] (chicken-and-egg). The
		// instance already exists mid-load, so grab it and register on it so the
		// factory is present when OnlineSubsystem resolves the default.
		FOnlineSubsystemModule* OSS = FModuleManager::GetModulePtr<FOnlineSubsystemModule>("OnlineSubsystem");
		if (OSS == nullptr)
		{
			OSS = &FModuleManager::LoadModuleChecked<FOnlineSubsystemModule>("OnlineSubsystem");
		}
		OSS->RegisterPlatformService(UT_SUBSYSTEM, UTFactory);
		UE_LOG_ONLINE(Warning, TEXT("OnlineSubsystemUT: StartupModule registered platform service [UT]"));
		// The default platform service is resolved during OnlineSubsystem::StartupModule,
		// which in a monolithic build runs before ours (LoadModule is skipped for the
		// compiled-in module), so [UT] missed the first resolution. Re-resolving from
		// HERE is too early (this module is not marked loaded yet -> re-entrant). Defer
		// to OnPostEngineInit, by which point [UT] is registered and fully loaded.
		FCoreDelegates::OnPostEngineInit.AddLambda([]()
		{
			IOnlineSubsystem::ReloadDefaultSubsystem();
			UE_LOG_ONLINE(Warning, TEXT("OnlineSubsystemUT: reloaded default subsystem (post engine init)"));
		});
	}

	virtual void ShutdownModule() override
	{
		if (FOnlineSubsystemModule* OSS = FModuleManager::GetModulePtr<FOnlineSubsystemModule>("OnlineSubsystem"))
		{
			OSS->UnregisterPlatformService(UT_SUBSYSTEM);
		}
		delete UTFactory;
		UTFactory = nullptr;
	}
};

IMPLEMENT_MODULE(FOnlineSubsystemUTModule, OnlineSubsystemUT);
