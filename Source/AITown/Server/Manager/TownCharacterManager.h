#pragma once

#include "CoreMinimal.h"

class ATownCharacter;
struct FTownResident;

struct FTownCharacterManager
{
	bool Register(ATownCharacter& Actor, int64 Id, const FTownResident& Data);
	void Unregister(ATownCharacter& Actor);
	ATownCharacter* Find(int64 Id, int64 Instance = 0) const;
	ATownCharacter* FindPublic(int64 Instance) const;
	TArray<ATownCharacter*> OnlinePlayers() const;
	TArray<ATownCharacter*> All() const;
	TArray<ATownCharacter*> Nearby(FVector Center, double Radius) const;

  private:
	int64 Sequence = 0;
	TMap<int64, TWeakObjectPtr<ATownCharacter>> ById;
	TMap<int64, TWeakObjectPtr<ATownCharacter>> ByPublic;
};
