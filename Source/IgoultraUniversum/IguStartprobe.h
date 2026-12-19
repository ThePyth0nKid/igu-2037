// IGU 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "IguStartprobe.generated.h"

class AIguKoerper;

/**
 * Prüft das fertige Spiel ohne Editor. Läuft nur mit -IguStartprobe=<Datei.json>.
 * Misst nach einer Anlaufzeit die Bildzeiten, schreibt den Bericht, macht ein Bild und beendet das Spiel.
 *
 * -IguRunde        Ein Autopilot läuft dabei die Teststrecke ab, mit denselben Eingaben wie ein Mensch.
 * -IguEtappen=<n>  Nur die ersten n Etappen der Runde.
 * -IguBlick=<Grad> Kamera um so viel zur Seite gedreht, 90 zeigt ihn von der Seite.
 */
UCLASS()
class IGOULTRAUNIVERSUM_API UIguStartprobe : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Aussen) const override;
	virtual void Initialize(FSubsystemCollectionBase& Sammlung) override;
	virtual void Tick(float Zeit) override;
	virtual TStatId GetStatId() const override;

private:
	void SchreibeBericht() const;

	/** Ein Bild der Runde. Gibt true zurück, wenn er am Ende steht. */
	bool RenneRunde(AIguKoerper& Koerper, float Zeit);

	FString Datei;
	TArray<double> Bildzeiten;
	/** Der Anlauf endet erst, wenn Zeit und Bilder erreicht sind. Beim ersten Start steht das Spiel kurz, weil die Grafikkarte Shader baut. */
	double Anlauf = 4.0;
	int32 AnlaufBilder = 120;
	int32 AnlaufGezaehlt = 0;
	double AnlaufLaengstesBild = 0.0;
	double MessBeginn = 0.0;
	double Messdauer = 10.0;
	double StartZeit = 0.0;
	double LetzteZeit = 0.0;
	double Ladezeit = 0.0;
	double BerichtZeit = 0.0;
	bool bGestartet = false;

	bool bRunde = false;
	int32 Etappe = 0;
	int32 Etappen = 1000;
	double Blick = 0.0;
	double KameraGier = 0.0;
	double Steht = 0.0;
	double Schnellstes = 0.0;
};
