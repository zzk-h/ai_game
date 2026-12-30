#include "Server/AI/Town/TownAgentManager.h"
#include "Server/AI/Model/DeepSeekProvider.h"
#include "Server/AI/Town/TownMockDecisions.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Engine/World.h"
#include "Shared/Network/TownPlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace TownAgent
{
	static bool LoadProfiles(TMap<FString,FTownAgentConfig>& Profiles)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
		if (!FFileHelper::LoadFileToString(Text,*FPaths::Combine(FPaths::ProjectConfigDir(),TEXT("TownAgents.json"))) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Root) || !Root ||
			!Root->TryGetArrayField(TEXT("Agents"),Rows)) return false;
		for (const auto& Row : *Rows)
		{
			if (!Row || Row->Type!=EJson::Object) return false;
			const auto Obj=Row->AsObject();
			FTownAgentConfig Profile;
			FString Key;
			if (!Obj->TryGetStringField(TEXT("SpawnKey"),Key) || Key.IsEmpty() || Profiles.Contains(Key) ||
				!Obj->TryGetStringField(TEXT("Persona"),Profile.Persona) || Profile.Persona.IsEmpty() || Profile.Persona.Len()>1024 ||
				!Obj->TryGetStringField(TEXT("Model"),Profile.Model) ||
				(Profile.Model!=TEXT("Mock/Meal") && Profile.Model!=TEXT("Mock/FishFirst") && !AgentCore::FDeepSeekProvider::Supports(Profile.Model)) ||
				!Obj->HasTypedField<EJson::Boolean>(TEXT("Enabled")) || !Obj->TryGetBoolField(TEXT("Enabled"),Profile.Enabled))
				return false;
			Profiles.Add(Key,MoveTemp(Profile));
		}
		return true;
	}
}

FTownAgentManager::FTownAgentManager(FTownServerRuntime& Owner)
	: FTownModule(Owner), Scheduler(MakeUnique<AgentCore::FDeepSeekProvider>(&TownAgent::MockDecision,AgentCore::CreateDeepSeekHttp()))
{
}

void FTownAgentManager::Start()
{
	if (R.World()->GetNetMode()!=NM_DedicatedServer) return;
	if (!TownAgent::LoadProfiles(Profiles))
	{
		Profiles.Reset();
		UE_LOG(LogTemp,Warning,TEXT("[Agent] Invalid TownAgents.json, decisions disabled"));
		return;
	}
	R.Actions.OnFinished.AddRaw(this,&FTownAgentManager::Finished);
}

void FTownAgentManager::Attach(const FString& Key, ATownNpcPawn& NPC)
{
	const auto* Profile=Profiles.Find(Key);
	if (!Profile) return;
	TakeOver(NPC.Id());
	if (Key==TEXT("resident_002")) Dialogue.Bind(NPC);
	auto& Agent=Agents.Add(NPC.Id(),MakeUnique<FTownNpcAgent>(R,Scheduler,Key,NPC,*Profile));
	if (Profile->Enabled && Agent->IsAlive()) Agent->Start(AgentCore::EMode::Auto);
	UE_LOG(LogTemp,Display,TEXT("[Agent] attached %s instance=%lld model=%s enabled=%d"),
		*Key,NPC.Instance(),*Profile->Model,Agent->Enabled());
}

void FTownAgentManager::Finished(const FTownWorkReceipt& Work)
{
	if (auto* Agent=Find(Work.Id)) Agent->Receipt(Work);
}

void FTownAgentManager::Tick()
{
	if (Agents.IsEmpty()) return;
	const double Now=FPlatformTime::Seconds();
	Scheduler.Tick(Now);
	Dialogue.Tick(R,Scheduler,Now);
	for (const auto& Pair : Agents)
	{
		auto& Agent=*Pair.Value;
		if (!Agent.Enabled()) continue;
		if (!Agent.IsAlive()) Agent.Stop();
		else Agent.Tick(Now,R.Calendar.Clock.Now().TotalMinutes);
	}
	if (Now<NextRefresh) return;
	NextRefresh=Now+.25;
	for (const auto& Pair : R.Sessions.Connections)
	{
		auto* PC=Pair.Key;
		if (!PC || !PC->WatchedAgent) continue;
		const auto* Agent=Find(PC->WatchedAgent);
		if (!Agent || !PC->CanUseGM() || !R.Sessions.Resolve(PC) || !R.NPCs.Find(PC->WatchedAgent))
		{
			PC->WatchedAgent=0;
			PC->GmAgent={};
			continue;
		}
		Agent->BuildView(PC->GmAgent,Now);
	}
}

