#include "Server/Gameplay/Action/TownNpcAction.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/World/TownWalkMap.h"
#include "Engine/World.h"

int64 FTownNpcAction::BuyFood(ATownNpcPawn& NPC, uint8 Item, int32 Quantity)
{
	FOrderData Food;
	Food.Item=Item;
	Food.Quantity=Quantity;
	Food.Quote=R.Trade.ShopPrices.Price(true,Item);
	return StartOrder(NPC,ETownWork::BuyFood,Food);
}

int64 FTownNpcAction::Eat(ATownNpcPawn& NPC, uint8 Item, uint8 Choice)
{
	FOrderData Food;
	Food.Item=Item;
	Food.Choice=Choice;
	Food.Meal=R.Survival.MealRules.At(R.Calendar.Clock.Now().TotalMinutes).Id;
	return StartOrder(NPC,ETownWork::Eat,Food);
}
