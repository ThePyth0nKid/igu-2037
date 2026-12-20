// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguSpielmodus.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "IguAnzeige.h"
#include "IguKoerper.h"
#include "IguPlatz.h"
#include "IguTeststrecke.h"
#include "IguWaschraum.h"

AIguSpielmodus::AIguSpielmodus()
{
	DefaultPawnClass = AIguKoerper::StaticClass();
	HUDClass = AIguAnzeige::StaticClass();
}

void AIguSpielmodus::InitGame(const FString& Karte, const FString& Optionen, FString& Fehler)
{
	Super::InitGame(Karte, Optionen, Fehler);
	// Im Editor steht vor dem Namen noch ein Zusatz, darum nur das Ende vergleichen.
	if (GetWorld()->GetMapName().EndsWith(TEXT("Entry")))
	{
		Platz = GetWorld()->SpawnActor<AIguPlatz>();
		GetWorld()->SpawnActor<AIguTeststrecke>();
		GetWorld()->SpawnActor<AIguWaschraum>();
	}
}

APawn* AIguSpielmodus::SpawnDefaultPawnFor_Implementation(AController* Spieler, AActor* StartPunkt)
{
	if (!Platz)
	{
		return Super::SpawnDefaultPawnFor_Implementation(Spieler, StartPunkt);
	}
	FTransform Ort = Platz->StartOrt();
	const ACharacter* Vorlage = GetDefault<AIguKoerper>();
	// Zwei Zentimeter Luft, damit die Kapsel beim Start nicht im Boden steckt.
	Ort.AddToTranslation(FVector(0.0, 0.0, Vorlage->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0));
	return SpawnDefaultPawnAtTransform(Spieler, Ort);
}
