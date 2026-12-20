// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "IguSpielmodus.generated.h"

class AIguPlatz;

/** Baut auf der leeren Karte den Platz auf und stellt den Körper darauf. Andere Karten bringen alles selbst mit. */
UCLASS()
class IGOULTRAUNIVERSUM_API AIguSpielmodus : public AGameModeBase
{
	GENERATED_BODY()

public:
	AIguSpielmodus();

	virtual void InitGame(const FString& Karte, const FString& Optionen, FString& Fehler) override;
	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* Spieler, AActor* StartPunkt) override;

private:
	UPROPERTY() TObjectPtr<AIguPlatz> Platz;
};
