// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguBewegung.h"

#include "Algo/Find.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
	/** Ein Wert der Tabelle mit den Grenzen, in denen das Spiel noch funktioniert. */
	struct FZeile
	{
		const TCHAR* Name;
		double FIguBewegung::* Wert;
		double Min;
		double Max;
	};

	const FZeile Zeilen[] = {
		{TEXT("GehenTempo"), &FIguBewegung::GehenTempo, 0.3, 4.0},
		{TEXT("LaufenTempo"), &FIguBewegung::LaufenTempo, 1.0, 8.0},
		{TEXT("SprintTempo"), &FIguBewegung::SprintTempo, 2.0, 15.0},
		{TEXT("Training"), &FIguBewegung::Training, 0.0, 100.0},
		{TEXT("SprintTempoTrainiert"), &FIguBewegung::SprintTempoTrainiert, 2.0, 15.0},
		{TEXT("PusteUntrainiert"), &FIguBewegung::PusteUntrainiert, 0.5, 120.0},
		{TEXT("PusteTrainiert"), &FIguBewegung::PusteTrainiert, 0.5, 600.0},
		{TEXT("PusteErholen"), &FIguBewegung::PusteErholen, 0.5, 120.0},
		{TEXT("Anfahren"), &FIguBewegung::Anfahren, 1.0, 100.0},
		{TEXT("Bremsen"), &FIguBewegung::Bremsen, 1.0, 100.0},
		{TEXT("DrehenLaufen"), &FIguBewegung::DrehenLaufen, 30.0, 3000.0},
		{TEXT("DrehenSprint"), &FIguBewegung::DrehenSprint, 30.0, 3000.0},
		{TEXT("Sprunghoehe"), &FIguBewegung::Sprunghoehe, 0.1, 5.0},
		{TEXT("Schwerkraft"), &FIguBewegung::Schwerkraft, 0.2, 5.0},
		{TEXT("Luftsteuerung"), &FIguBewegung::Luftsteuerung, 0.0, 1.0},
		{TEXT("Stufenhoehe"), &FIguBewegung::Stufenhoehe, 0.05, 0.8},
		{TEXT("Schrittlaenge"), &FIguBewegung::Schrittlaenge, 0.5, 1.6},
		{TEXT("Wippen"), &FIguBewegung::Wippen, 0.0, 1.5},
		{TEXT("Vorlehnen"), &FIguBewegung::Vorlehnen, 0.0, 30.0},
		{TEXT("Kurvenlage"), &FIguBewegung::Kurvenlage, 0.0, 30.0},
		{TEXT("BrustDrehen"), &FIguBewegung::BrustDrehen, 0.0, 80.0},
		{TEXT("KameraAbstand"), &FIguBewegung::KameraAbstand, 0.5, 10.0},
		{TEXT("KameraAbstandSprint"), &FIguBewegung::KameraAbstandSprint, 0.5, 10.0},
		{TEXT("KameraHoehe"), &FIguBewegung::KameraHoehe, -0.5, 2.0},
		{TEXT("KameraSchulter"), &FIguBewegung::KameraSchulter, -1.5, 1.5},
		{TEXT("Sichtwinkel"), &FIguBewegung::Sichtwinkel, 50.0, 120.0},
		{TEXT("SichtwinkelSprint"), &FIguBewegung::SichtwinkelSprint, 50.0, 120.0},
		{TEXT("KameraTraegheit"), &FIguBewegung::KameraTraegheit, 0.5, 50.0},
		{TEXT("MausTempo"), &FIguBewegung::MausTempo, 0.05, 10.0},
		{TEXT("StickTempo"), &FIguBewegung::StickTempo, 20.0, 720.0},
	};
}

