#include "Server/Manager/TownNpcManager.h"
#include "Server/Core/TownServer.h"
#include "Server/Core/TownGameModeBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/World/TownWalkMap.h"
#include "Async/Async.h"
#include "Engine/World.h"

#include "Shared/Network/TownPlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

ATownNpcPawn* FTownNpcManager::Afu() const { return Find(AfuId); }

ATownNpcPawn* FTownNpcManager::Find(int64 Id) const
{
	return Ids.Contains(Id) ? Cast<ATownNpcPawn>(R.Characters.Find(Id)) : nullptr;
}

ATownNpcPawn* FTownNpcManager::FindBySpawnKey(const FString& Key) const
{
	return Find(ByKey.FindRef(Key));
}

bool FTownNpcManager::Walkable(FVector P) const
{
	const auto* Grid=R.World()->GetSubsystem<UTownWalkMap>();
	TArray<FVector> Route;
	return Grid && !P.ContainsNaN() && P.Z>=25 && P.Z<=45 &&
		Grid->FindRoute(FVector(120,208,31),P,Route);
}

bool FTownNpcManager::ChooseSpot(FVector& P,int64 Ignore) const
{
	for(int Ring=0; Ring<=12; ++Ring)
		for(int I=0; I<(Ring ? 12:1); ++I)
		{
			const auto Goal=P+FVector(Ring*18.,0,0).RotateAngleAxis(30.f*I,FVector::UpVector);
			bool Free=true;
			for (auto* A : R.Characters.Nearby(Goal,35))
				if (A->Id()!=Ignore) {Free=false;break;}
			if (Free && Walkable(Goal)) {P=Goal;return true;}
		}
	return false;
}

void FTownNpcManager::PublishRoster(ATownPlayerController& PC) const
{
	if (!PC.CanUseGM() || PC.GmNpcIds==Ids) return;
	PC.GmNpcNames.Reset();
	PC.GmNpcIds.Reset();
	for(int64 Id:Ids)
		if (auto* A=Find(Id))
		{
			PC.GmNpcIds.Add(Id);
			PC.GmNpcNames.Add(A->DisplayName());
		}
	PC.ForceNetUpdate();
}

void FTownNpcManager::InitializeNPCs()
{
	R.State().Encounter.Rules.Load();
	FString Text;
	TSharedPtr<FJsonObject> Config;
	const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;
	if(!FFileHelper::LoadFileToString(Text,*FPaths::Combine(FPaths::ProjectConfigDir(),TEXT("TownResidents.json"))) ||
	   !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Config) || !Config.IsValid() ||
	   !Config->TryGetArrayField(TEXT("Residents"),Rows))
	{
		UE_LOG(LogTemp,Error,TEXT("[Residents] Invalid TownResidents.json"));
		return;
	}
	TArray<TPair<FString,FTownResident>> Seeds;
	TSet<FString> Keys;
	for(const auto& Row:*Rows)
	{
		const auto Obj=Row->AsObject();
		FString Key,Name;
		int32 Role=-1;
		FTownResident Data;
		if(!Obj || !Obj->TryGetStringField(TEXT("SpawnKey"),Key) || Key.IsEmpty() || Key.Len()>48 || Keys.Contains(Key) ||
			!Obj->TryGetStringField(TEXT("Name"),Name) || Name.IsEmpty() || Name.Len()>12 ||
			!Obj->TryGetNumberField(TEXT("Profession"),Role) || Role<0 || Role>=FTownProfile::ProfessionCount ||
			!Obj->TryGetNumberField(TEXT("X"),Data.Position.X) || !Obj->TryGetNumberField(TEXT("Y"),Data.Position.Y) ||
			!Obj->TryGetNumberField(TEXT("Yaw"),Data.Yaw))
		{
			UE_LOG(LogTemp,Error,TEXT("[Residents] Invalid or duplicate entry %s"),*Key);
			return;
		}
		Keys.Add(Key);
		Data.Position.Z=31;
		Data.Nickname=Name;
		Data.Profile=FTownProfile::Create();
		Data.Profile.Profession=uint8(Role);
		Data.bNPC=true;
		Homes.Add(Key,Data.Position);
		Seeds.Emplace(Key,Data);
	}
	if(!Keys.Contains(TEXT("resident_001")))
	{
		UE_LOG(LogTemp,Error,TEXT("[Residents] Missing merchant spawn"));
		return;
	}
	Loading=true;
	Async(EAsyncExecution::ThreadPool,[Weak=R.Weak(),DB=R.Writes.Store,Seeds=MoveTemp(Seeds)]() mutable {
		FTownMarket Market;
		for (auto& Seed:Seeds)
		{
			const auto Defaults=Seed.Value;
			if (!DB.LoadNPC(Seed.Key,Seed.Value,Seed.Key==TEXT("resident_001") ? &Market:nullptr,true))
			{
				UE_LOG(LogTemp,Error,TEXT("[Residents] Load failed %s"),*Seed.Key);
				AsyncTask(ENamedThreads::GameThread,[Weak]{ if(auto S=Weak.Pin()) S->NPCs.Loading=false; });
				return;
			}
			if (Seed.Value.Position.IsZero())
			{
				Seed.Value.Position=Defaults.Position;
				Seed.Value.Yaw=Defaults.Yaw;
			}
		}
		AsyncTask(ENamedThreads::GameThread,[Weak,Seeds=MoveTemp(Seeds),Market] {
			if(auto S=Weak.Pin())
			{
				S->NPCs.Loading=false;
				for(const auto& Seed:Seeds) S->NPCs.SpawnNPC(Seed.Key,Seed.Value,Market);
				for(auto* A:S->Characters.OnlinePlayers())
					if(auto* PC=S->Sessions.Receiver(*A)) S->NPCs.PublishRoster(*PC);
			}
		});
	});
}

