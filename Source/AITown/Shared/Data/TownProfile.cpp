#include "Shared/Data/TownProfile.h"

FTownProfile FTownProfile::Create()
{
	FTownProfile P;
	P.Profession = FMath::RandHelper(ProfessionCount);
	P.Power = FMath::RandRange(1, MaxAttribute - 1);
	P.Skill = MaxAttribute - P.Power;
	P.Hearts = MaxHearts;
	P.Coins = 20;
	return P;
}

const TCHAR* FTownProfile::ProfessionName() const
{
	const TCHAR* Names[] = {TEXT("农民"), TEXT("渔民"), TEXT("商人"), TEXT("警察"), TEXT("强盗")};
	return Profession < UE_ARRAY_COUNT(Names) ? Names[Profession] : TEXT("");
}

const TCHAR* FTownProfile::ItemName(uint8 Item)
{
	switch (Item)
	{
	case 1: return TEXT("小麦");
	case 2: return TEXT("鲜鱼");
	case 3: return TEXT("普通面包");
	case 4: return TEXT("高级面包");
	default: return nullptr;
	}
}

bool FTownProfile::IsValid() const
{
	if (Profession >= ProfessionCount || Power < 1 || Power >= MaxAttribute || Skill != MaxAttribute-Power ||
		Hearts < 0 || Hearts > MaxHearts || Stamina < 0 || Stamina > MaxStamina ||
		Coins < 0 || Bag.Num() > Capacity || !Meals.Valid()) return false;
	for (const auto& Stack : Bag)
		if (!ItemName(Stack.Item) || Stack.Count < 1 || Stack.Count > StackLimit) return false;
	return true;
}

int32 FTownProfile::CountItem(uint8 Item) const
{
	int32 Total = 0;
	for (const auto& Stack : Bag)
		if (Stack.Item == Item) Total += Stack.Count;
	return Total;
}

int32 FTownProfile::RoomFor(uint8 Item) const
{
	if (!ItemName(Item)) return 0;
	int32 Free = (Capacity - Bag.Num()) * StackLimit;
	for (const auto& Stack : Bag)
		if (Stack.Item == Item) Free += StackLimit - Stack.Count;
	return Free;
}

bool FTownProfile::ChangeItem(uint8 Item, int32 Delta)
{
	if (!ItemName(Item) || !Delta) return false;
	if (Delta < 0)
	{
		if (Delta < -CountItem(Item)) return false;
		for (int32 I = Bag.Num()-1; I >= 0 && Delta; --I)
		{
			if (Bag[I].Item != Item) continue;
			const int32 Take = FMath::Min(-Delta, Bag[I].Count);
			Bag[I].Count -= Take;
			Delta += Take;
			if (!Bag[I].Count) Bag.RemoveAt(I);
		}
		return true;
	}

	if (Delta > RoomFor(Item)) return false;
	for (auto& Stack : Bag)
	{
		if (Stack.Item != Item) continue;
		const int32 Add = FMath::Min(Delta, StackLimit - Stack.Count);
		Stack.Count += Add;
		Delta -= Add;
	}
	while (Delta > 0)
	{
		FTownStack& Stack = Bag.AddDefaulted_GetRef();
		Stack.Item = Item;
		Stack.Count = FMath::Min(Delta, StackLimit);
		Delta -= Stack.Count;
	}
	return true;
}

bool FTownProfile::SpendStamina(int32 Cost)
{
	if (Cost <= 0 || Cost > Stamina) return false;
	Stamina -= Cost;
	return true;
}

bool FTownProfile::ChangeCoins(int32 Delta)
{
	const int64 Balance = int64(Coins) + Delta;
	if (!Delta || Balance < 0 || Balance > MAX_int32) return false;
	Coins = int32(Balance);
	return true;
}
