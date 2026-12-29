#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TownScenery.generated.h"

// Editor-placed, noninteractive scenery. One editable instance list per model.
UCLASS()
class AITOWN_API ATownScenery : public AActor
{
	GENERATED_BODY()
public:
	ATownScenery();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Town")
	TObjectPtr<class UInstancedStaticMeshComponent> Pieces;
};
