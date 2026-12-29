#include "Server/Manager/TownCharacterManager.h"
#include "Shared/Character/TownPlayerPawn.h"

bool FTownCharacterManager::Register(ATownCharacter& A, int64 Id, const FTownResident& Data)
{
	if (Id == 0 || Data.Id != Id || Find(Id) || A.Id() != 0 || Data.bNPC == A.IsA<ATownPlayerPawn>() || !A.HasAuthority() || !Data.Profile.IsValid())
		return false;
	A.CharacterId = Id;
	A.SafeUntil = Data.SafeUntil;
	A.bNPC = Data.bNPC;
	A.PublicId = ++Sequence;
	A.Profile = Data.Profile;
	A.Nickname = Data.Nickname;
	A.Revision = Data.Revision;
	A.SetProfessionLook(Data.Profile.Profession);
	A.RefreshMovement();
	ById.Add(Id, &A);
	ByPublic.Add(A.Instance(), &A);
	return true;
}

void FTownCharacterManager::Unregister(ATownCharacter& A)
{
	if (ById.FindRef(A.Id()).HasSameIndexAndSerialNumber(TWeakObjectPtr<ATownCharacter>(&A)))
		ById.Remove(A.Id());
	ByPublic.Remove(A.Instance());
}

ATownCharacter* FTownCharacterManager::Find(int64 Id, int64 Instance) const
{
	auto* A = ById.FindRef(Id).Get();
	return A && (!Instance || A->Instance() == Instance) ? A : nullptr;
}
ATownCharacter* FTownCharacterManager::FindPublic(int64 Instance) const
{
	return ByPublic.FindRef(Instance).Get();
}
TArray<ATownCharacter*> FTownCharacterManager::OnlinePlayers() const
{
	TArray<ATownCharacter*> Players;
	for (const auto& Pair : ById)
		if (auto* Pawn = Cast<ATownPlayerPawn>(Pair.Value.Get()))
			Players.Add(Pawn);
	return Players;
}

TArray<ATownCharacter*> FTownCharacterManager::All() const
{
	TArray<ATownCharacter*> Result;
	for (const auto& Pair : ById)
		if (auto* Actor = Pair.Value.Get())
			Result.Add(Actor);
	return Result;
}
TArray<ATownCharacter*> FTownCharacterManager::Nearby(FVector Center, double Radius) const
{
	TArray<ATownCharacter*> Result;
	for (auto* A : All())
		if (FVector::DistSquared2D(Center, A->GetActorLocation()) <= FMath::Square(Radius))
			Result.Add(A);
	return Result;
}
