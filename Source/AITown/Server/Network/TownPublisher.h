#pragma once

#include "Server/Core/TownModule.h"

class ATownCharacter;
struct FTownBid;

struct FTownPublisher : FTownModule
{
	using FTownModule::FTownModule;
	void Owner(ATownCharacter& A);
	void Merchant();
	void Farm(ATownCharacter& A, const FString& Text);
	void Sale(ATownCharacter& A, int64 Request, const FString& Text, int32 Balance);
	void Bid(ATownCharacter& A, int64 Request, const FTownBid& State, const FString& Text);
	void Meal(ATownCharacter& A, const FString& Text, uint8 Item);
	void Rob(ATownCharacter& A, bool Won, const FString& Text);
	void GM(ATownCharacter& A, const FString& Text);
};
