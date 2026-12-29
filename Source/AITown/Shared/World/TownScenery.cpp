#include "Shared/World/TownScenery.h"
#include "Components/InstancedStaticMeshComponent.h"

ATownScenery::ATownScenery()
{
	Pieces = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Pieces"));
	SetRootComponent(Pieces);
	Pieces->SetMobility(EComponentMobility::Static);
	Pieces->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pieces->SetGenerateOverlapEvents(false);
	Pieces->SetCanEverAffectNavigation(false);
}
