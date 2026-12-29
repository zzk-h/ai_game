#include "Shared/World/TownWalkMap.h"
#include "EngineUtils.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/WorldSettings.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"

namespace TownGrid
{
	constexpr int32 Step = 12;
	FIntPoint Cell(FVector P) { return {FMath::RoundToInt32(P.X / Step), FMath::RoundToInt32(P.Y / Step)}; }
	FVector Point(FIntPoint C) { return FVector(C.X * Step, C.Y * Step, 0); }

	struct FVisit
	{
		FIntPoint Cell;
		int32 Cost;
		int32 Rank;
		bool operator<(const FVisit& Other) const { return Rank < Other.Rank; }
	};
}

void UTownWalkMap::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	const FString Map = World.GetMapName();
	if (!Map.EndsWith(TEXT("L_ToyTown_Residential_v3")) && !Map.EndsWith(TEXT("L_ToyTown_Meadow_v4"))) return;
	// Expand the authored town and its boundary together. Keep pawn clearance in world units.
	Scale = Map.EndsWith(TEXT("Avenue_L_ToyTown_Meadow_v4")) ? 2.65 : 1.0;
	AActor* Surface = World.SpawnActor<AActor>();
	auto Box = [&](FVector Center, FVector Extent, bool bWall)
	{
		// CharacterMovement can reference its movement base over the network.
		// Only the floor is a base. Give it the same stable path in every world.
		UBoxComponent* Shape = bWall ? NewObject<UBoxComponent>(Surface) :
			NewObject<UBoxComponent>(World.GetWorldSettings(), TEXT("TownStreetFloor"), RF_Transient);
		if (!bWall) Shape->SetNetAddressable();
		Shape->SetMobility(EComponentMobility::Static);
		Shape->SetCanEverAffectNavigation(false);
		Shape->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Shape->SetCollisionObjectType(ECC_WorldStatic);
		Shape->SetCollisionResponseToAllChannels(ECR_Ignore);
		Shape->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Shape->SetGenerateOverlapEvents(false);
		Shape->InitBoxExtent(Extent);
		Shape->SetWorldLocation(Center);
		Shape->RegisterComponent();
		// Dedicated servers use this grid for safe resident spawns and GM travel.
		if (!bWall) return;
		// Include the capsule radius and turning clearance in the planner only.
		FBox Area = FBox::BuildAABB(Center, Extent).ExpandBy(17);
		Clearance.Add(Area);
		const FIntPoint Min = TownGrid::Cell(Area.Min), Max = TownGrid::Cell(Area.Max);
		for (int X = Min.X; X <= Max.X; ++X)
			for (int Y = Min.Y; Y <= Max.Y; ++Y)
				Blocked.Add(FIntPoint(X, Y));
	};
	Box(FVector(0,0,-15), FVector(1800*Scale,1800*Scale,15), false);
	// A closed ring just outside the 169 authored cells.
	for (int R = -8; R <= 8; ++R)
		for (int Q = -8; Q <= 8; ++Q)
			if (FMath::Max3(FMath::Abs(R), FMath::Abs(Q), FMath::Abs(R+Q)) == 8)
				Box(FVector((200*Q + 100*R)*Scale, 173.20508*R*Scale, 70), FVector(103*Scale,94*Scale,72), true);

	int32 Count = 0, WaterStrips = 0;
	for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
	{
		UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
		if (!Mesh || !Mesh->GetStaticMesh()) continue;
		const FString Id = Mesh->GetStaticMesh()->GetName();
		if (Scale > 1.0 && Id == TEXT("building_tavern_red"))
		{
			// Door and last step from avenue_lanes.py. Use the facade's rotation,
			// not the differently scaled collision proxy's bounding box.
			ShopStep = It->GetActorLocation() + It->GetActorRotation().RotateVector(FVector(28,87.72,0)*1.85);
			UE_LOG(LogTemp,Display,TEXT("[Shop] step=%s"),*ShopStep->ToString());
		}
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FVector Center = Mesh->Bounds.Origin;
		FVector Size = Mesh->Bounds.BoxExtent;
		if (It->ActorHasTag(TEXT("MeadowWaterBlock")))
		{
			// v4 water strips come from the same height field as the visible shore.
			Water.Add(FBox::BuildAABB(FVector(Center.X,Center.Y,0),FVector(Size.X,Size.Y,0)));
			++WaterStrips;
		}
		else if (Id == TEXT("hex_water")) Size = FVector(99,92,0);
		else if (Id.StartsWith(TEXT("building_")) && Id != TEXT("building_grain")) Size *= 0.77;
		else if (Id.StartsWith(TEXT("tree")) || Id.StartsWith(TEXT("hills"))) Size *= 0.63;
		else if (Id.StartsWith(TEXT("crate")) || Id.StartsWith(TEXT("rock")) || Id == TEXT("sack") ||
			Id == TEXT("barrel") || Id == TEXT("wheelbarrow") || Id == TEXT("tent")) Size *= 0.86;
		else continue;
		Center.Z = 70;
		Size.Z = 72;
		Box(Center, Size, true);
		++Count;
	}
	UE_LOG(LogTemp, Display, TEXT("[Town] Ground obstacles=%d waterStrips=%d walkCells=%d"), Count, WaterStrips, Blocked.Num());
}

