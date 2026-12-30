#pragma once

#include "Server/AI/Core/AgentBase.h"

struct FTownServerRuntime;
struct FTownWorkReceipt;
class ATownNpcPawn;

struct FTownAgentConfig
{
	FString Persona, Model;
	bool Enabled=false;
};

class FTownNpcAgent : public AgentCore::FAgentBase
{
public:
	FTownNpcAgent(FTownServerRuntime& InRuntime, AgentCore::FAgentScheduler& SchedulerRef,
	              const FString& Key, const ATownNpcPawn& NPC, const FTownAgentConfig& Config);
	bool IsAlive() const;
	void Receipt(const FTownWorkReceipt& Work);
	FString Sense() const;
	FString Recent() const;
	void BuildView(struct FTownAgentView& Out,double Now) const;
protected:
	TSharedPtr<FJsonObject> CollectEnvironment() const override;
	const TArray<AgentCore::FActionDefinition>& GetActionDefinitions() const override;
	bool NeedsImmediateDecision() const override { return OwnsQuote(); }
	const TArray<AgentCore::FActionDefinition>& GetImmediateDefinitions() const override;
	bool Available() const override;
	bool NeedsPlan() const override;
	FString ValidateAction(const AgentCore::FStep& Step) const override;
	int64 ExecuteAction(const AgentCore::FStep& Step) override;
	FString DispatchFailure(const AgentCore::FStep& Step) const override;
	void CancelAction(int64 Serial) override;
	int64 ContextKey() const override;
	FString InvalidationReason() const override;
	void ReleaseIntent() override;
	bool CanPreplan(const AgentCore::FStep& LastStep) const override;

private:
	FTownServerRuntime& R;
	int64 Id, Instance;
	int32 LastSite=INDEX_NONE;
	int64 LastReady=0, Buyer=0, Token=0, AvoidBuyer=0;
	double AvoidUntil=0;
	bool OwnsQuote() const;
	void AvoidFailedBuyer();
	int32 SiteOf(const AgentCore::FStep& Step) const;
	ATownNpcPawn* InterestedBuyer(int64 Target,uint8 Item) const;
	ATownNpcPawn* Actor() const;
};