void FTownNpcManager::SpawnNPC(const FString& Key,FTownResident Data,const FTownMarket& Market)
{
	if (ByKey.Contains(Key) || R.Characters.Find(Data.Id)) return;
	if (!ChooseSpot(Data.Position))
	{
		UE_LOG(LogTemp,Error,TEXT("[Residents] Unreachable %s"),*Key);
		return;
	}
	auto* A=R.World()->SpawnActor<ATownNpcPawn>(Data.Position,FRotator(0,Data.Yaw,0));
	if (!A || !R.Characters.Register(*A,Data.Id,Data))
	{
		if (A) A->Destroy();
		UE_LOG(LogTemp,Error,TEXT("[Residents] Spawn failed %s"),*Key);
		return;
	}
	A->bAlwaysRelevant=true;
	A->GetCharacterMovement()->AddTickPrerequisiteActor(&R.Mode);
	A->RefreshMovement();
	Ids.Add(Data.Id);
	ByKey.Add(Key,Data.Id);
	if(Key==TEXT("resident_001"))
	{
		AfuId=Data.Id;
		R.Trade.ApplyMarket(Market);
		R.Publish.Merchant();
	}
	R.Agents.Attach(Key,*A);
	UE_LOG(LogTemp,Display,TEXT("[Residents] %s id=%lld name=%s role=%d rev=%lld pos=%s coins=%d stamina=%d wheat=%d"),
		*Key,Data.Id,*Data.Nickname,Data.Profile.Profession,Data.Revision,*A->GetActorLocation().ToString(),Data.Profile.Coins,Data.Profile.Stamina,Data.Profile.CountItem(1));
}

void FTownNpcManager::Reload(int64 Id,int64 Requester)
{
	auto* A=Find(Id);
	auto* Key=ByKey.FindKey(Id);
	const auto Token=A && Key ? R.Writes.Fence.Reserve({Id}):0;
	if (!Token) return;
	R.Agents.TakeOver(Id);
	R.Trade.Interrupt(A->Instance());
	R.Actions.Cancel(*A);
	R.Movement.Stop(Id,ETownMoveResult::Interrupted);
	if (Id==AfuId) R.Publish.Merchant();
	Async(EAsyncExecution::ThreadPool,[Weak=R.Weak(),DB=R.Writes.Store,Name=*Key,Id,Token,Requester,Instance=A->Instance()]{
		FTownResident Data;
		FTownMarket Market;
		const bool OK=DB.LoadNPC(Name,Data,Name==TEXT("resident_001")?&Market:nullptr,false);
		AsyncTask(ENamedThreads::GameThread,[Weak,Data,Market,Id,Instance,Token,Requester,OK]{
			auto S=Weak.Pin();
			if (!S || !S->Writes.Fence.Owns(Token,{Id})) return;
			auto* Actor=S->Characters.Find(Id,Instance);
			const bool Loaded=OK && Actor && Data.Id==Id && Data.Revision>=Actor->Version();
			if (Loaded)
			{
				Actor->Profile=Data.Profile;
				Actor->Revision=Data.Revision;
				Actor->SafeUntil=Data.SafeUntil;
				Actor->SetProfessionLook(Data.Profile.Profession);
				Actor->RefreshMovement();
				auto P=Data.Position;
				if (!P.IsZero() && S->NPCs.ChooseSpot(P,Id)) Actor->TeleportTo(P,FRotator(0,Data.Yaw,0));
				if(Id==S->NPCs.AfuId) S->Trade.ApplyMarket(Market);
			}
			S->Writes.Fence.Release(Token,{Id});
			if(Id==S->NPCs.AfuId) S->Publish.Merchant();
			if (auto* User=S->Characters.FindPublic(Requester))
				S->Publish.GM(*User,Loaded ? FString::Printf(TEXT("已读档  %s  ·  %d 金  ·  体力 %d"),*Data.Nickname,Data.Profile.Coins,Data.Profile.Stamina):FString(TEXT("读档失败，保留原状态")));
		});
	});
}

void FTownNpcManager::Despawn()
{
	for(int64 Id:Ids)
		if(auto* A=Find(Id)) {R.Characters.Unregister(*A); A->Destroy();}
	Ids.Reset();
	ByKey.Reset();
	AfuId=0;
}

void FTownNpcManager::UpdateFacing(double Now)
{
	auto* NPC = Afu();
	if (!NPC || R.Trade.HasBuyer() || !NPC->CanMove() || R.Movement.IsMoving(NPC->Id()) || R.Combat.Busy(R.NPCs.AfuId) || Now < NextTurn)
		return;
	NextTurn = Now + .45;
	float Best = FMath::Square(R.State().Duel().Rules.Radius + 15);
	FRotator Face=NPC->GetActorRotation();
	for (auto* A : R.Characters.OnlinePlayers())
	{
		if (A->IsDead())
			continue;
		const FVector D = A->GetActorLocation() - NPC->GetActorLocation();
		if (D.SizeSquared2D() < Best && D.SizeSquared2D() > 1)
		{
			Face = D.GetSafeNormal2D().Rotation();
			Best = D.SizeSquared2D();
		}
	}
	NPC->SetActorRotation(Face);
}