bool UTownWalkMap::AtShop(FVector Point) const
{
	return ShopStep.IsSet() && FMath::Abs(Point.Z-ShopStep->Z)<75 &&
		FVector::DistSquared2D(Point,ShopStep.GetValue()) <= FMath::Square(63.);
}

bool UTownWalkMap::IsNearWater(FVector Position, double Radius) const
{
	Position.Z = 0;
	for (const FBox& Strip : Water)
		if (Strip.ComputeSquaredDistanceToPoint(Position) <= FMath::Square(Radius)) return true;
	return false;
}

bool UTownWalkMap::Clear(FVector A, FVector B) const
{
	for (const FBox& Box : Clearance)
		if (FMath::LineBoxIntersection(Box, A, B, B-A)) return false;
	return true;
}

bool UTownWalkMap::FindRoute(FVector Start, FVector Goal, TArray<FVector>& Out) const
{
	using namespace TownGrid;
	const int32 Limit = FMath::CeilToInt(130.0 * Scale);
	Out.Reset();
	Start.Z = Goal.Z = 0;
	if (Clearance.IsEmpty() || Goal.ContainsNaN() || Goal.GetAbsMax() > Limit * Step) return false;
	// Reject points beyond the closed radius-eight ring before exploring the entire interior.
	const double R = Goal.Y / (173.20508 * Scale);
	const double Q = Goal.X / (200. * Scale) - R * .5;
	if (FMath::Max3(FMath::Abs(R), FMath::Abs(Q), FMath::Abs(R+Q)) >= 8.) return false;
	if (Clear(Start, Goal)) { Out.Add(Goal); return true; }
	const FIntPoint From = Cell(Start), To = Cell(Goal);
	if (Blocked.Contains(To) || !Clear(Point(To), Goal) || !Clear(Start, Point(From))) return false;

	// Eight-way A* with octile distance. Never cut across blocked corners.
	TArray<FVisit> Open;
	TMap<FIntPoint, int32> Costs;
	TMap<FIntPoint, FIntPoint> Previous;
	Costs.Add(From, 0);
	Open.HeapPush(FVisit{From, 0, 0});
	while (!Open.IsEmpty())
	{
		FVisit V;
		Open.HeapPop(V, EAllowShrinking::No);
		if (V.Cost != Costs.FindChecked(V.Cell)) continue;
		if (V.Cell == To)
		{
			TArray<FVector> Reverse;
			Reverse.Add(Goal);
			for (FIntPoint P = To; P != From; P = Previous.FindChecked(P)) Reverse.Add(Point(P));
			Reverse.Add(Point(From));
			while (!Reverse.IsEmpty())
			{
				int32 I = 0;
				while (I < Reverse.Num() && !Clear(Start, Reverse[I])) ++I;
				if (I == Reverse.Num()) { Out.Reset(); return false; }
				Start = Reverse[I];
				Out.Add(Start);
				Reverse.SetNum(I, EAllowShrinking::No);
			}
			return true;
		}
		for (int X = -1; X <= 1; ++X)
		for (int Y = -1; Y <= 1; ++Y)
		{
			const FIntPoint P = V.Cell + FIntPoint(X,Y);
			if ((!X && !Y) || FMath::Abs(P.X)>Limit || FMath::Abs(P.Y)>Limit || Blocked.Contains(P)) continue;
			if (X && Y && (Blocked.Contains({P.X,V.Cell.Y}) || Blocked.Contains({V.Cell.X,P.Y}))) continue;
			const int G = V.Cost + (X && Y ? 14 : 10);
			if (const int* Old = Costs.Find(P); Old && *Old <= G) continue;
			Costs.Add(P,G);
			Previous.Add(P,V.Cell);
			const int DX = FMath::Abs(To.X-P.X), DY = FMath::Abs(To.Y-P.Y);
			Open.HeapPush(FVisit{P,G,G + 10*FMath::Max(DX,DY) + 4*FMath::Min(DX,DY)});
		}
	}
	return false;
}
