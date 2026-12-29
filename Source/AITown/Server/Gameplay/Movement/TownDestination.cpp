#include "Server/Gameplay/Movement/TownMovement.h"
#include "Server/Core/TownServer.h"
#include "Shared/Character/TownNpcPawn.h"
#include "Shared/Network/TownGameState.h"
#include "Shared/World/TownWalkMap.h"
#include "Engine/World.h"

bool FTownMovement::Plan(ATownNpcPawn& NPC, FOrder& Order, TArray<FVector>& Route) const
{
	const auto* Map = R.World()->GetSubsystem<UTownWalkMap>();
	if (!Map) return false;
	const FVector Start = NPC.GetActorLocation();
	struct FSpot { FVector Position; int32 Site = INDEX_NONE; };
	TArray<FSpot> Spots;
	const auto Kind = Order.Goal.Kind;
	switch (Kind)
	{
	case ETownGoal::Shop:
		for (auto P : TownDestination::Shop(*Map)) Spots.Add({P});
		break;
	case ETownGoal::Lake:
	case ETownGoal::Farm:
	{
		const auto& Beds = R.State().GetBeds();
		for (int32 I=0; I<Beds.Num(); ++I)
		{
			if (Order.Goal.SiteIndex!=INDEX_NONE && I!=Order.Goal.SiteIndex) continue;
			const auto& B = Beds[I];
			if (B.bFishing != (Kind==ETownGoal::Lake) || B.Roots.IsEmpty()) continue;
			const FVector P = B.bFishing ? B.Roots[0] : B.Center;
			if (R.State().InReach(I,P)) Spots.Add({P,I});
			if (!B.bFishing)
				for (int J=0; J<B.Roots.Num(); J+=FMath::Max(1,B.Roots.Num()/4))
					Spots.Add({B.Roots[J],I});
		}
		Spots.Sort([Start](const FSpot& A,const FSpot& B) {
			return FVector::DistSquared2D(Start,A.Position)<FVector::DistSquared2D(Start,B.Position);
		});
		break;
	}
	case ETownGoal::Actor:
	{
		auto* Other = R.Characters.FindPublic(Order.Goal.TargetInstance);
		if (!Other || Other==&NPC || Other->IsDead()) return false;
		Order.LastTarget = Other->GetActorLocation();
		const auto Facing = (Start-Order.LastTarget).GetSafeNormal2D();
		const FVector Offset = Facing.IsNearlyZero() ? FVector::ForwardVector : Facing;
		for (double Radius : {62., 48., 80.})
			for (int I=0; I<12; ++I)
				Spots.Add({Order.LastTarget + Radius * Offset.RotateAngleAxis(30.f*((I%2)?(I+1)/2:-I/2),FVector::UpVector)});
		break;
	}
	case ETownGoal::Home:
	case ETownGoal::Police:
	{
		const auto* Key=R.NPCs.ByKey.FindKey(NPC.Id());
		if (!Key) return false;
		const auto* Home=R.NPCs.Homes.Find(Kind==ETownGoal::Home ? *Key : FString(TEXT("resident_004")));
		if (!Home) return false;
		Spots.Add({*Home});
		for (int I=0; I<8; ++I)
			Spots.Add({*Home+FVector(42,0,0).RotateAngleAxis(45.f*I,FVector::UpVector)});
		break;
	}
	default:
		Spots.Add({Order.Goal.Point});
	}
	// Keep separate standing spots when possible. Pawn collision stays identical to player movement.
	const auto Actors = R.Characters.All();
	auto Occupied = [&](FVector P) {
		for (auto* A : Actors)
			if (A!=&NPC && FVector::DistSquared2D(A->GetActorLocation(),P)<32.*32.) return true;
		for (const auto& Pair : Active)
			if (Pair.Key!=NPC.Id() && FVector::DistSquared2D(Pair.Value.End,P)<32.*32.) return true;
		return false;
	};
	for (int Pass=0; Pass<2; ++Pass)
		for (const auto& Spot : Spots)
		{
			if ((Kind!=ETownGoal::Point && Occupied(Spot.Position)) != (Pass==1)) continue;
			if (!Map->FindRoute(Start,Spot.Position,Route)) continue;
			Order.Site = Spot.Site;
			Order.End = Spot.Position;
			return true;
		}
	return false;
}

bool FTownMovement::Reached(const ATownNpcPawn& NPC, const FOrder& Order) const
{
	const FVector Here = NPC.GetActorLocation();
	switch (Order.Goal.Kind)
	{
	case ETownGoal::Shop: return R.World()->GetSubsystem<UTownWalkMap>()->AtShop(Here);
	case ETownGoal::Lake:
	case ETownGoal::Farm: return R.State().InReach(Order.Site,Here);
	case ETownGoal::Actor:
	{
		const auto* Target=R.Characters.FindPublic(Order.Goal.TargetInstance);
		if (!Target || Target->IsDead()) return false;
		const double Distance=FVector::DistSquared2D(Here,Target->GetActorLocation());
		return Distance>=40.*40. && Distance<=90.*90.;
	}
	default: return FVector::DistSquared2D(Here,Order.End)<36.;
	}
}