FIguBewegung FIguBewegung::AusText(const FString& Text, TArray<FString>& Maengel)
{
	FIguBewegung Ergebnis;
	TSet<FString> Gesehen;
	TArray<FString> Alle;
	Text.ParseIntoArrayLines(Alle);
	for (int32 Nr = 1; Nr < Alle.Num(); ++Nr)
	{
		TArray<FString> Felder;
		Alle[Nr].ParseIntoArray(Felder, TEXT(";"), false);
		if (Felder.Num() < 2)
		{
			Maengel.Add(FString::Printf(TEXT("Zeile %d: zu wenige Spalten"), Nr + 1));
			continue;
		}
		const FString Name = Felder[0].TrimStartAndEnd();
		const FZeile* Zeile = Algo::FindByPredicate(Zeilen, [&Name](const FZeile& Z) { return Name == Z.Name; });
		if (!Zeile)
		{
			Maengel.Add(FString::Printf(TEXT("Zeile %d: „%s“ kennt das Spiel nicht"), Nr + 1, *Name));
			continue;
		}
		if (Gesehen.Contains(Name))
		{
			Maengel.Add(FString::Printf(TEXT("Zeile %d: „%s“ steht doppelt da"), Nr + 1, *Name));
			continue;
		}
		Gesehen.Add(Name);

		// Deutsche Schreibweise erlauben: 1,6 und 1.6 sind dasselbe.
		const FString Zahl = Felder[1].TrimStartAndEnd().Replace(TEXT(","), TEXT("."));
		double Wert = 0.0;
		if (!LexTryParseString(Wert, *Zahl) || !FMath::IsFinite(Wert))
		{
			Maengel.Add(FString::Printf(TEXT("„%s“: „%s“ ist keine Zahl"), *Name, *Felder[1]));
			continue;
		}
		const double Begrenzt = FMath::Clamp(Wert, Zeile->Min, Zeile->Max);
		if (Begrenzt != Wert)
		{
			Maengel.Add(FString::Printf(TEXT("„%s“: %g liegt außerhalb von %g bis %g, genommen wird %g"), *Name, Wert, Zeile->Min, Zeile->Max, Begrenzt));
		}
		Ergebnis.*(Zeile->Wert) = Begrenzt;
	}
	for (const FZeile& Zeile : Zeilen)
	{
		if (!Gesehen.Contains(Zeile.Name))
		{
			Maengel.Add(FString::Printf(TEXT("„%s“ fehlt in der Tabelle"), Zeile.Name));
		}
	}
	// Gehen, Laufen und Sprint müssen in dieser Reihenfolge schneller werden, sonst rennt er mit Gehhaltung.
	if (Ergebnis.LaufenTempo < Ergebnis.GehenTempo * 1.2 || Ergebnis.SprintTempo < Ergebnis.LaufenTempo * 1.1)
	{
		Ergebnis.LaufenTempo = FMath::Max(Ergebnis.LaufenTempo, Ergebnis.GehenTempo * 1.2);
		Ergebnis.SprintTempo = FMath::Max(Ergebnis.SprintTempo, Ergebnis.LaufenTempo * 1.1);
		Maengel.Add(FString::Printf(TEXT("Die Tempi müssen steigen: Gehen, Laufen, Sprint. Genommen werden %.1f, %.1f und %.1f"), Ergebnis.GehenTempo, Ergebnis.LaufenTempo, Ergebnis.SprintTempo));
	}
	if (Ergebnis.SprintTempoTrainiert < Ergebnis.SprintTempo)
	{
		Maengel.Add(FString::Printf(TEXT("SprintTempoTrainiert ist mit %.1f kleiner als SprintTempo mit %.1f. Training bringt so nichts"), Ergebnis.SprintTempoTrainiert, Ergebnis.SprintTempo));
		Ergebnis.SprintTempoTrainiert = Ergebnis.SprintTempo;
	}
	return Ergebnis;
}

FIguBewegung FIguBewegung::AusDatei(TArray<FString>& Maengel, bool* bGelesen)
{
	FString Text;
	FString Quelle = Datei();
	FParse::Value(FCommandLine::Get(), TEXT("IguTabelle="), Quelle);
	const bool bOk = FFileHelper::LoadFileToString(Text, *Quelle);
	if (bGelesen)
	{
		*bGelesen = bOk;
	}
	if (!bOk)
	{
		Maengel.Add(FString::Printf(TEXT("%s lässt sich nicht lesen, es gelten die Vorgaben"), *Quelle));
		return FIguBewegung();
	}
	return AusText(Text, Maengel);
}

FString FIguBewegung::Datei()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Daten/Bewegung.csv"));
}
