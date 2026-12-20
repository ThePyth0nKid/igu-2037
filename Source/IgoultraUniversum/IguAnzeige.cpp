// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguAnzeige.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "IguWaschraum.h"
#include "Misc/CommandLine.h"

void AIguAnzeige::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas)
	{
		return;
	}
	// Die ersten Sekunden steht da, was man ausprobieren kann. Nicht in Aufnahmen.
	if (GetWorld()->GetTimeSeconds() < 12.0 && !FString(FCommandLine::Get()).Contains(TEXT("IguStartprobe=")))
	{
		Schreibe(TEXT("L: Waschraum      F: andere Figur      R: zurück zum Start"), Canvas->ClipX * 0.5, Canvas->ClipY * 0.94, Canvas->ClipY / 1080.0 * 1.8);
	}
	for (TActorIterator<AIguWaschraum> Es(GetWorld()); Es; ++Es)
	{
		const double Hoehe = Canvas->ClipY;
		const FString Text = Es->Untertitel();
		if (!Text.IsEmpty())
		{
			// Am Kasten liegen unten die losen Drähte, darum steht der Satz dort oben.
			Schreibe(Text, Canvas->ClipX * 0.5, Hoehe * (Es->IstNah() ? 0.09 : 0.88), Hoehe / 1080.0 * 2.3);
		}
		if (Es->IstNah())
		{
			Schreibe(TEXT("Linke Maustaste halten: Draht ziehen      E: zurück"), Canvas->ClipX * 0.5, Hoehe * 0.965, Hoehe / 1080.0 * 1.4);
		}
		if (Es->ZeigeBenutzen())
		{
			const FVector Ort = Project(Es->KastenOrt() + FVector(0.0, -10.0, 22.0));
			// Hinter der Kamera gibt es keinen Ort im Bild.
			if (Ort.Z > 0.0)
			{
				Schreibe(TEXT("E  Benutzen"), Ort.X, Ort.Y, Hoehe / 1080.0 * 1.8);
			}
		}
	}
}

void AIguAnzeige::Schreibe(const FString& Text, double X, double Y, double Groesse)
{
	constexpr int32 ZeileLang = 60;
	TArray<FString> Zeilen;
	FString Rest = Text;
	while (Rest.Len() > ZeileLang)
	{
		int32 Schnitt = INDEX_NONE;
		if (!Rest.Left(ZeileLang).FindLastChar(TEXT(' '), Schnitt))
		{
			break;
		}
		Zeilen.Add(Rest.Left(Schnitt));
		Rest.RightChopInline(Schnitt + 1);
	}
	Zeilen.Add(Rest);

	UFont* Schrift = GEngine->GetLargeFont();
	float Breite = 0.f;
	float Hoch = 0.f;
	for (const FString& Zeile : Zeilen)
	{
		float B = 0.f;
		float H = 0.f;
		GetTextSize(Zeile, B, H, Schrift, Groesse);
		Breite = FMath::Max(Breite, B);
		Hoch = FMath::Max(Hoch, H);
	}
	const double Rand = 0.6 * Hoch;
	const double Oben = Y - Hoch * Zeilen.Num() * 0.5;
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.62f), X - Breite * 0.5 - Rand, Oben - Rand * 0.5, Breite + 2.0 * Rand, Hoch * Zeilen.Num() + Rand);
	for (int32 I = 0; I < Zeilen.Num(); ++I)
	{
		float B = 0.f;
		float H = 0.f;
		GetTextSize(Zeilen[I], B, H, Schrift, Groesse);
		DrawText(Zeilen[I], FLinearColor(0.95f, 0.95f, 0.92f), X - B * 0.5, Oben + I * Hoch, Schrift, Groesse);
	}
}
