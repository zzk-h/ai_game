#include "Server/Network/TownPublisher.h"
#include "Server/Core/TownServer.h"
#include "Shared/Network/TownPlayerController.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Engine/World.h"

void FTownPublisher::Owner(ATownCharacter& A)
{
	if (auto* PC = R.Sessions.Receiver(A))
	{
		PC->ShopPrices = R.Trade.ShopPrices;
		PC->ShopPrices.Role = A.Stats().Profession;
		PC->MealRules = R.Survival.MealRules;
		PC->PublishProfile(A.Stats());
		R.NPCs.PublishRoster(*PC);
	}
}
void FTownPublisher::Merchant()
{
	auto* NPC = R.NPCs.Afu();
	if (!NPC)
		return;
	auto& GS = R.State();
	auto& E = GS.Encounter;
	E.Merchant = NPC;
	E.Power = NPC->GetEffectivePower();
	E.SafeUntil =
	    GS.GetServerWorldTimeSeconds() + FMath::Max<int64>(0, NPC->SafeUntil - FDateTime::UtcNow().ToUnixTimestamp());
	E.bBusy = NPC->IsDead() || R.Writes.MerchantBusy() || R.Combat.Busy(R.NPCs.AfuId);
	auto& Board = R.Trade.Market.Board;
	if (Board.Day && R.Trade.ShopPrices.Board.Version != NPC->Version())
	{
		Board.Version = NPC->Version();
		R.Trade.ShopPrices.Board = Board;
		for (auto* A : R.Characters.OnlinePlayers())
			if (auto* PC = R.Sessions.Receiver(*A))
				PC->ShopPrices.Board = Board;
	}
	GS.ForceNetUpdate();
}
void FTownPublisher::Farm(ATownCharacter& A, const FString& Text)
{
	if (auto* PC = R.Sessions.Receiver(A))
		PC->ClientFarmMessage(Text);
}
void FTownPublisher::Sale(ATownCharacter& A, int64 Request, const FString& Text, int32 Balance)
{
	if (auto* PC = R.Sessions.Receiver(A))
		PC->ClientTradeResult(Request, Text, Balance);
}
void FTownPublisher::Bid(ATownCharacter& A, int64 Request, const FTownBid& State, const FString& Text)
{
	if (auto* PC = R.Sessions.Receiver(A))
		PC->ClientBid(Request, State, Text);
}
void FTownPublisher::Meal(ATownCharacter& A, const FString& Text, uint8 Item)
{
	if (auto* PC = R.Sessions.Receiver(A))
		PC->ClientEatResult(Text, Item);
}
void FTownPublisher::Rob(ATownCharacter& A, bool Won, const FString& Text)
{
	if (auto* PC = R.Sessions.Receiver(A))
		PC->ClientRob(Won, Text);
}
void FTownPublisher::GM(ATownCharacter& A, const FString& Text)
{
	if (auto* PC = R.Sessions.Receiver(A))
		PC->ClientGMReply(Text);
}
