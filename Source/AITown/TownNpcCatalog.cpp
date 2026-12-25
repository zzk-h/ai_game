#include "TownNpcCatalog.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	bool ReadVector(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Obj.IsValid() || !Obj->TryGetArrayField(Field, Values) || !Values || Values->Num() != 3)
		{
			return false;
		}
		Out = FVector((*Values)[0]->AsNumber(), (*Values)[1]->AsNumber(), (*Values)[2]->AsNumber());
		return !Out.ContainsNaN();
	}

	bool RequireString(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, FString& Out, FString& Error)
	{
		if (!Obj->TryGetStringField(Field, Out) || Out.IsEmpty())
		{
			Error = FString::Printf(TEXT("missing/empty '%s'"), Field);
			return false;
		}
		return true;
	}
}

FString FTownNpcCatalog::GetContentPath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("AITown/Data/NpcProfiles.json"));
}

bool FTownNpcCatalog::LoadFromContent(int64 StartGameSeconds, TArray<FTownNpcDefinition>& OutDefinitions, FString& OutError)
{
	OutDefinitions.Reset();
	OutError.Reset();
	const FString Path = GetContentPath();
	FString Raw;
	if (!FFileHelper::LoadFileToString(Raw, *Path))
	{
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Raw);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = FString::Printf(TEXT("invalid JSON in %s"), *Path);
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Rows = nullptr;
	if (!Root->TryGetArrayField(TEXT("npcs"), Rows) || !Rows || Rows->IsEmpty())
	{
		OutError = TEXT("missing non-empty 'npcs' array");
		return false;
	}

	TSet<FName> SeenIds;
	TSet<int32> SeenSlots;
	for (int32 Index = 0; Index < Rows->Num(); ++Index)
	{
		const TSharedPtr<FJsonObject> Obj = (*Rows)[Index]->AsObject();
		if (!Obj.IsValid())
		{
			OutError = FString::Printf(TEXT("npcs[%d] is not an object"), Index);
			return false;
		}
		FTownNpcDefinition Def;
		FString IdText, ArchetypeText, VisualText, RoleText;
		if (!RequireString(Obj, TEXT("NpcId"), IdText, OutError) ||
			!RequireString(Obj, TEXT("DisplayName"), Def.DisplayName, OutError) ||
			!RequireString(Obj, TEXT("ArchetypeId"), ArchetypeText, OutError) ||
			!RequireString(Obj, TEXT("VisualKey"), VisualText, OutError))
		{
			OutError = FString::Printf(TEXT("npcs[%d] %s"), Index, *OutError);
			return false;
		}
		Def.NpcId = FName(*IdText);
		Def.ArchetypeId = FName(*ArchetypeText);
		Def.VisualKey = FName(*VisualText);
		if (SeenIds.Contains(Def.NpcId) || Def.NpcId.IsNone())
		{
			OutError = FString::Printf(TEXT("duplicate/invalid NpcId '%s'"), *IdText);
			return false;
		}
		SeenIds.Add(Def.NpcId);

		double Number = 0.0;
		int32 Offset = 0;
		if (!Obj->TryGetNumberField(TEXT("HomeSlot"), Number) || Number != FMath::RoundToDouble(Number))
		{
			OutError = FString::Printf(TEXT("%s invalid HomeSlot"), *IdText);
			return false;
		}
		Def.HomeSlot = static_cast<int32>(Number);
		if (Def.HomeSlot <= 0 || SeenSlots.Contains(Def.HomeSlot))
		{
			OutError = FString::Printf(TEXT("%s invalid/duplicate HomeSlot %d"), *IdText, Def.HomeSlot);
			return false;
		}
		SeenSlots.Add(Def.HomeSlot);
		if (!ReadVector(Obj, TEXT("SpawnLocation"), Def.SpawnLocation) ||
			!Obj->TryGetNumberField(TEXT("SpawnYaw"), Number))
		{
			OutError = FString::Printf(TEXT("%s invalid SpawnLocation/SpawnYaw"), *IdText);
			return false;
		}
		Def.SpawnYaw = static_cast<float>(Number);
		if (!Obj->TryGetNumberField(TEXT("SpawnOffsetSeconds"), Number))
		{
			OutError = FString::Printf(TEXT("%s missing SpawnOffsetSeconds"), *IdText);
			return false;
		}
		Offset = static_cast<int32>(Number);
		Def.SpawnAtGameSeconds = StartGameSeconds + Offset;
		if (!Obj->TryGetNumberField(TEXT("DespawnOffsetSeconds"), Number))
		{
			OutError = FString::Printf(TEXT("%s missing DespawnOffsetSeconds"), *IdText);
			return false;
		}
		Offset = static_cast<int32>(Number);
		Def.DespawnAtGameSeconds = StartGameSeconds + Offset;
		if (Def.DespawnAtGameSeconds <= Def.SpawnAtGameSeconds)
		{
			OutError = FString::Printf(TEXT("%s despawn must be after spawn"), *IdText);
			return false;
		}

		// Optional work-trip profile: all fields must be present together.
		const bool bHasRole = Obj->TryGetStringField(TEXT("WorkplaceId"), RoleText);
		if (bHasRole)
		{
			Def.WorkplaceId = FName(*RoleText);
			double Speed = 0.0;
			if (Def.WorkplaceId.IsNone() ||
				!ReadVector(Obj, TEXT("WorkplaceLocation"), Def.WorkplaceLocation) ||
				!Obj->TryGetNumberField(TEXT("DepartToWorkOffsetSeconds"), Number) ||
				!Obj->TryGetNumberField(TEXT("WalkSpeedCmPerSecond"), Speed) || Speed <= 0.0)
			{
				OutError = FString::Printf(TEXT("%s invalid work-trip profile"), *IdText);
				return false;
			}
			Def.DepartToWorkAtGameSeconds = StartGameSeconds + static_cast<int64>(Number);
			Def.WalkSpeedCmPerSecond = static_cast<float>(Speed);
			if (Def.DepartToWorkAtGameSeconds < Def.SpawnAtGameSeconds || Def.DepartToWorkAtGameSeconds >= Def.DespawnAtGameSeconds)
			{
				OutError = FString::Printf(TEXT("%s departure must be between spawn and despawn"), *IdText);
				return false;
			}
			if (Obj->TryGetNumberField(TEXT("LeaveWorkOffsetSeconds"), Number))
			{
				Def.LeaveWorkAtGameSeconds = StartGameSeconds + static_cast<int64>(Number);
				if (Def.LeaveWorkAtGameSeconds <= Def.DepartToWorkAtGameSeconds || Def.LeaveWorkAtGameSeconds >= Def.DespawnAtGameSeconds)
				{
					OutError = FString::Printf(TEXT("%s leave-work time must be between departure and despawn"), *IdText);
					return false;
				}
			}
		}
		OutDefinitions.Add(MoveTemp(Def));
	}
	return true;
}