void FTownAgentManager::Stop()
{
	R.Actions.OnFinished.RemoveAll(this);
	Dialogue.Cancel(R,Scheduler,0);
	for (const auto& Pair : Agents) Pair.Value->Stop();
	Agents.Reset();
	Profiles.Reset();
}

FTownNpcAgent* FTownAgentManager::Find(int64 Id) const
{
	const auto* Entry=Agents.Find(Id);
	return Entry ? Entry->Get() : nullptr;
}

void FTownAgentManager::TakeOver(int64 Id)
{
	Dialogue.Cancel(R,Scheduler,Id);
	if (auto* Agent=Find(Id); Agent && Agent->Enabled()) Agent->Stop();
}

FString FTownAgentManager::Command(int64 Id, const FString& Op)
{
	using AgentCore::EMode;
	auto* Agent=Find(Id);
	if (!Agent) return TEXT("居民尚未绑定 Agent，请检查配置");
	if (Op==TEXT("info")) return Agent->Describe();
	if (Op==TEXT("deepseek") || Op==TEXT("pro") || Op==TEXT("mock"))
	{
		const auto* Key=R.NPCs.ByKey.FindKey(Id);
		const auto* Profile=Key ? Profiles.Find(*Key) : nullptr;
		const FString Local=Profile && Profile->Model.StartsWith(TEXT("Mock/")) ? Profile->Model : FString(TEXT("Mock/Meal"));
		const FString Name=Op==TEXT("mock") ? Local : FString(Op==TEXT("pro") ? TEXT("DeepSeek/Pro") : TEXT("DeepSeek/Flash"));
		if (!Agent->SetModel(Name)) return TEXT("请先用 npc ai @ off 停止当前决策");
		return Agent->Describe();
	}
	if (Op==TEXT("sense")) return Agent->Sense();
	if (Op==TEXT("memory")) return Agent->Recent();
	if (Op==TEXT("plan")) return Agent->DescribePlan();
	if (Op==TEXT("persona")) return Agent->GetMemory().Persona;
	if (Op==TEXT("rules")) return Agent->GetMemory().Rules;
	if (Op==TEXT("history")) return Agent->Recent();
	if (Op==TEXT("queue") || Op==TEXT("instant") || Op==TEXT("feedback") || Op==TEXT("timing") || Op==TEXT("env"))
	{
		FTownAgentView View;
		Agent->BuildView(View,FPlatformTime::Seconds());
		if (Op==TEXT("queue")) return View.Plan+TEXT("\n")+FString::Join(View.Steps,TEXT("\n"))+TEXT("\n")+View.Candidate;
		if (Op==TEXT("instant")) return View.Instant;
		if (Op==TEXT("feedback")) return View.Feedback;
		if (Op==TEXT("env")) return View.Environment;
		return View.Timing+TEXT("\n")+View.Calls;
	}
	if (Op==TEXT("off") || Op==TEXT("cancel"))
	{
		Dialogue.Cancel(R,Scheduler,Id);
		Agent->Stop();
		return TEXT("决策已停止，已提交的结算仍将完成");
	}
	if (Op!=TEXT("once") && Op!=TEXT("preview") && Op!=TEXT("on") && Op!=TEXT("replan"))
		return TEXT("npc ai @ info / rules / persona / sense / env / memory / history / plan / queue / instant / feedback / timing / once / preview / on / off / replan / deepseek / pro / mock");
	if (!Agent->IsAlive()) return TEXT("居民不在场或已死亡");
	if (Op==TEXT("replan"))
	{
		Agent->Replan();
		return Agent->Describe();
	}
	if (!Agent->Start(Op==TEXT("on") ? EMode::Auto : Op==TEXT("preview") ? EMode::Preview : EMode::Once))
		return TEXT("已有计划，请先停止或重新规划");
	return Agent->Describe();
}
