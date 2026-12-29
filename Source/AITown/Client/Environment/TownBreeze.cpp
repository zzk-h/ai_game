#include "Client/Environment/TownBreeze.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

void FTownBreeze::Initialize(UWorld& World)
{
	auto* Params = LoadObject<UMaterialParameterCollection>(nullptr,TEXT("/Game/AITown/Art/Breeze/MPC_TownWind.MPC_TownWind"));
	if (!Params) return;
	Field = World.GetParameterCollectionInstance(Params);
	for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
	{
		if (!It->ActorHasTag(TEXT("MeadowWaterBlock"))) continue;
		FBox Box = It->GetComponentsBoundingBox(true);
		Box.Min.Z = -1000;
		Box.Max.Z = 1000;
		Water.Add(Box);
	}
	UE_LOG(LogTemp, Display, TEXT("[Breeze] Local water guides=%d"),Water.Num());
}

bool FTownBreeze::NearestWater(FVector Point, float Radius, FVector& Hit) const
{
	double Best = Radius*Radius;
	bool Found = false;
	for (const FBox& Box : Water)
	{
		const FVector Q = Box.GetClosestPointTo(Point);
		const double D = FVector::DistSquared2D(Q,Point);
		if (D > Best) continue;
		Best = D;
		Found = true;
		Hit = Q;
	}
	return Found;
}

void FTownBreeze::TouchWater(FVector Point)
{
	FVector Hit;
	if (!NearestWater(Point, 2.f, Hit)) return;
	Waves[NextWave] = {Hit, 0.f, 1.f};
	NextWave = (NextWave+1)%4;
	UE_LOG(LogTemp,Verbose,TEXT("[Breeze] Water tap %s"), *Hit.ToString());
}

void FTownBreeze::Tick(APlayerController& PC, float Delta)
{
	auto* Params = Field.Get();
	if (!Params) return;
	Elapsed += Delta;
	if (Elapsed < .033f) return;
	Delta = Elapsed;
	Elapsed = 0;
	SinceWave += Delta;
	for (auto& Wave : Waves) Wave.Age += Delta;
	for (auto& Step : Steps) Step.Age += Delta;
	// Bounded, fading footprints. Prefer the local pawn, then nearby visible proxies.
	auto Stamp = [&](APawn& Pawn) {
		const FVector Point = Pawn.GetActorLocation();
		const float Speed = Pawn.GetVelocity().Size2D();
		if (Speed < 3.f) return;
		for (const auto& Step : Steps)
			if (Step.Age < .12f && FVector::DistSquared2D(Step.Point,Point)<100) return;
		Steps[NextStep] = {Point,0.f,FMath::Clamp(Speed/90.f,.42f,1.f)};
		NextStep = (NextStep+1)%6;
#if WITH_DEV_AUTOMATION_TESTS
		if (NextStep==0)
			UE_LOG(LogTemp,VeryVerbose,TEXT("[Breeze] Footprint %s speed=%.1f"), *Point.ToString(),Speed);
#endif
		if (SinceWave < .39f) return;
		FVector Hit;
		if (!NearestWater(Point, 56.f, Hit)) return;
		const FVector Inward = (Hit-Point).GetSafeNormal2D();
		Waves[NextWave] = {Hit+Inward*13,0.f,.65f};
		NextWave = (NextWave+1)%4;
		SinceWave = 0;
		UE_LOG(LogTemp,Verbose,TEXT("[Breeze] Foot at shore %s"), *Hit.ToString());
	};
	if (APawn* Local = PC.GetPawn())
	{
		Stamp(*Local);
		Refresh -= Delta;
		if (Refresh<=0)
		{
			Refresh=.5f;
			Pawns.Reset();
			for (TActorIterator<APawn> It(PC.GetWorld()); It; ++It) Pawns.Add(*It);
		}
		for (const auto& Weak : Pawns)
		{
			APawn* Other = Weak.Get();
			if (Other && Other!=Local && Other->WasRecentlyRendered(.35f) &&
				FVector::DistSquared2D(Local->GetActorLocation(),Other->GetActorLocation()) < 1600*1600)
				Stamp(*Other);
		}
	}
	static const FName BendNames[] = {TEXT("Bend0"),TEXT("Bend1"),TEXT("Bend2"),TEXT("Bend3"),TEXT("Bend4"),TEXT("Bend5")};
	static const FName RingNames[] = {TEXT("Ring0"),TEXT("Ring1"),TEXT("Ring2"),TEXT("Ring3")};
	for (int32 I=0; I<6; ++I)
	{
		const auto& V = Steps[I];
		if (V.Age-Delta>.78f) continue;
		const float Weight = V.Strength * (1-FMath::SmoothStep(.08f,.78f,V.Age));
		Params->SetVectorParameterValue(BendNames[I],FLinearColor(V.Point.X,V.Point.Y,Weight,0));
	}
	for (int32 I=0; I<4; ++I)
	{
		const auto& V = Waves[I];
		if (V.Age-Delta>1.5f) continue;
		Params->SetVectorParameterValue(RingNames[I],FLinearColor(V.Point.X,V.Point.Y,V.Age,V.Strength));
	}
}
