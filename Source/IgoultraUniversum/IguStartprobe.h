// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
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
 * -IguNurGehen     Statt der Runde: langsam geradeaus, wenden, zurück, stehen bleiben.
 * -IguRundum=<1|2|3> Statt der Runde: geradeaus gehen, laufen oder sprinten, und die Kamera fährt einmal um ihn herum.
 * -IguDrehen=<Grad> So weit fährt sie dabei, 0 heißt: Sie bleibt, wo -IguBlick sie hinstellt.
 * -IguLicht        Statt der Runde: in den Waschraum gehen, den losen Draht stecken, Licht machen, in den Spiegel schauen.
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

	/** Geradeaus in einer Gangart, die Kamera fährt dabei um ihn herum. */
	bool RenneRundum(AIguKoerper& Koerper, float Zeit);

	/** Macht Licht im Waschraum, mit denselben Aufrufen wie Maus und Tasten. */
	bool MacheLicht(AIguKoerper& Koerper, float Zeit);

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
	/** Mit dieser Etappe geht es los, er steht dann schon an ihrem Anfang. */
	int32 AbEtappe = 0;
	double Blick = 0.0;
	double KameraGier = 0.0;
	double Steht = 0.0;
	int32 Rundum = 0;
	bool bLicht = false;
	int32 LichtSchritt = 0;
	double LichtUhr = 0.0;
	double LichtAmpere = 0.0;
	double RundumGrad = 360.0;
	double RundumZeit = 0.0;
	double Schnellstes = 0.0;
};
