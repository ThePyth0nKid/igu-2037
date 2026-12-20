// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"

/**
 * Alle Werte, die das Laufgefühl ausmachen. Sie stehen in Content/Daten/Bewegung.csv und lassen sich ohne Code ändern.
 * Meter, Sekunden und Grad, so wie in der Tabelle. Die Zahlen hier gelten nur, wenn in der Tabelle etwas fehlt.
 */
struct IGOULTRAUNIVERSUM_API FIguBewegung
{
	double GehenTempo = 1.6;
	double LaufenTempo = 4.5;
	double SprintTempo = 7.0;
	double Training = 0.0;
	double SprintTempoTrainiert = 10.0;
	double PusteUntrainiert = 4.0;
	double PusteTrainiert = 14.0;
	double PusteErholen = 6.0;
	double Anfahren = 11.0;
	double Bremsen = 12.0;
	double DrehenLaufen = 600.0;
	double DrehenSprint = 300.0;
	double Sprunghoehe = 1.1;
	double Schwerkraft = 1.8;
	double Luftsteuerung = 0.35;
	double Stufenhoehe = 0.4;
	double Schrittlaenge = 1.0;
	double Wippen = 0.3;
	double Vorlehnen = 15.0;
	double Kurvenlage = 8.0;
	double BrustDrehen = 24.0;
	double KameraAbstand = 3.4;
	double KameraAbstandSprint = 3.2;
	double KameraHoehe = 0.45;
	double KameraSchulter = 0.45;
	double Sichtwinkel = 80.0;
	double SichtwinkelSprint = 98.0;
	double KameraTraegheit = 5.0;
	double MausTempo = 1.0;
	double StickTempo = 190.0;

	/** Liest eine Tabelle. Mängel stehen danach in der Liste, fehlerhafte Werte bleiben auf dem Vorgabewert. */
	static FIguBewegung AusText(const FString& Text, TArray<FString>& Maengel);

	/** Liest die Datei neben dem Spiel, oder die aus -IguTabelle=<Datei>. Fehlt sie, gelten die Vorgaben, und der Mangel steht in der Liste. */
	static FIguBewegung AusDatei(TArray<FString>& Maengel, bool* bGelesen = nullptr);

	static FString Datei();
};
