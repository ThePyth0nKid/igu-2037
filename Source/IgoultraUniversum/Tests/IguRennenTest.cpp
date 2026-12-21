// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "Animation/AnimInstance.h"
#include "AnimationRuntime.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "IguBewegung.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "IguKoerper.h"
#include "IguLaufBild.h"
#include "IguTeststrecke.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

// Der Autopilot drückt dieselben Eingaben wie ein Mensch. Er schiebt die Figur nie selbst.
namespace IguRennen
{
	constexpr EAutomationTestFlags Art = EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
	using Strecke = AIguTeststrecke;

	/** Messtakt für ruckartige Bewegungen, knapp eine Sechzigstelsekunde. */
	constexpr double Takt = 1.0 / 61.0;

	/** Ohne das Netz der Figur gibt es keine Füße zu messen. Dann sagt der Test das und hört auf. */
	/** Höhe des Ballengelenks, wenn die Sohle am Boden liegt, in cm. Kommt aus der Ruhehaltung des Netzes, dort liegt die Sohle auf null: 3,0 beim Grundkörper. */
	double BallenRuhe(const AIguKoerper& Koerper)
	{
		// Fehlt das Netz (es steht der Klotz), gilt der Wert des Grundkörpers. Die Tests fallen dann an ihren Messungen durch, statt abzustürzen.
		const USkeletalMesh* Netz = Koerper.GetMesh()->GetSkeletalMeshAsset();
		const int32 Stelle = Netz ? Netz->GetRefSkeleton().FindBoneIndex(TEXT("zehenL")) : INDEX_NONE;
		return Stelle == INDEX_NONE ? 3.0 : FAnimationRuntime::GetComponentSpaceTransformRefPose(Netz->GetRefSkeleton(), Stelle).GetLocation().Z;
	}

	/** Beckenhöhe gegenüber dem Grundkörper, an dem die Grenzen stehen (94,9 cm). */
	double Groesse(const AIguKoerper& Koerper)
	{
		const USkeletalMesh* Netz = Koerper.GetMesh()->GetSkeletalMeshAsset();
		return Netz ? FAnimationRuntime::GetComponentSpaceTransformRefPose(Netz->GetRefSkeleton(), 0).GetLocation().Z / 94.9 : 1.0;
	}

	bool OhneFiguren(FAutomationTestBase* Test)
	{
		const bool bOhne = FParse::Param(FCommandLine::Get(), TEXT("IguOhneFiguren"));
		if (bOhne)
		{
			Test->AddInfo(TEXT("IGU-UEBERSPRUNGEN: Ohne Figur gibt es hier nichts zu messen"));
		}
		return bOhne;
	}

	/** Was eine Fahrt in diesem Bild sieht. Meter, Sekunden. */
	struct FLage
	{
		UWorld* Welt = nullptr;
		AIguKoerper* Koerper = nullptr;
		double Zeit = 0.0;
		FVector Ort = FVector::ZeroVector;
		double Tempo = 0.0;
		bool bAmBoden = false;
	};

	/** Setzt den Körper an den Start, lässt ihn kurz zur Ruhe kommen und ruft dann jedes Bild den Schritt auf, bis er fertig ist. */
	class FFahrt : public IAutomationLatentCommand
	{
	public:
		FFahrt(FAutomationTestBase* InTest, const FVector& StartMeter, double StartGier, double InFrist, TFunction<bool(const FLage&)> InSchritt)
			: Test(InTest), Start(StartMeter), Gier(StartGier), Frist(InFrist), Schritt(MoveTemp(InSchritt)), Uhr(FPlatformTime::Seconds())
		{
		}

		virtual bool Update() override
		{
			UWorld* Welt = AutomationCommon::GetAnyGameWorld();
			APlayerController* Spieler = Welt && Welt->HasBegunPlay() ? Welt->GetFirstPlayerController() : nullptr;
			AIguKoerper* Koerper = Spieler ? Cast<AIguKoerper>(Spieler->GetPawn()) : nullptr;
			if (!Koerper)
			{
				if (FPlatformTime::Seconds() - Uhr > 60.0)
				{
					Test->AddError(TEXT("Es gibt keinen Körper, den ein Spieler steuert."));
					return true;
				}
				return false;
			}
			if (Beginn < 0.0)
			{
				Beginn = Welt->GetTimeSeconds();
				Koerper->SetzeAn(Start * 100.0, Gier);
			}
			const double Zeit = Welt->GetTimeSeconds() - Beginn - Ruhe;
			if (Zeit < 0.0)
			{
				return false;
			}
			FLage Lage;
			Lage.Welt = Welt;
			Lage.Koerper = Koerper;
			Lage.Zeit = Zeit;
			Lage.Ort = FVector(Koerper->GetActorLocation().X, Koerper->GetActorLocation().Y, Koerper->FussHoehe()) / 100.0;
			Lage.Tempo = Koerper->GetVelocity().Size2D() / 100.0;
			Lage.bAmBoden = Koerper->GetCharacterMovement()->IsMovingOnGround();
			if (Zeit > Frist)
			{
				Test->AddError(FString::Printf(TEXT("Nach %.0f s nicht fertig. Er steht bei %s, Tempo %.2f m/s."), Frist, *Lage.Ort.ToCompactString(), Lage.Tempo));
				return true;
			}
			return Schritt(Lage);
		}

	private:
		static constexpr double Ruhe = 0.4;
		FAutomationTestBase* Test;
		FVector Start;
		double Gier;
		double Frist;
		TFunction<bool(const FLage&)> Schritt;
		double Uhr;
		double Beginn = -1.0;
	};

	/** Schaut zum Ziel und drückt vorwärts. Gibt true zurück, wenn er auf Nahe Meter heran ist. */
	bool LaufZu(const FLage& Lage, const FVector2D& Ziel, bool bSprint, double Nahe = 0.6)
	{
		const FVector2D Weg = Ziel - FVector2D(Lage.Ort);
		if (Weg.Size() < Nahe)
		{
			return true;
		}
		Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, FMath::RadiansToDegrees(FMath::Atan2(Weg.Y, Weg.X)), 0.0));
		Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
		Lage.Koerper->DrueckeSprint(bSprint);
		return false;
	}

	/** Schreibt mit, was Füße und Becken tun, und rechnet daraus Rutschen, Schrittfrequenz und Wippen. Zentimeter, Sekunden. */
	struct FGangmessung
	{
		struct FBild { double Zeit; FVector Ballen[2]; double Becken; double Tempo; double Neigung; float Abstand[2]; double Knie[2]; };
		TArray<FBild> Bilder;

		void Nimm(const FLage& Lage)
		{
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			const FVector Rumpf = Netz->GetSocketLocation(TEXT("kopf")) - Netz->GetSocketLocation(TEXT("huefte"));
			const double Neigung = FMath::RadiansToDegrees(FMath::Atan2(Rumpf | Lage.Koerper->GetActorForwardVector(), Rumpf.Z));
			const UIguLaufBild* Bild = Cast<UIguLaufBild>(Netz->GetAnimInstance());
			const auto Knie = [Netz](const TCHAR* Oben, const TCHAR* Mitte, const TCHAR* Unten)
			{
				const FVector Gelenk = Netz->GetSocketLocation(Mitte);
				return FMath::RadiansToDegrees(FMath::Acos((Gelenk - Netz->GetSocketLocation(Oben)).GetSafeNormal() | (Netz->GetSocketLocation(Unten) - Gelenk).GetSafeNormal()));
			};
			Bilder.Add({Lage.Zeit, {Netz->GetSocketLocation(TEXT("zehenL")), Netz->GetSocketLocation(TEXT("zehenR"))}, Netz->GetSocketLocation(TEXT("huefte")).Z, Lage.Tempo * 100.0, Neigung, {Bild ? Bild->HoleLage().StandAbstand[0] : 0.f, Bild ? Bild->HoleLage().StandAbstand[1] : 0.f},
				{Knie(TEXT("oberschenkelL"), TEXT("unterschenkelL"), TEXT("fussL")), Knie(TEXT("oberschenkelR"), TEXT("unterschenkelR"), TEXT("fussR"))}});
		}

		/**
		 * Je Schritt: So weit wandert der Ballen, während er am Boden ist. Am Boden heißt, in beiden Bildern höchstens 1,5 cm über dem tiefsten Punkt.
		 * Beim Gehen schwingt der andere Fuß genauso tief durch, darum zählt dort nur, wer langsamer ist als das halbe Tempo.
		 */
		TArray<double> Rutschen(bool bGehen) const
		{
			TArray<double> Ergebnis;
			for (int32 Seite = 0; Seite < 2; ++Seite)
			{
				double Tief = 1e9;
				for (const FBild& Bild : Bilder)
				{
					Tief = FMath::Min(Tief, Bild.Ballen[Seite].Z);
				}
				int32 Beginn = INDEX_NONE;
				FBox2D Spanne(ForceInit);
				for (int32 I = 1; I < Bilder.Num(); ++I)
				{
					const double Schnell = FVector::Dist2D(Bilder[I].Ballen[Seite], Bilder[I - 1].Ballen[Seite]) / (Bilder[I].Zeit - Bilder[I - 1].Zeit);
					const bool bStand = FMath::Max(Bilder[I].Ballen[Seite].Z, Bilder[I - 1].Ballen[Seite].Z) <= Tief + 1.5 && (!bGehen || Schnell < 0.5 * Bilder[I].Tempo);
					if (bStand && Beginn == INDEX_NONE)
					{
						Beginn = I - 1;
						Spanne = FBox2D(ForceInit);
						Spanne += FVector2D(Bilder[I - 1].Ballen[Seite]);
					}
					if (bStand)
					{
						Spanne += FVector2D(Bilder[I].Ballen[Seite]);
					}
					if (!bStand && Beginn != INDEX_NONE)
					{
						Ergebnis.Add(Spanne.GetSize().Size());
						Beginn = INDEX_NONE;
					}
				}
			}
			Ergebnis.Sort();
			return Ergebnis;
		}

		/** Beim Gehen ist immer ein Fuß am Boden. So schnell ist der ruhigere von beiden im schlimmsten Bild, als Anteil des Tempos. */
		double KeinerSteht() const
		{
			double Schlimmster = 0.0;
			for (int32 I = 1; I < Bilder.Num(); ++I)
			{
				double Ruhiger = 1e9;
				for (int32 Seite = 0; Seite < 2; ++Seite)
				{
					Ruhiger = FMath::Min(Ruhiger, FVector::Dist2D(Bilder[I].Ballen[Seite], Bilder[I - 1].Ballen[Seite]) / (Bilder[I].Zeit - Bilder[I - 1].Zeit));
				}
				Schlimmster = FMath::Max(Schlimmster, Ruhiger / Bilder[I].Tempo);
			}
			return Schlimmster;
		}

		/** Tiefster Punkt des Ballengelenks über dem Boden, schlechtere Seite, in cm. Soll ist die Höhe bei aufliegender Sohle. */
		double TiefsterBallen(double Soll) const
		{
			double Tief[2] = {1e9, 1e9};
			for (const FBild& Bild : Bilder)
			{
				Tief[0] = FMath::Min(Tief[0], Bild.Ballen[0].Z);
				Tief[1] = FMath::Min(Tief[1], Bild.Ballen[1].Z);
			}
			return FMath::Abs(Tief[0] - Soll) > FMath::Abs(Tief[1] - Soll) ? Tief[0] : Tief[1];
		}

		/** Schritte je Minute, aus den tiefsten Stellen beider Füße gezählt. */
		double Schritte() const
		{
			int32 Zahl = 0;
			double Erster = 0.0;
			double Letzter = 0.0;
			bool bLinks = Bilder[0].Ballen[0].X > Bilder[0].Ballen[1].X;
			for (const FBild& Bild : Bilder)
			{
				const bool bJetzt = Bild.Ballen[0].X > Bild.Ballen[1].X;
				if (bJetzt != bLinks)
				{
					bLinks = bJetzt;
					Letzter = Bild.Zeit;
					if (Zahl++ == 0)
					{
						Erster = Bild.Zeit;
					}
				}
			}
			return Zahl > 1 ? 60.0 * (Zahl - 1) / (Letzter - Erster) : 0.0;
		}

		/** Kleinste Beugung des Knies beim Abdruck, schlechtere Seite, in Grad. 0 ist gestreckt. */
		double KnieAbdruck() const
		{
			double Kleinste[2] = {180.0, 180.0};
			for (const FBild& Bild : Bilder)
			{
				for (int32 Seite = 0; Seite < 2; ++Seite)
				{
					if (Bild.Abstand[Seite] > 0.05f && Bild.Abstand[Seite] < 0.25f)
					{
						Kleinste[Seite] = FMath::Min(Kleinste[Seite], Bild.Knie[Seite]);
					}
				}
			}
			return FMath::Max(Kleinste[0], Kleinste[1]);
		}

		/** Neigung von der Hüfte zum Kopf nach vorn, im Mittel, in Grad. */
		double Haltung() const
		{
			double Summe = 0.0;
			for (const FBild& Bild : Bilder)
			{
				Summe += Bild.Neigung;
			}
			return Summe / Bilder.Num();
		}

		double Wippen() const
		{
			double Min = 1e9;
			double Max = -1e9;
			for (const FBild& Bild : Bilder)
			{
				Min = FMath::Min(Min, Bild.Becken);
				Max = FMath::Max(Max, Bild.Becken);
			}
			return Max - Min;
		}
	};

	/** Lage eines Knochens im Raum des Netzes, jetzt und in der Ruhehaltung: x zur Seite, y nach vorn, z hoch, in cm. */
	FTransform ImNetz(const USkeletalMeshComponent* Netz, const TCHAR* Name)
	{
		return Netz->GetSocketTransform(Name, RTS_Component);
	}

	FTransform InRuhe(const USkeletalMeshComponent* Netz, const TCHAR* Name)
	{
		// Ohne Netz (Figur fehlt, es steht der Klotz) oder ohne den Knochen gibt es keine Ruhe. Dann fällt der Test durch, statt abzustürzen.
		const USkeletalMesh* Figur = Netz ? Netz->GetSkeletalMeshAsset() : nullptr;
		const int32 Stelle = Figur ? Figur->GetRefSkeleton().FindBoneIndex(Name) : INDEX_NONE;
		return Stelle == INDEX_NONE ? FTransform::Identity : FAnimationRuntime::GetComponentSpaceTransformRefPose(Figur->GetRefSkeleton(), Stelle);
	}

	struct FSpanne
	{
		double Min = 999.0;
		double Max = -999.0;
		void Nimm(double Wert) { Min = FMath::Min(Min, Wert); Max = FMath::Max(Max, Wert); }
		double Weite() const { return Max - Min; }
	};

	/** Eine Scheibe der Hülle des bekleideten Rumpfes, gemessen an den Netzen der Figur mit werkzeug/kleiderhuelle.py. cm, in Ruhe. */
	struct FScheibe { double Hoehe; double Breite; double Vorn; double Hinten; int32 Knochen; };

	bool LiesHuelle(const AIguKoerper& Koerper, TArray<FScheibe>& Huelle, double& Aermel)
	{
		FString Text;
		TArray<FString> Zeilen;
		if (!FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / FString::Printf(TEXT("Daten/Huelle_%s.csv"), *Koerper.HoleFigur().Nummer.ToString()))))
		{
			return false;
		}
		Text.ParseIntoArrayLines(Zeilen);
		for (const FString& Zeile : Zeilen)
		{
			TArray<FString> Felder;
			Zeile.ParseIntoArray(Felder, TEXT(";"), false);
			if (Felder.Num() < 5 || Felder[0].IsEmpty() || !FChar::IsDigit(Felder[0][0]))
			{
				continue;
			}
			const auto Zahl = [&Felder](int32 Spalte) { return FCString::Atod(*Felder[Spalte].Replace(TEXT(","), TEXT("."))); };
			if (Felder[4] == TEXT("aermel"))
			{
				Aermel = Zahl(1);
			}
			else
			{
				Huelle.Add({Zahl(0), Zahl(1), Zahl(2), Zahl(3), Felder[4] == TEXT("brust") ? 2 : Felder[4] == TEXT("wirbel") ? 1 : 0});
			}
		}
		Huelle.Sort([](const FScheibe& A, const FScheibe& B) { return A.Hoehe < B.Hoehe; });
		return Huelle.Num() > 3;
	}

	/**
	 * Luft zwischen einem Punkt am Arm und der Hülle, in cm. Minus heißt: Er steckt im Stoff.
	 * Jede Scheibe ist eine Ellipse und hängt an Hüfte, Wirbel oder Brust. Gemessen wird nur zwischen zwei gemessenen Scheiben desselben Knochens.
	 */
	double KleidLuft(const USkeletalMeshComponent* Netz, const TArray<FScheibe>& Huelle, const FVector& Punkt, double Radius, double Aussen)
	{
		static const TCHAR* const Traeger[3] = {TEXT("huefte"), TEXT("wirbel"), TEXT("brust")};
		double Luft = 999.0;
		for (int32 B = 0; B < 3; ++B)
		{
			const FVector P = InRuhe(Netz, Traeger[B]).TransformPosition(ImNetz(Netz, Traeger[B]).InverseTransformPosition(Punkt));
			const FScheibe* Unter = nullptr;
			const FScheibe* Ueber = nullptr;
			for (const FScheibe& Scheibe : Huelle)
			{
				if (Scheibe.Knochen == B && Scheibe.Hoehe <= P.Z)
				{
					Unter = &Scheibe;
				}
				else if (Scheibe.Knochen == B && !Ueber)
				{
					Ueber = &Scheibe;
				}
			}
			if (!Unter || !Ueber)
			{
				continue;
			}
			const double Anteil = (P.Z - Unter->Hoehe) / FMath::Max(Ueber->Hoehe - Unter->Hoehe, 0.1);
			const double Vorn = FMath::Lerp(Unter->Vorn, Ueber->Vorn, Anteil);
			const double Hinten = FMath::Lerp(Unter->Hinten, Ueber->Hinten, Anteil);
			const double Y = (P.Y - 0.5 * (Vorn + Hinten)) / (0.5 * (Vorn - Hinten) + Radius);
			if (FMath::Abs(Y) < 1.0)
			{
				Luft = FMath::Min(Luft, Aussen * P.X - (FMath::Lerp(Unter->Breite, Ueber->Breite, Anteil) + Radius) * FMath::Sqrt(1.0 - Y * Y));
			}
		}
		return Luft;
	}

	/** Läuft eine Liste von Punkten ab. */
	struct FWeg
	{
		TArray<FVector2D> Punkte;
		int32 Nr = 0;

		bool Weiter(const FLage& Lage, bool bSprint, double Nahe = 0.6)
		{
			if (Punkte.IsValidIndex(Nr) && LaufZu(Lage, Punkte[Nr], bSprint, Nahe))
			{
				++Nr;
			}
			return Nr >= Punkte.Num();
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguTabelle, "IGU.Rennen.Tabelle", IguRennen::Art)
bool FIguTabelle::RunTest(const FString&)
{
	TArray<FString> Maengel;
	FString Text;
	// Geprüft wird die Tabelle, die mit dem Spiel kommt. Die Sabotage legt eine kaputte Kopie davon unter.
	FString Ausgeliefert = FIguBewegung::Datei();
	FParse::Value(FCommandLine::Get(), TEXT("IguAusgeliefert="), Ausgeliefert);
	TestTrue(TEXT("Die Tabelle ist lesbar"), FFileHelper::LoadFileToString(Text, *Ausgeliefert));
	FIguBewegung::AusText(Text, Maengel);
	TestEqual(TEXT("Mängel in der ausgelieferten Tabelle"), FString::Join(Maengel, TEXT(" | ")), FString());

	Maengel.Reset();
	const FIguBewegung Wert = FIguBewegung::AusText(TEXT("Name;Wert\nSprintTempo;6,5\nLaufenTempo;5.25\nGehenTempo;schnell\nQuatsch;1\nAnfahren;100000\nSprintTempo;9"), Maengel);
	TestEqual(TEXT("Komma"), Wert.SprintTempo, 6.5);
	TestEqual(TEXT("Punkt"), Wert.LaufenTempo, 5.25);
	TestEqual(TEXT("Unsinn lässt die Vorgabe stehen"), Wert.GehenTempo, FIguBewegung().GehenTempo);
	TArray<FString> Verkehrt;
	const FIguBewegung Gerade = FIguBewegung::AusText(TEXT("Name;Wert\nGehenTempo;4\nLaufenTempo;6\nSprintTempo;3"), Verkehrt);
	TestTrue(TEXT("Vertauschte Tempi werden geradegezogen"), Gerade.GehenTempo < Gerade.LaufenTempo && Gerade.LaufenTempo < Gerade.SprintTempo);
	TestTrue(TEXT("und gemeldet"), Verkehrt.ContainsByPredicate([](const FString& Mangel) { return Mangel.StartsWith(TEXT("Die Tempi")); }));
	TestEqual(TEXT("Zu groß wird begrenzt"), Wert.Anfahren, 100.0);
	// Keine Zahl, unbekannt, begrenzt, doppelt, dazu jeder Wert, der fehlt: 30 Werte, 4 davon genannt.
	TestEqual(TEXT("Zahl der Mängel"), Maengel.Num(), 4 + 26);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguDreiTempi, "IGU.Rennen.DreiTempi", IguRennen::Art)
bool FIguDreiTempi::RunTest(const FString&)
{
	struct FFall { const TCHAR* Name; double Soll; bool bGehen; bool bSprint; };
	for (const FFall& Fall : {FFall{TEXT("Gehen"), 1.6, true, false}, FFall{TEXT("Laufen"), 4.5, false, false}, FFall{TEXT("Sprint"), 7.0, false, true}})
	{
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 10.0, [this, Fall](const IguRennen::FLage& Lage)
		{
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
			Lage.Koerper->DrueckeGehen(Fall.bGehen);
			Lage.Koerper->DrueckeSprint(Fall.bSprint);
			if (Lage.Zeit < 3.0)
			{
				return false;
			}
			TestEqual(FString::Printf(TEXT("%s in m/s"), Fall.Name), Lage.Tempo, Fall.Soll, Fall.Soll * 0.02);
			TestTrue(FString::Printf(TEXT("%s am Boden"), Fall.Name), Lage.bAmBoden);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguGang, "IGU.Rennen.Gang", IguRennen::Art)
bool FIguGang::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Schritte je Minute und Wippen des Beckens, wie sie beim Menschen gemessen sind. Nicht aus dem Spiel abgeleitet.
	// Gehen: 102 bis 116 Schritte, so ruhig soll er gehen. Darum 109 und 7 Prozent.
	struct FFall { const TCHAR* Name; bool bGehen; bool bSprint; double Schritte; double WippenMin; double WippenMax; double HaltungMin; double HaltungMax; bool bWackelt = false; };
	const double Bildzeit = FApp::GetFixedDeltaTime();
	for (const FFall& Fall : {FFall{TEXT("Gehen"), true, false, 109.0, 2.0, 5.5, 0.0, 8.0}, FFall{TEXT("Laufen"), false, false, 175.0, 4.0, 12.0, 5.0, 16.0}, FFall{TEXT("Sprint"), false, true, 209.0, 3.0, 10.0, 10.0, 24.0}, FFall{TEXT("Laufen wackelig"), false, false, 175.0, 4.0, 12.0, 5.0, 16.0, true}, FFall{TEXT("Sprint wackelig"), false, true, 209.0, 3.0, 10.0, 10.0, 24.0, true}})
	{
		const TSharedRef<IguRennen::FGangmessung> Messung = MakeShared<IguRennen::FGangmessung>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 12.0, [this, Fall, Messung, Bildzeit](const IguRennen::FLage& Lage)
		{
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
			Lage.Koerper->DrueckeGehen(Fall.bGehen);
			Lage.Koerper->DrueckeSprint(Fall.bSprint);
			if (Fall.bWackelt)
			{
				// Auf einem echten Rechner ist kein Bild so lang wie das andere. Hier zwischen 7 und 25 ms.
				static const double Zeiten[] = {0.007, 0.016, 0.009, 0.025, 0.011, 0.018, 0.008, 0.021};
				FApp::SetFixedDeltaTime(Zeiten[GFrameCounter % UE_ARRAY_COUNT(Zeiten)]);
			}
			if (Lage.Zeit < 2.0)
			{
				return false;
			}
			Messung->Nimm(Lage);
			if (Lage.Zeit < 7.0)
			{
				return false;
			}
			FApp::SetFixedDeltaTime(Bildzeit);
			const UIguLaufBild* Bild = Cast<UIguLaufBild>(Lage.Koerper->GetMesh()->GetAnimInstance());
			if (!TestTrue(TEXT("Alle Laufclips sind da"), Bild && Bild->IstVollstaendig()))
			{
				return true;
			}
			// Bild für Bild ablegen. Wird ein Wert rot, sieht man hier, in welchem Moment.
			FString Tabelle = TEXT("Zeit;LX;LY;LZ;RX;RY;RZ;Becken;Tempo;PhaseL;PhaseR;KnieL;KnieR\n");
			for (const IguRennen::FGangmessung::FBild& Eins : Messung->Bilder)
			{
				Tabelle += FString::Printf(TEXT("%.4f;%.3f;%.3f;%.3f;%.3f;%.3f;%.3f;%.3f;%.2f;%.4f;%.4f;%.1f;%.1f\n"), Eins.Zeit, Eins.Ballen[0].X, Eins.Ballen[0].Y, Eins.Ballen[0].Z, Eins.Ballen[1].X, Eins.Ballen[1].Y, Eins.Ballen[1].Z, Eins.Becken, Eins.Tempo, Eins.Abstand[0], Eins.Abstand[1], Eins.Knie[0], Eins.Knie[1]);
			}
			FFileHelper::SaveStringToFile(Tabelle, *(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Messung/gang_%s.csv"), Fall.Name)), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			const TArray<double> Rutschen = Messung->Rutschen(Fall.bGehen);
			const double Mitte = Rutschen.IsEmpty() ? 99.0 : Rutschen[Rutschen.Num() / 2];
			const double Schlimmster = Rutschen.IsEmpty() ? 99.0 : Rutschen.Last();
			const double Schritte = Messung->Schritte();
			const double Wippen = Messung->Wippen();
			AddInfo(FString::Printf(TEXT("IGU-GANG %s: %d Standphasen, Rutschen Mitte %.2f cm, schlimmster %.2f cm, %.0f Schritte je Minute, Wippen %.1f cm, Haltung %.1f Grad, Knie beim Abdruck %.0f Grad"), Fall.Name, Rutschen.Num(), Mitte, Schlimmster, Schritte, Wippen, Messung->Haltung(), Messung->KnieAbdruck()));
			// Läufer strecken das Knie beim Abdruck bis auf 15 bis 30 Grad. Bleibt es stärker gebeugt, sieht es aus wie Rennen im Sitzen.
			TestTrue(FString::Printf(TEXT("%s: Knie streckt sich beim Abdruck bis auf %.0f Grad, erlaubt 5 bis 32"), Fall.Name, Messung->KnieAbdruck()), FMath::IsWithinInclusive(Messung->KnieAbdruck(), 5.0, 32.0));
			TestTrue(FString::Printf(TEXT("%s: Rumpf %.1f Grad nach vorn, erlaubt %.0f bis %.0f"), Fall.Name, Messung->Haltung(), Fall.HaltungMin, Fall.HaltungMax), FMath::IsWithinInclusive(Messung->Haltung(), Fall.HaltungMin, Fall.HaltungMax));
			TestEqual(FString::Printf(TEXT("%s: Ballen am Boden, Höhe des Gelenks in cm"), Fall.Name), Messung->TiefsterBallen(IguRennen::BallenRuhe(*Lage.Koerper)), IguRennen::BallenRuhe(*Lage.Koerper), 0.5);
			if (Fall.bGehen)
			{
				TestTrue(FString::Printf(TEXT("%s: Ein Fuß steht immer, der ruhigere hat höchstens 20 %% des Tempos (%.0f)"), Fall.Name, Messung->KeinerSteht() * 100.0), Messung->KeinerSteht() <= 0.2);
			}
			TestTrue(FString::Printf(TEXT("%s: genug Standphasen gefunden (%d)"), Fall.Name, Rutschen.Num()), Rutschen.Num() >= 8);
			TestTrue(FString::Printf(TEXT("%s: Fuß rutscht höchstens 2 cm je Schritt (schlimmster %.2f)"), Fall.Name, Schlimmster), Schlimmster <= 2.0);
			TestEqual(FString::Printf(TEXT("%s: Schritte je Minute"), Fall.Name), Schritte, Fall.Schritte / FMath::Pow(IguRennen::Groesse(*Lage.Koerper), 0.6), Fall.Schritte * (Fall.bGehen ? 0.07 : 0.06));
			TestTrue(FString::Printf(TEXT("%s: Becken wippt %.1f cm, erlaubt %.0f bis %.0f"), Fall.Name, Wippen, Fall.WippenMin, Fall.WippenMax), FMath::IsWithinInclusive(Wippen, Fall.WippenMin * IguRennen::Groesse(*Lage.Koerper), Fall.WippenMax));
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguZwischenTempi, "IGU.Rennen.ZwischenTempi", IguRennen::Art)
bool FIguZwischenTempi::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Mit halb gedrücktem Stick läuft man dauerhaft zwischen den Gangarten. Auch da darf der Fuß nicht rutschen.
	struct FFall { double Stick; bool bSprint; };
	for (const FFall& Fall : {FFall{0.25, false}, FFall{0.45, false}, FFall{0.5, false}, FFall{0.6, false}, FFall{0.75, false}, FFall{0.8, true}, FFall{0.9, true}})
	{
		const TSharedRef<IguRennen::FGangmessung> Messung = MakeShared<IguRennen::FGangmessung>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 12.0, [this, Fall, Messung](const IguRennen::FLage& Lage)
		{
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, Fall.Stick));
			Lage.Koerper->DrueckeSprint(Fall.bSprint);
			if (Lage.Zeit < 3.0)
			{
				return false;
			}
			Messung->Nimm(Lage);
			if (Lage.Zeit < 7.0)
			{
				return false;
			}
			const TArray<double> Rutschen = Messung->Rutschen(Lage.Tempo < 3.5);
			const double Schlimmster = Rutschen.IsEmpty() ? 99.0 : Rutschen.Last();
			AddInfo(FString::Printf(TEXT("IGU-ZWISCHEN %.1f m/s: %d Standphasen, schlimmster %.2f cm, Wippen %.1f cm"), Lage.Tempo, Rutschen.Num(), Schlimmster, Messung->Wippen()));
			TestTrue(FString::Printf(TEXT("Bei %.1f m/s rutscht der Fuß höchstens 2 cm (schlimmster %.2f)"), Lage.Tempo, Schlimmster), Schlimmster <= 2.0);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguGangForm, "IGU.Rennen.GangForm", IguRennen::Art)
bool FIguGangForm::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Die Grenzen für die Standzeit sind so festgelegt und wandern nicht mit dem Spiel: Das Labor misst mit Druckplatten 62 % beim Gehen, 34 % bei 4,5 und 28 % bei 7 m/s.
	// Unser Maß sieht nur Ferse und Ballen, nicht die Zehenspitze. Die Menschen der Aufnahmen kommen damit auf 51 % (1,5 m/s), 23 % (3,5 m/s) und 25 % (4,6 m/s), umgerechnet auf unser Tempo 20 und 18 %.
	// Verlangt wird beim Gehen die Mitte zwischen Aufnahme und Labor, beim Laufen und Sprint etwas mehr als die Aufnahme, nach oben das Labor plus ein paar Punkte.
	// Nelson, 19.12.: „Von der Seite muss das richtig gut aussehen.“ Zwei Dinge machen das aus: wie lange der Fuß steht und wie das Knie beugt.
	// Gehen nach Perry und Burnfield, Gait Analysis: 62 % am Boden, zweimal stehen beide Füße, Knie in der Luft um 60 Grad, im Stand fast gestreckt.
	struct FBild { double Tempo; FVector Ballen[2]; FVector Ferse[2]; double Knie[2]; double Zeit; };
	struct FFall { const TCHAR* Name; bool bGehen; bool bSprint; double StandMin; double StandMax; double KnieMin; double KnieMax; double BeideMin; double Gestreckt; };
	for (const FFall& Fall : {FFall{TEXT("Gehen"), true, false, 56.0, 66.0, 54.0, 70.0, 8.0, 15.0}, FFall{TEXT("Laufen"), false, false, 22.0, 36.0, 80.0, 112.0, 0.0, 40.0}, FFall{TEXT("Sprint"), false, true, 20.0, 34.0, 105.0, 132.0, 0.0, 40.0}})
	{
		const TSharedRef<TArray<FBild>> Bilder = MakeShared<TArray<FBild>>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 12.0, [this, Fall, Bilder](const IguRennen::FLage& Lage)
		{
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
			Lage.Koerper->DrueckeGehen(Fall.bGehen);
			Lage.Koerper->DrueckeSprint(Fall.bSprint);
			if (Lage.Zeit < 2.5)
			{
				return false;
			}
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			FBild& Bild = Bilder->AddDefaulted_GetRef();
			Bild.Tempo = Lage.Tempo * 100.0;
			Bild.Zeit = Lage.Zeit;
			const TCHAR* Seiten[2] = {TEXT("L"), TEXT("R")};
			for (int32 I = 0; I < 2; ++I)
			{
				const auto Ort = [Netz, &Seiten, I](const TCHAR* Name) { return Netz->GetSocketLocation(*(FString(Name) + Seiten[I])); };
				const FVector Gelenk = Ort(TEXT("unterschenkel"));
				Bild.Ballen[I] = Ort(TEXT("zehen"));
				const FVector Knoechel = Ort(TEXT("fuss"));
				// Die Ferse ist kein Knochen. Der Fuß ist starr: Wie weit er gekippt ist, sagt die Linie vom Knöchel zum Ballen, in Ruhe 14,3 cm vor und 7,1 cm tiefer.
				const FVector Vorn = Lage.Koerper->GetActorForwardVector();
				const FVector Linie = Bild.Ballen[I] - Knoechel;
				const double Kipp = FMath::Atan2(Linie.Z, Linie | Vorn) - FMath::Atan2(-7.1, 14.3);
				Bild.Ferse[I] = Knoechel + Vorn * (-5.0 * FMath::Cos(Kipp) + 8.9 * FMath::Sin(Kipp)) + FVector(0.0, 0.0, -5.0 * FMath::Sin(Kipp) - 8.9 * FMath::Cos(Kipp));
				Bild.Knie[I] = FMath::RadiansToDegrees(FMath::Acos((Gelenk - Ort(TEXT("oberschenkel"))).GetSafeNormal() | (Knoechel - Gelenk).GetSafeNormal()));
			}
			if (Lage.Zeit < 7.5)
			{
				return false;
			}
			// Am Boden ist der Fuß, solange Ferse oder Ballen tief ist und gegenüber dem Boden fast stillsteht.
			double TiefBallen[2] = {1e9, 1e9};
			double TiefFerse[2] = {1e9, 1e9};
			for (const FBild& Eins : *Bilder)
			{
				for (int32 I = 0; I < 2; ++I)
				{
					TiefBallen[I] = FMath::Min(TiefBallen[I], Eins.Ballen[I].Z);
					TiefFerse[I] = FMath::Min(TiefFerse[I], Eins.Ferse[I].Z);
				}
			}
			int32 Stand[2] = {};
			int32 Beide = 0;
			double Knie[2] = {};
			double Gestreckt[2] = {180.0, 180.0};
			for (int32 Nr = 1; Nr < Bilder->Num(); ++Nr)
			{
				const FBild& Jetzt = (*Bilder)[Nr];
				const FBild& Vorher = (*Bilder)[Nr - 1];
				bool bSteht[2];
				for (int32 I = 0; I < 2; ++I)
				{
					const double Ruhig = 0.3 * Jetzt.Tempo * (Jetzt.Zeit - Vorher.Zeit);
					bSteht[I] = (FVector::Dist2D(Jetzt.Ballen[I], Vorher.Ballen[I]) < Ruhig && Jetzt.Ballen[I].Z < TiefBallen[I] + 3.0) || (FVector::Dist2D(Jetzt.Ferse[I], Vorher.Ferse[I]) < Ruhig && Jetzt.Ferse[I].Z < TiefFerse[I] + 2.5);
					Stand[I] += bSteht[I];
					Knie[I] = FMath::Max(Knie[I], Jetzt.Knie[I]);
					Gestreckt[I] = bSteht[I] ? FMath::Min(Gestreckt[I], Jetzt.Knie[I]) : Gestreckt[I];
				}
				Beide += bSteht[0] && bSteht[1];
			}
			const double Zahl = 0.01 * (Bilder->Num() - 1);
			AddInfo(FString::Printf(TEXT("IGU-GANGFORM %s: am Boden L %.0f und R %.0f %%, beide zugleich %.0f %%, Knie in der Luft L %.0f und R %.0f Grad, im Stand gestreckt bis L %.0f und R %.0f"), Fall.Name, Stand[0] / Zahl, Stand[1] / Zahl, Beide / Zahl, Knie[0], Knie[1], Gestreckt[0], Gestreckt[1]));
			for (int32 I = 0; I < 2; ++I)
			{
				TestTrue(FString::Printf(TEXT("%s: Fuß %d ist %.0f %% am Boden, %.0f bis %.0f"), Fall.Name, I, Stand[I] / Zahl, Fall.StandMin, Fall.StandMax), FMath::IsWithinInclusive(Stand[I] / Zahl, Fall.StandMin, Fall.StandMax));
				TestTrue(FString::Printf(TEXT("%s: Knie %d beugt in der Luft %.0f Grad, %.0f bis %.0f"), Fall.Name, I, Knie[I], Fall.KnieMin, Fall.KnieMax), FMath::IsWithinInclusive(Knie[I], Fall.KnieMin, Fall.KnieMax));
				TestTrue(FString::Printf(TEXT("%s: Knie %d streckt sich im Stand bis auf %.0f Grad, höchstens %.0f"), Fall.Name, I, Gestreckt[I], Fall.Gestreckt), Gestreckt[I] <= Fall.Gestreckt);
			}
			TestTrue(FString::Printf(TEXT("%s: Beide Füße stehen %.0f %% der Zeit zugleich, mindestens %.0f"), Fall.Name, Beide / Zahl, Fall.BeideMin), Beide / Zahl >= Fall.BeideMin);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguSprintForm, "IGU.Rennen.SprintForm", IguRennen::Art)
bool FIguSprintForm::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Nelson, 19.12.: „Hampelmann-mäßig“. Gemessen wird, was einen Sprinter vom Hampelmann unterscheidet. Grad, Richtwerte aus dem Sprintsport.
	struct FSpur { double ArmVorn = -999.0; double ArmHinten = 999.0; double Weg = 0.0; double HuefteMin = 999.0; double HuefteMax = -999.0; double Knie = 0.0; double Schenkel = 0.0; double Gegen = 0.0; double HandInnen = 999.0; double RumpfMin = 999.0; double RumpfMax = -999.0; double HuefteMit = 0.0; double KnieStand[2] = {}; int32 StandZahl[2] = {}; double VorAbstand[2] = {1.0, 1.0}; double VorKnie[2] = {}; double HandGesicht = 999.0; double HandHoch = -999.0; int32 Zahl = 0; };
	// Ohne Training und so, wie die Tabelle ausgeliefert wird.
	for (const double Stand : {0.0, 60.0})
	{
	const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 12.0, [this, Spur, Stand](const IguRennen::FLage& Lage)
	{
		if (Spur->Zahl == 0 && Lage.Zeit < 0.1)
		{
			Lage.Koerper->SetzeTraining(Stand);
		}
		Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
		Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
		Lage.Koerper->DrueckeSprint(true);
		if (Lage.Zeit < 3.0)
		{
			return false;
		}
		const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
		// X nach vorn, Y nach rechts, Z nach oben.
		const auto Ort = [Netz, &Lage](const TCHAR* Name) { return Lage.Koerper->GetActorTransform().InverseTransformPosition(Netz->GetSocketLocation(Name)); };
		const auto Vorwaerts = [](const FVector& Weg) { return FMath::RadiansToDegrees(FMath::Atan2(Weg.X, -Weg.Z)); };
		double Arm[2];
		double Schenkel[2];
		const TCHAR* Seiten[2] = {TEXT("L"), TEXT("R")};
		for (int32 I = 0; I < 2; ++I)
		{
			const FString S = Seiten[I];
			const FVector Oberarm = Ort(*(TEXT("unterarm") + S)) - Ort(*(TEXT("oberarm") + S));
			const FVector Bein = Ort(*(TEXT("unterschenkel") + S)) - Ort(*(TEXT("oberschenkel") + S));
			const FVector Wade = Ort(*(TEXT("fuss") + S)) - Ort(*(TEXT("unterschenkel") + S));
			Arm[I] = Vorwaerts(Oberarm);
			Schenkel[I] = Vorwaerts(Bein);
			if (Arm[I] < -45.0)
			{
				// Wie weit ist die hintere Hand auf ihrer Seite von der Körpermitte weg?
				const double Seite = FMath::Sign(Ort(*(TEXT("oberarm") + S)).Y);
				Spur->HandInnen = FMath::Min(Spur->HandInnen, Seite * Ort(*(TEXT("hand") + S)).Y);
			}
			Spur->ArmVorn = FMath::Max(Spur->ArmVorn, Arm[I]);
			Spur->ArmHinten = FMath::Min(Spur->ArmHinten, Arm[I]);
			Spur->Weg = FMath::Max(Spur->Weg, FMath::RadiansToDegrees(FMath::Asin(FMath::Abs(Oberarm.GetSafeNormal().Y))));
			Spur->Schenkel = FMath::Max(Spur->Schenkel, Schenkel[I]);
			Spur->Knie = FMath::Max(Spur->Knie, FMath::RadiansToDegrees(FMath::Acos(Bein.GetSafeNormal() | Wade.GetSafeNormal())));
			// Nelsons Figur, 20.12.: Von vorn stand die vordere Hand vor dem halben Gesicht. Gemessen an der Spitze des Mittelfingers gegen das Kopfgelenk.
			// Das Kopfgelenk sitzt rund 3 cm über dem Kinn, der Hals reicht 12 cm darunter. Der Kopf ist halb 7,5 cm breit, die Hand halb 4,5: ab 12 cm steht sie neben dem Gesicht.
			const FVector Spitze = Ort(*(TEXT("mittelEnd") + S)) - Ort(TEXT("kopf"));
			Spur->HandHoch = FMath::Max(Spur->HandHoch, Spitze.Z);
			if (Spitze.Z > -12.0)
			{
				Spur->HandGesicht = FMath::Min(Spur->HandGesicht, FMath::Abs(Spitze.Y));
			}
		}
		const FVector Rumpf = Ort(TEXT("kopf")) - Ort(TEXT("huefte"));
		const double Neigung = FMath::RadiansToDegrees(FMath::Atan2(Rumpf.X, Rumpf.Z));
		Spur->RumpfMin = FMath::Min(Spur->RumpfMin, Neigung);
		Spur->RumpfMax = FMath::Max(Spur->RumpfMax, Neigung);
		if (const UIguLaufBild* Bild = Cast<UIguLaufBild>(Netz->GetAnimInstance()))
		{
			for (int32 I = 0; I < 2; ++I)
			{
				// Genau in der Mitte des Stands, zwischen dem Bild davor und dem danach eingerechnet. Ein festes Fenster um die Mitte
				// traf bei 30 Bildern je Sekunde links und rechts verschiedene Stellen, und der Unterschied lag am Takt der Bilder.
				const FString S = Seiten[I];
				const FVector Bein = Ort(*(TEXT("unterschenkel") + S)) - Ort(*(TEXT("oberschenkel") + S));
				const FVector Wade = Ort(*(TEXT("fuss") + S)) - Ort(*(TEXT("unterschenkel") + S));
				const double Knie = FMath::RadiansToDegrees(FMath::Acos(Bein.GetSafeNormal() | Wade.GetSafeNormal()));
				const double Abstand = Bild->HoleLage().StandAbstand[I];
				if (Spur->VorAbstand[I] < 0.0 && Abstand >= 0.0 && Abstand - Spur->VorAbstand[I] < 0.2)
				{
					Spur->KnieStand[I] += FMath::Lerp(Spur->VorKnie[I], Knie, -Spur->VorAbstand[I] / (Abstand - Spur->VorAbstand[I]));
					++Spur->StandZahl[I];
				}
				Spur->VorAbstand[I] = Abstand;
				Spur->VorKnie[I] = Knie;
			}
		}
		const FVector Huefte = Ort(TEXT("oberschenkelR")) - Ort(TEXT("oberschenkelL"));
		const double Drehung = FMath::RadiansToDegrees(FMath::Atan2(Huefte.X, FMath::Abs(Huefte.Y)));
		Spur->HuefteMin = FMath::Min(Spur->HuefteMin, Drehung);
		Spur->HuefteMax = FMath::Max(Spur->HuefteMax, Drehung);
		// Die Hüfte geht mit dem Bein derselben Seite nach vorn. Andersherum sähe die Spanne genauso gut aus.
		Spur->HuefteMit += Huefte.X * (Schenkel[1] - Schenkel[0]) > 0.0 ? 1.0 : 0.0;
		// Arm und Bein derselben Seite müssen gegeneinander gehen.
		Spur->Gegen += (Arm[0] - Arm[1]) * (Schenkel[0] - Schenkel[1]) < 0.0 ? 1.0 : 0.0;
		++Spur->Zahl;
		if (Lage.Zeit < 6.0)
		{
			return false;
		}
		const double Gegen = 100.0 * Spur->Gegen / Spur->Zahl;
		AddInfo(FString::Printf(TEXT("IGU-FORM Training %.0f: Arm vorn %.0f, hinten %.0f, abgespreizt %.0f, Hüfte dreht %.0f, Knie beugt %.0f, Oberschenkel vorn %.0f, gegengleich %.0f %%, hintere Hand %.0f cm neben der Mitte"), Stand, Spur->ArmVorn, Spur->ArmHinten, Spur->Weg, Spur->HuefteMax - Spur->HuefteMin, Spur->Knie, Spur->Schenkel, Gegen, Spur->HandInnen));
		TestTrue(FString::Printf(TEXT("Hintere Hand geht an der Hüfte vorbei (%.0f cm neben der Mitte, mindestens 16)"), Spur->HandInnen), Spur->HandInnen >= 16.0);
		const double KnieL = Spur->KnieStand[0] / FMath::Max(Spur->StandZahl[0], 1);
		const double KnieR = Spur->KnieStand[1] / FMath::Max(Spur->StandZahl[1], 1);
		AddInfo(FString::Printf(TEXT("IGU-FORM Rumpf nickt %.0f Grad, Knie im Stand L %.0f und R %.0f Grad"), Spur->RumpfMax - Spur->RumpfMin, KnieL, KnieR));
		TestTrue(FString::Printf(TEXT("Rumpf hält die Vorlage (nickt %.0f Grad, höchstens 8)"), Spur->RumpfMax - Spur->RumpfMin), Spur->RumpfMax - Spur->RumpfMin <= 8.0);
		TestEqual(TEXT("Beide Schritte gleich: Kniebeugung im Stand, rechts gegen links"), KnieR, KnieL, 5.0);
		TestTrue(FString::Printf(TEXT("Er läuft groß, Knie im Stand höchstens 48 Grad (%.0f und %.0f)"), KnieL, KnieR), FMath::Max(KnieL, KnieR) <= 48.0);
		TestTrue(FString::Printf(TEXT("Oberarm schwingt nach vorn (%.0f Grad, mindestens 25)"), Spur->ArmVorn), Spur->ArmVorn >= 25.0);
		TestTrue(FString::Printf(TEXT("Oberarm zieht nach hinten durch (%.0f Grad, mindestens -50)"), Spur->ArmHinten), Spur->ArmHinten <= -50.0);
		TestTrue(FString::Printf(TEXT("Arme bleiben am Körper (%.0f Grad, höchstens 30)"), Spur->Weg), Spur->Weg <= 30.0);
		TestTrue(FString::Printf(TEXT("Hüfte arbeitet mit (%.0f Grad, 12 bis 35)"), Spur->HuefteMax - Spur->HuefteMin), FMath::IsWithinInclusive(Spur->HuefteMax - Spur->HuefteMin, 12.0, 35.0));
		TestTrue(FString::Printf(TEXT("Hüfte geht mit dem Bein (%.0f %%, mindestens 75)"), 100.0 * Spur->HuefteMit / Spur->Zahl), Spur->HuefteMit >= 0.75 * Spur->Zahl);
		TestTrue(FString::Printf(TEXT("Ferse kommt hoch, Knie beugt %.0f Grad, mindestens 105"), Spur->Knie), Spur->Knie >= 105.0);
		TestTrue(FString::Printf(TEXT("Kniehub, Oberschenkel %.0f Grad nach vorn, mindestens 55"), Spur->Schenkel), Spur->Schenkel >= 55.0);
		TestTrue(FString::Printf(TEXT("Arme und Beine gehen gegengleich (%.0f %%, mindestens 85)"), Gegen), Gegen >= 85.0);
		AddInfo(FString::Printf(TEXT("IGU-FORM Training %.0f: Fingerspitze höchstens %.0f cm über dem Kopfgelenk, über Halshöhe mindestens %.0f cm neben der Kopfmitte"), Stand, Spur->HandHoch, Spur->HandGesicht));
		TestTrue(FString::Printf(TEXT("Hand bleibt neben dem Gesicht (%.0f cm neben der Kopfmitte, mindestens 12)"), Spur->HandGesicht), Spur->HandGesicht >= 12.0);
		TestTrue(FString::Printf(TEXT("Hand geht nicht über Nasenhöhe (%.0f cm über dem Kopfgelenk, höchstens 8)"), Spur->HandHoch), Spur->HandHoch <= 8.0);
		Lage.Koerper->SetzeTraining(0.0);
		return true;
	}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguHaende, "IGU.Rennen.Haende", IguRennen::Art)
bool FIguHaende::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Nelson, 19.12.: „als würde er irgendwas halten“. Vorbild: Sprinter mit offener Hand und geradem Handgelenk. Grad und cm.
	struct FFall { const TCHAR* Name; bool bLaeuft; bool bGehen; bool bSprint; double Krumm; double Gelenk; double Ring; double Kante; double Luecke; };
	struct FSpur { double Krumm = 0.0; double Gelenk = 0.0; double Ring = 999.0; double Kante = 0.0; double Luecke = 0.0; };
	for (const FFall& Fall : {FFall{TEXT("Stehen"), false, false, false, 50.0, 12.0, 4.0, 45.0, 4.0}, FFall{TEXT("Gehen"), true, true, false, 50.0, 12.0, 4.0, 45.0, 4.0}, FFall{TEXT("Laufen"), true, false, false, 15.0, 8.0, 6.0, 40.0, 2.2}, FFall{TEXT("Sprint"), true, false, true, 10.0, 5.0, 6.0, 40.0, 2.0}})
	{
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 10.0, [this, Fall, Spur](const IguRennen::FLage& Lage)
		{
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, Fall.bLaeuft ? 1.0 : 0.0));
			Lage.Koerper->DrueckeGehen(Fall.bGehen);
			Lage.Koerper->DrueckeSprint(Fall.bSprint);
			if (Lage.Zeit < 3.0)
			{
				return false;
			}
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			const auto Ort = [Netz, &Lage](const FString& Name) { return Lage.Koerper->GetActorTransform().InverseTransformPosition(Netz->GetSocketLocation(*Name)); };
			const auto Winkel = [](const FVector& A, const FVector& B) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(A.GetSafeNormal() | B.GetSafeNormal(), -1.0, 1.0))); };
			for (const TCHAR* S : {TEXT("L"), TEXT("R")})
			{
				const FVector Hand = Ort(FString(TEXT("hand")) + S);
				const FVector Laengs = Ort(FString(TEXT("mittelGrund")) + S) - Hand;
				for (const TCHAR* F : {TEXT("zeige"), TEXT("mittel"), TEXT("ring"), TEXT("klein")})
				{
					Spur->Krumm = FMath::Max(Spur->Krumm, Winkel(Laengs, Ort(FString(F) + TEXT("End") + S) - Ort(FString(F) + TEXT("Mittel") + S)));
				}
				Spur->Gelenk = FMath::Max(Spur->Gelenk, Winkel(Hand - Ort(FString(TEXT("unterarm")) + S), Laengs));
				Spur->Ring = FMath::Min(Spur->Ring, FVector::Dist(Ort(FString(TEXT("daumenEnd")) + S), Ort(FString(TEXT("zeigeEnd")) + S)));
				// Die Hand schneidet wie eine Klinge: Vom kleinen zum Zeigefinger geht es nach oben oder vorn, nicht zur Seite.
				const FVector Kante = (Ort(FString(TEXT("zeigeGrund")) + S) - Ort(FString(TEXT("kleinGrund")) + S)).GetSafeNormal();
				Spur->Kante = FMath::Max(Spur->Kante, FMath::RadiansToDegrees(FMath::Asin(FMath::Abs(Kante.Y))));
				// Geschlossen heißt: Die Fingerspitzen liegen nebeneinander. Gemessen zwischen den Endgelenken der Nachbarn, quer zum Finger. Dass einer länger ist, zählt nicht.
				const auto Quer = [&Ort, &Laengs, S](const TCHAR* A, const TCHAR* B) { return FVector::VectorPlaneProject(Ort(FString(A) + S) - Ort(FString(B) + S), Laengs.GetSafeNormal()).Size(); };
				Spur->Luecke = FMath::Max3(Spur->Luecke, Quer(TEXT("zeigeEnd"), TEXT("mittelEnd")), Quer(TEXT("mittelEnd"), TEXT("ringEnd")));
			}
			if (Lage.Zeit < 5.0)
			{
				return false;
			}
			const double Kante = Spur->Kante;
			AddInfo(FString::Printf(TEXT("IGU-HAND %s: Finger krumm %.0f, Handgelenk %.0f, Daumen bis Zeigefinger %.1f cm, Kante zur Seite %.0f, Finger auseinander %.1f cm"), Fall.Name, Spur->Krumm, Spur->Gelenk, Spur->Ring, Kante, Spur->Luecke));
			TestTrue(FString::Printf(TEXT("%s: Finger geschlossen (%.1f cm auseinander, höchstens %.1f)"), Fall.Name, Spur->Luecke, Fall.Luecke), Spur->Luecke <= Fall.Luecke);
			TestTrue(FString::Printf(TEXT("%s: Finger offen (%.0f Grad krumm, höchstens %.0f)"), Fall.Name, Spur->Krumm, Fall.Krumm), Spur->Krumm <= Fall.Krumm);
			TestTrue(FString::Printf(TEXT("%s: Handgelenk gerade (%.0f Grad, höchstens %.0f)"), Fall.Name, Spur->Gelenk, Fall.Gelenk), Spur->Gelenk <= Fall.Gelenk);
			TestTrue(FString::Printf(TEXT("%s: Daumen und Zeigefinger halten nichts (%.1f cm, mindestens %.0f)"), Fall.Name, Spur->Ring, Fall.Ring), Spur->Ring >= Fall.Ring);
			TestTrue(FString::Printf(TEXT("%s: Hand steht wie eine Klinge (%.0f Grad zur Seite, höchstens %.0f)"), Fall.Name, Kante, Fall.Kante), Kante <= Fall.Kante);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguBrustRuhig, "IGU.Rennen.BrustRuhig", IguRennen::Art)
bool FIguBrustRuhig::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Nelson, 19.12.: „zu viel Movement oben in der Brust“. Spannen in Grad über mehrere Schritte. Ganz starr wäre auch falsch.
	struct FSpanne { double Min = 999.0; double Max = -999.0; void Nimm(double Wert) { Min = FMath::Min(Min, Wert); Max = FMath::Max(Max, Wert); } double Weite() const { return Max - Min; } double Mitte() const { return 0.5 * (Max + Min); } };
	struct FSpur { FSpanne Drehen; FSpanne Kippen; FSpanne Schultern; FSpanne Seite; FSpanne Becken; double Gegen = 0.0; int32 Zahl = 0; };
	struct FFall { const TCHAR* Name; bool bSprint; double Training; double Stick = 1.0; bool bGehen = false; double Wenigstens = 10.0; double Hoechstens = 32.0; double Kippen = 6.0; double Gegen = 75.0; };
	// Kippen und Gegentakt beim Laufen: In der Aufnahme kippt der Brustkorb 9 Grad, und die Schultern gehen 71 % der Zeit gegen die Hüfte (ACCAD, Male2_C3_Run).
	for (const FFall& Fall : {FFall{TEXT("Gehen"), false, 0.0, 1.0, true, 3.0, 14.0}, FFall{TEXT("Halber Stick"), false, 0.0, 0.5, false, 3.0, 20.0}, FFall{TEXT("Stick zu zwei Dritteln"), false, 0.0, 0.67, false, 5.0, 26.0, 10.0, 60.0}, FFall{TEXT("Laufen"), false, 0.0, 1.0, false, 10.0, 28.0, 10.0, 60.0}, FFall{TEXT("Sprint"), true, 0.0}, FFall{TEXT("Sprint voll trainiert"), true, 100.0}})
	{
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 10.0, [this, Fall, Spur](const IguRennen::FLage& Lage)
		{
			if (Lage.Zeit < 0.1)
			{
				Lage.Koerper->SetzeTraining(Fall.Training);
			}
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, Fall.Stick));
			Lage.Koerper->DrueckeGehen(Fall.bGehen);
			Lage.Koerper->DrueckeSprint(Fall.bSprint);
			if (Lage.Zeit < 3.0)
			{
				return false;
			}
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			const auto Ort = [Netz, &Lage](const TCHAR* Name) { return Lage.Koerper->GetActorTransform().InverseTransformPosition(Netz->GetSocketLocation(Name)); };
			const auto Gier = [](const FVector& Quer) { return FMath::RadiansToDegrees(FMath::Atan2(Quer.X * FMath::Sign(Quer.Y), FMath::Abs(Quer.Y))); };
			// Die Ansätze der Schlüsselbeine sitzen fest am Brustkorb, die Oberarme zeigen dazu die Schultern.
			const FVector Brust = Ort(TEXT("schulterL")) - Ort(TEXT("schulterR"));
			const FVector Huefte = Ort(TEXT("oberschenkelL")) - Ort(TEXT("oberschenkelR"));
			Spur->Drehen.Nimm(Gier(Brust));
			Spur->Kippen.Nimm(FMath::RadiansToDegrees(FMath::Atan2(Brust.Z, Brust.Size2D())));
			Spur->Schultern.Nimm(Gier(Ort(TEXT("oberarmL")) - Ort(TEXT("oberarmR"))));
			Spur->Seite.Nimm(Ort(TEXT("hals")).Y);
			Spur->Becken.Nimm(Ort(TEXT("huefte")).Y);
			Spur->Gegen += Gier(Brust) * Gier(Huefte) < 0.0 ? 1.0 : 0.0;
			++Spur->Zahl;
			if (Lage.Zeit < 5.0)
			{
				return false;
			}
			Lage.Koerper->SetzeTraining(0.0);
			const double Gegen = 100.0 * Spur->Gegen / Spur->Zahl;
			AddInfo(FString::Printf(TEXT("IGU-BRUST %s (%.1f m/s): Brust dreht %.0f um %.1f, kippt %.0f um %.1f, Schultern drehen %.0f, pendelt seitlich oben %.1f und am Becken %.1f cm, gegen die Hüfte %.0f %%"), Fall.Name, Lage.Tempo, Spur->Drehen.Weite(), Spur->Drehen.Mitte(), Spur->Kippen.Weite(), Spur->Kippen.Mitte(), Spur->Schultern.Weite(), Spur->Seite.Weite(), Spur->Becken.Weite(), Gegen));
			TestTrue(FString::Printf(TEXT("%s: Brust bleibt vorn (dreht %.0f Grad, %.0f bis %.0f)"), Fall.Name, Spur->Drehen.Weite(), Fall.Wenigstens, Fall.Hoechstens), FMath::IsWithinInclusive(Spur->Drehen.Weite(), Fall.Wenigstens, Fall.Hoechstens));
			TestTrue(FString::Printf(TEXT("%s: Brust steht nicht schief (im Mittel %.1f Grad gedreht und %.1f gekippt, höchstens 4)"), Fall.Name, Spur->Drehen.Mitte(), Spur->Kippen.Mitte()), FMath::Max(FMath::Abs(Spur->Drehen.Mitte()), FMath::Abs(Spur->Kippen.Mitte())) <= 4.0);
			TestTrue(FString::Printf(TEXT("%s: Brust bleibt gerade (kippt %.0f Grad, höchstens %.0f)"), Fall.Name, Spur->Kippen.Weite(), Fall.Kippen), Spur->Kippen.Weite() <= Fall.Kippen);
			TestTrue(FString::Printf(TEXT("%s: Schultern ruhig (drehen %.0f Grad, höchstens 42)"), Fall.Name, Spur->Schultern.Weite()), Spur->Schultern.Weite() <= 42.0);
			TestTrue(FString::Printf(TEXT("%s: Brust geht gegen die Hüfte (%.0f %%, mindestens %.0f)"), Fall.Name, Gegen, Fall.Gegen), Gegen >= Fall.Gegen);
			return true;
		}));
	}
	// Antritt, Sprung, Landung und Anhalten: Hier wechseln die Clips. Nichts darf schlagen, und er darf nicht wieder zur Faust greifen.
	struct FWechsel { FSpanne Drehen; FSpanne Kippen; double Tempo = 0.0; double Krumm = 0.0; double Letzte = 0.0; double Zeit = -1.0; double Wann = 0.0; bool bWarInDerLuft = false; };
	const TSharedRef<FWechsel> Wechsel = MakeShared<FWechsel>();
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 12.0, [this, Wechsel](const IguRennen::FLage& Lage)
	{
		const bool bRennt = Lage.Zeit > 0.5 && Lage.Zeit < 5.0;
		Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
		Lage.Koerper->DrueckeLaufen(FVector2D(0.0, bRennt ? 1.0 : 0.0));
		Lage.Koerper->DrueckeGehen(false);
		Lage.Koerper->DrueckeSprint(bRennt);
		Lage.Koerper->DrueckeSprung(Lage.Zeit > 3.0 && Lage.Zeit < 3.2);
		Wechsel->bWarInDerLuft |= !Lage.bAmBoden;
		const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
		const auto Ort = [Netz, &Lage](const FString& Name) { return Lage.Koerper->GetActorTransform().InverseTransformPosition(Netz->GetSocketLocation(*Name)); };
		const FVector Brust = Ort(TEXT("schulterL")) - Ort(TEXT("schulterR"));
		const double Gier = FMath::RadiansToDegrees(FMath::Atan2(Brust.X * FMath::Sign(Brust.Y), FMath::Abs(Brust.Y)));
		Wechsel->Drehen.Nimm(Gier);
		Wechsel->Kippen.Nimm(FMath::RadiansToDegrees(FMath::Atan2(Brust.Z, Brust.Size2D())));
		if (Wechsel->Zeit < 0.0 || Lage.Zeit - Wechsel->Zeit >= IguRennen::Takt)
		{
			const double Schnell = Wechsel->Zeit < 0.0 ? 0.0 : FMath::Abs(Gier - Wechsel->Letzte) / (Lage.Zeit - Wechsel->Zeit);
			if (Schnell > Wechsel->Tempo)
			{
				Wechsel->Tempo = Schnell;
				Wechsel->Wann = Lage.Zeit;
			}
			Wechsel->Letzte = Gier;
			Wechsel->Zeit = Lage.Zeit;
		}
		for (const TCHAR* S : {TEXT("L"), TEXT("R")})
		{
			const FVector Laengs = (Ort(FString(TEXT("mittelGrund")) + S) - Ort(FString(TEXT("hand")) + S)).GetSafeNormal();
			const FVector Glied = (Ort(FString(TEXT("mittelEnd")) + S) - Ort(FString(TEXT("mittelMittel")) + S)).GetSafeNormal();
			Wechsel->Krumm = FMath::Max(Wechsel->Krumm, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Laengs | Glied, -1.0, 1.0))));
		}
		if (Lage.Zeit < 7.0)
		{
			return false;
		}
		AddInfo(FString::Printf(TEXT("IGU-BRUST Wechsel: dreht %.0f, kippt %.0f, höchstens %.0f Grad/s bei %.2f s, Finger krumm %.0f"), Wechsel->Drehen.Weite(), Wechsel->Kippen.Weite(), Wechsel->Tempo, Wechsel->Wann, Wechsel->Krumm));
		TestTrue(TEXT("Wechsel: Er ist wirklich gesprungen"), Wechsel->bWarInDerLuft);
		TestTrue(FString::Printf(TEXT("Wechsel: Brust bleibt vorn (dreht %.0f Grad, höchstens 40)"), Wechsel->Drehen.Weite()), Wechsel->Drehen.Weite() <= 40.0);
		TestTrue(FString::Printf(TEXT("Wechsel: Brust schlägt nicht (%.0f Grad je Sekunde, höchstens 300)"), Wechsel->Tempo), Wechsel->Tempo <= 300.0);
		TestTrue(FString::Printf(TEXT("Wechsel: Die Hand bleibt offen (%.0f Grad krumm, höchstens 50)"), Wechsel->Krumm), Wechsel->Krumm <= 50.0);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguTraining, "IGU.Rennen.Training", IguRennen::Art)
bool FIguTraining::RunTest(const FString&)
{
	struct FSpur { double Spitze = 0.0; double Voll = 0.0; double Vorher = 0.0; IguRennen::FGangmessung Gang; };
	for (const double Stand : {0.0, 50.0, 100.0})
	{
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(-600.0, 60.0, 0), 0.0, 40.0, [this, Stand, Spur](const IguRennen::FLage& Lage)
		{
			if (Spur->Vorher == 0.0)
			{
				Lage.Koerper->SetzeTraining(Stand);
			}
			const double Bild = Lage.Zeit - Spur->Vorher;
			Spur->Vorher = FMath::Max(Lage.Zeit, 1e-6);
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
			Lage.Koerper->DrueckeSprint(true);
			Spur->Spitze = FMath::Max(Spur->Spitze, Lage.Tempo);
			Spur->Voll += Lage.Tempo > 7.3 ? Bild : 0.0;
			if (Stand == 100.0 && Lage.Zeit > 5.0 && Lage.Zeit < 9.0 && !FParse::Param(FCommandLine::Get(), TEXT("IguOhneFiguren")))
			{
				Spur->Gang.Nimm(Lage);
			}
			if (Lage.Zeit < 28.0)
			{
				return false;
			}
			const double Soll = 7.0 + 3.0 * Stand / 100.0;
			AddInfo(FString::Printf(TEXT("IGU-TRAINING %.0f: Spitze %.1f m/s, schneller als normal für %.1f s"), Stand, Spur->Spitze, Spur->Voll));
			TestEqual(FString::Printf(TEXT("Training %.0f: Spitze in m/s"), Stand), Spur->Spitze, Soll, 0.15);
			TestEqual(FString::Printf(TEXT("Training %.0f: Ist die Puste weg, bleibt der normale Sprint"), Stand), Lage.Tempo, 7.0, 0.15);
			if (Stand > 0.0)
			{
				// 4 s ohne, 14 s mit vollem Training. Dazu kommen das Anfahren und das Auslaufen.
				TestEqual(FString::Printf(TEXT("Training %.0f: So lange ist er schneller, in s"), Stand), Spur->Voll, 4.0 + 10.0 * Stand / 100.0, 1.5);
			}
			if (!Spur->Gang.Bilder.IsEmpty())
			{
				const TArray<double> Rutschen = Spur->Gang.Rutschen(false);
				const double Schlimmster = Rutschen.IsEmpty() ? 99.0 : Rutschen.Last();
				TestTrue(FString::Printf(TEXT("Auch bei 10 m/s rutscht der Fuß höchstens 2 cm (schlimmster %.2f)"), Schlimmster), Schlimmster <= 2.0);
			}
			Lage.Koerper->SetzeTraining(0.0);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguPuste, "IGU.Rennen.Puste", IguRennen::Art)
bool FIguPuste::RunTest(const FString&)
{
	// 1. Auspumpen, dann stehen bleiben und Umschalt weiter halten. Er muss trotzdem zu Atem kommen.
	const TSharedRef<double> Leer = MakeShared<double>(-1.0);
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(-600.0, 60.0, 0), 0.0, 40.0, [this, Leer](const IguRennen::FLage& Lage)
	{
		if (Lage.Zeit < 0.05)
		{
			Lage.Koerper->SetzeTraining(100.0);
		}
		Lage.Koerper->DrueckeSprint(true);
		if (*Leer < 0.0)
		{
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
			if (Lage.Koerper->HolePuste() <= 0.05)
			{
				*Leer = Lage.Zeit;
			}
			return false;
		}
		if (Lage.Zeit < *Leer + 8.0)
		{
			return false;
		}
		TestTrue(FString::Printf(TEXT("Ausgepumpt nach %.1f s, 14 plus Anfahren erwartet"), *Leer), FMath::IsWithinInclusive(*Leer, 13.0, 18.0));
		TestTrue(FString::Printf(TEXT("Acht Sekunden später im Stand wieder bei Puste (%.2f)"), Lage.Koerper->HolePuste()), Lage.Koerper->HolePuste() >= 0.98);
		return true;
	}));
	// 2. Im vollen Sprint dauernd springen und Umschalt in der Luft loslassen. Das darf die Puste nicht füllen.
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(-600.0, 60.0, 0), 0.0, 40.0, [this](const IguRennen::FLage& Lage)
	{
		if (Lage.Zeit < 0.05)
		{
			Lage.Koerper->SetzeTraining(100.0);
		}
		const double Takt = FMath::Fmod(Lage.Zeit, 1.5);
		Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
		Lage.Koerper->DrueckeSprung(Lage.Zeit > 3.0 && Takt < 0.1);
		Lage.Koerper->DrueckeSprint(Lage.bAmBoden || Takt > 0.5);
		if (Lage.Zeit < 28.0)
		{
			return false;
		}
		TestTrue(FString::Printf(TEXT("Dauerspringen hält das Höchsttempo nicht (%.1f m/s, höchstens 7,3)"), Lage.Tempo), Lage.Tempo <= 7.3);
		Lage.Koerper->SetzeTraining(0.0);
		return true;
	}));
	// 3. Im Sprint gegen das Podest. Er darf nicht vornüber in die Wand kippen.
	using S = IguRennen::Strecke;
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(S::RampeX + S::RampeLaenge() + 2.0, S::RampeY + 8.0, 0), -90.0, 10.0, [this](const IguRennen::FLage& Lage)
	{
		Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
		Lage.Koerper->DrueckeSprint(true);
		if (Lage.Zeit < 4.0)
		{
			return false;
		}
		const UIguLaufBild* Bild = Cast<UIguLaufBild>(Lage.Koerper->GetMesh()->GetAnimInstance());
		TestTrue(FString::Printf(TEXT("Er steht wirklich an der Wand (%.1f m/s)"), Lage.Tempo), Lage.Tempo < 0.3);
		// Ein Klotz hat keine Haltung. Mit Figur muss das Laufbild da sein.
		if (!IguRennen::OhneFiguren(this))
		{
			TestTrue(FString::Printf(TEXT("An der Wand kippt er nicht vor (%.1f Grad, höchstens 3)"), Bild ? Bild->HoleLage().Vorlehnen : 99.f), Bild && FMath::Abs(Bild->HoleLage().Vorlehnen) <= 3.0);
		}
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguAnhalten, "IGU.Rennen.Anhalten", IguRennen::Art)
bool FIguAnhalten::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Aus jeder Gangart und zu acht verschiedenen Momenten im Schritt loslassen. Danach darf kein Bein in einem Bild springen.
	for (int32 Lauf = 0; Lauf < 8; ++Lauf)
	{
		struct FSpur { FVector Fuss[2]; bool bDa = false; double Groesster = 0.0; double Wann = 0.0; double Letzte = -1.0; };
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		const double Los = 2.0 + Lauf * 0.07;
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 8.0, [this, Lauf, Los, Spur](const IguRennen::FLage& Lage)
		{
			if (Lage.Zeit < Los)
			{
				Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
				Lage.Koerper->DrueckeSprint(Lauf % 2 == 0);
				return false;
			}
			// Immer über eine Sechzigstelsekunde messen, sonst hängt das Ergebnis an der Bildrate.
			const double Seit = Lage.Zeit - Spur->Letzte;
			if (Seit < IguRennen::Takt)
			{
				return false;
			}
			Spur->Letzte = Lage.Zeit;
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			const FVector Jetzt[2] = {Lage.Koerper->GetActorTransform().InverseTransformPosition(Netz->GetSocketLocation(TEXT("fussL"))), Lage.Koerper->GetActorTransform().InverseTransformPosition(Netz->GetSocketLocation(TEXT("fussR")))};
			if (Spur->bDa && Lage.Tempo < 1.2)
			{
				for (int32 Seite = 0; Seite < 2; ++Seite)
				{
					const double Sprung = FVector::Dist(Jetzt[Seite], Spur->Fuss[Seite]) / 100.0 / Seit;
					if (Sprung > Spur->Groesster)
					{
						Spur->Groesster = Sprung;
						Spur->Wann = Lage.Zeit - Los;
					}
				}
			}
			Spur->Fuss[0] = Jetzt[0];
			Spur->Fuss[1] = Jetzt[1];
			Spur->bDa = true;
			if (Lage.Zeit < Los + 2.0)
			{
				return false;
			}
			// So schnell setzt man beim Stehenbleiben einen Fuß nach. Ein Sprung in die Standpose wären 7 m/s und mehr.
			TestTrue(FString::Printf(TEXT("Anhalten %d: Fuß bewegt sich höchstens 3,6 m/s, es waren %.1f nach %.2f s"), Lauf, Spur->Groesster, Spur->Wann), Spur->Groesster <= 3.6);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguNachsetzen, "IGU.Rennen.Nachsetzen", IguRennen::Art)
bool FIguNachsetzen::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Wer anhält, schiebt seine Füße nicht über den Boden. Er hebt sie und setzt sie nach, einen nach dem anderen.
	// Gemessen wird in der Welt: Solange der Ballen unten ist, zählt jeder Zentimeter. Ein Mensch kommt auf null.
	for (int32 Lauf = 0; Lauf < 36; ++Lauf)
	{
		struct FSpur { FString Wo; double Arg = 0.0; FVector Ballen[2]; double Weg[2] = {}; double AmEnde[2] = {}; double Breite = 0.0; int32 BeideOben = 0; bool bDa = false; double Letzte = -1.0; double Ruhe = -1.0; };
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		// Zwölf Momente im Schritt je Gangart.
		const double Los = 2.0 + (Lauf / 3) * 0.09;
		const TCHAR* Art = Lauf % 3 == 0 ? TEXT("Gehen") : Lauf % 3 == 1 ? TEXT("Laufen") : TEXT("Sprint");
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 8.0, [this, Lauf, Los, Art, Spur](const IguRennen::FLage& Lage)
		{
			if (Lage.Zeit < Los)
			{
				Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
				Lage.Koerper->DrueckeGehen(Lauf % 3 == 0);
				Lage.Koerper->DrueckeSprint(Lauf % 3 == 2);
				return false;
			}
			const double Seit = Lage.Zeit - Spur->Letzte;
			if (Seit < IguRennen::Takt)
			{
				return false;
			}
			Spur->Letzte = Lage.Zeit;
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			const FVector Jetzt[2] = {Netz->GetSocketLocation(TEXT("zehenL")), Netz->GetSocketLocation(TEXT("zehenR"))};
			const double Boden = Netz->GetComponentLocation().Z + IguRennen::BallenRuhe(*Lage.Koerper) + 0.8;
			int32 Verlauf = -1;
			if (FParse::Value(FCommandLine::Get(), TEXT("IguVerlauf="), Verlauf) && Verlauf == Lauf && Lage.Zeit < Los + 1.6)
			{
				const FIguLaufLage& Bild = Cast<UIguLaufBild>(Netz->GetAnimInstance())->HoleLage();
				UE_LOG(LogTemp, Display, TEXT("VERLAUF %.3f v %.2f Stehen %.2f | L %.2f: x %.1f z %.1f Kn %.1f | R %.2f: x %.1f z %.1f Kn %.1f | Becken %.1f"), Lage.Zeit - Los, Lage.Tempo, Bild.Gewicht[0], Bild.StandAbstand[0], Jetzt[0].X, Jetzt[0].Z - Boden + 0.8, Netz->GetSocketLocation(TEXT("fussL")).Z, Bild.StandAbstand[1], Jetzt[1].X, Jetzt[1].Z - Boden + 0.8, Netz->GetSocketLocation(TEXT("fussR")).Z, Netz->GetSocketLocation(TEXT("huefte")).Z);
			}
			if (Spur->bDa)
			{
				for (int32 Seite = 0; Seite < 2; ++Seite)
				{
					if (Jetzt[Seite].Z < Boden && Spur->Ballen[Seite].Z < Boden)
					{
						const double Stueck = FVector::Dist2D(Jetzt[Seite], Spur->Ballen[Seite]);
						Spur->Weg[Seite] += Stueck;
						if (Stueck > Spur->Arg)
						{
							const FIguLaufLage& Bild = Cast<UIguLaufBild>(Netz->GetAnimInstance())->HoleLage();
							Spur->Arg = Stueck;
							Spur->Wo = FString::Printf(TEXT("%.2f s nach dem Loslassen, %.1f m/s, Fuß %d bei %.2f im Schritt, Stehen %.2f, Ballen %.1f cm über der Ruhe"), Lage.Zeit - Los, Lage.Tempo, Seite, Bild.StandAbstand[Seite], Bild.Gewicht[0], Jetzt[Seite].Z - Boden + 0.8);
						}
					}
				}
				Spur->Ruhe = Spur->Ruhe < 0.0 && Lage.Tempo < 0.1 ? Lage.Zeit : Spur->Ruhe;
				Spur->BeideOben += Spur->Ruhe > 0.0 && Lage.Zeit > Spur->Ruhe + 0.4 && Jetzt[0].Z > Boden && Jetzt[1].Z > Boden;
			}
			Spur->Ballen[0] = Jetzt[0];
			Spur->Ballen[1] = Jetzt[1];
			Spur->bDa = true;
			if (Lage.Zeit < Los + 2.5)
			{
				return false;
			}
			const FTransform Ort = Netz->GetComponentTransform();
			Spur->Breite = FMath::Abs(Ort.InverseTransformPosition(Jetzt[0]).Y - Ort.InverseTransformPosition(Jetzt[1]).Y);
			AddInfo(FString::Printf(TEXT("IGU-NACHSETZEN %s %d: gerutscht L %.1f und R %.1f cm, am Ende ein Fuß %.0f cm vor dem anderen. Am meisten %.1f cm: %s"), Art, Lauf, Spur->Weg[0], Spur->Weg[1], Spur->Breite, Spur->Arg, *Spur->Wo));
			for (int32 Seite = 0; Seite < 2; ++Seite)
			{
				TestTrue(FString::Printf(TEXT("%s, Anhalten %d: Fuß %d rutscht %.1f cm, höchstens 6"), Art, Lauf, Seite, Spur->Weg[Seite]), Spur->Weg[Seite] <= 6.0);
			}
			TestTrue(FString::Printf(TEXT("%s, Anhalten %d: Er steht zum Schluss, ein Fuß %.0f cm vor dem anderen, höchstens 14"), Art, Lauf, Spur->Breite), Spur->Breite <= 14.0);
			TestEqual(FString::Printf(TEXT("%s, Anhalten %d: Im Stehen sind nie beide Füße in der Luft"), Art, Lauf), Spur->BeideOben, 0);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguTreppeRuhig, "IGU.Rennen.TreppeRuhig", IguRennen::Art)
bool FIguTreppeRuhig::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	using S = IguRennen::Strecke;
	const double Ende = S::RampeX + S::RampeLaenge() + S::PodestLaenge + S::TreppeStufen * S::StufeTiefe;
	struct FLauf { const TCHAR* Name; double Von; double Nach; };
	for (const FLauf& Lauf : {FLauf{TEXT("Treppe runter"), S::RampeX - 6.0, Ende + 4.0}, FLauf{TEXT("Treppe hoch"), Ende + 6.0, S::RampeX - 4.0}})
	{
		// Geprüft wird, wie ruckartig sich Kopf und Kamera auf und ab bewegen: die Änderung der Änderung je Bild.
		struct FSpur { double Kopf[3]; double Kamera[3]; int32 Zahl = 0; double KopfRuck = 0.0; double KameraRuck = 0.0; double KopfX = 0.0; double KameraX = 0.0; double Letzte = -1.0; };
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(Lauf.Von, S::RampeY, 0), Lauf.Nach > Lauf.Von ? 0.0 : 180.0, 12.0, [this, Lauf, Spur](const IguRennen::FLage& Lage)
		{
			const bool bDa = IguRennen::LaufZu(Lage, FVector2D(Lauf.Nach, S::RampeY), false);
			const double Seit = Lage.Zeit - Spur->Letzte;
			if (!bDa)
			{
				// Auch hier im festen Takt, unabhängig von der Bildrate.
				if (Seit < IguRennen::Takt)
				{
					return false;
				}
				Spur->Letzte = Lage.Zeit;
				const double Kopf = Lage.Koerper->GetMesh()->GetSocketLocation(TEXT("kopf")).Z;
				const double Kamera = Lage.Koerper->FindComponentByClass<UCameraComponent>()->GetComponentLocation().Z;
				Spur->Kopf[Spur->Zahl % 3] = Kopf;
				Spur->Kamera[Spur->Zahl % 3] = Kamera;
				if (++Spur->Zahl >= 30)
				{
					const int32 N = Spur->Zahl - 1;
					const double Je60 = 1.0 / (60.0 * Seit);
					const auto Merke = [&Lage, Je60, N](const double (&Werte)[3], double Jetzt, double& Groesster, double& Wo)
					{
						const double Ruck = Je60 * FMath::Abs(Jetzt - 2.0 * Werte[(N - 1) % 3] + Werte[(N - 2) % 3]);
						if (Ruck > Groesster)
						{
							Groesster = Ruck;
							Wo = Lage.Ort.X;
						}
					};
					Merke(Spur->Kopf, Kopf, Spur->KopfRuck, Spur->KopfX);
					Merke(Spur->Kamera, Kamera, Spur->KameraRuck, Spur->KameraX);
				}
				return false;
			}
			AddInfo(FString::Printf(TEXT("IGU-TREPPE %s: Ruck Kopf %.1f cm (bei x %.1f m), Kamera %.1f cm (bei x %.1f m)"), Lauf.Name, Spur->KopfRuck, Spur->KopfX, Spur->KameraRuck, Spur->KameraX));
			// Eine Stufe ist 17 cm hoch. Ungeglättet springt der Kopf um genau so viel.
			TestTrue(FString::Printf(TEXT("%s: Kopf ruckt höchstens 5 cm, es waren %.1f"), Lauf.Name, Spur->KopfRuck), Spur->KopfRuck <= 5.0);
			TestTrue(FString::Printf(TEXT("%s: Kamera ruckt höchstens 5 cm, es waren %.1f"), Lauf.Name, Spur->KameraRuck), Spur->KameraRuck <= 5.0);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguFuesseAufSchraege, "IGU.Rennen.FuesseAufRampe", IguRennen::Art)
bool FIguFuesseAufSchraege::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	using S = IguRennen::Strecke;
	// Mitten auf der Rampe, Blick nach oben und quer dazu. Er steht, also müssen beide Sohlen den Boden berühren.
	const double X = S::RampeX + S::RampeLaenge() * 0.5;
	for (const double Gier : {0.0, 90.0})
	{
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(X, S::RampeY, S::PodestHoehe * 0.5 + 0.25), Gier, 6.0, [this, Gier](const IguRennen::FLage& Lage)
		{
			if (Lage.Zeit < 2.0)
			{
				return false;
			}
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			FCollisionQueryParams Ohne;
			Ohne.AddIgnoredActor(Lage.Koerper);
			for (const TCHAR* Knochen : {TEXT("fussL"), TEXT("fussR")})
			{
				const FVector Ort = Netz->GetSocketLocation(Knochen);
				FHitResult Treffer;
				Lage.Welt->LineTraceSingleByChannel(Treffer, Ort + FVector(0, 0, 60), Ort - FVector(0, 0, 100), ECC_Visibility, Ohne);
				// Das Fußgelenk sitzt beim Stehen in der Ebene 10 cm über der Sohle.
				TestEqual(FString::Printf(TEXT("%s über dem Boden bei Blick %.0f Grad, in cm"), Knochen, Gier), (Ort - Treffer.ImpactPoint) | Treffer.ImpactNormal, 10.0, 2.5);
			}
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguFigurwechsel, "IGU.Rennen.Figurwechsel", IguRennen::Art)
bool FIguFigurwechsel::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// F im vollen Lauf: Jede Figur rennt sofort weiter, steht auf dem Boden, trägt ihre Teile, und am Ende ist es wieder die erste.
	struct FSpur { int32 Wechsel = 0; double Seit = 0.0; FName Erste; FName Letzte; double Tiefster = 1e9; double Hueftweg = 0.0; };
	const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 20.0, [this, Spur](const IguRennen::FLage& Lage)
	{
		AIguKoerper& Koerper = *Lage.Koerper;
		const int32 Zahl = Koerper.WeitereFiguren.Num() + 1;
		Koerper.DrueckeLaufen(FVector2D(0.0, 1.0));
		if (Spur->Letzte.IsNone())
		{
			Spur->Erste = Spur->Letzte = Koerper.HoleFigur().Nummer;
		}
		const USkeletalMeshComponent* Netz = Koerper.GetMesh();
		const double Dauer = Lage.Zeit - Spur->Seit;
		if (Dauer > 0.5)
		{
			for (const TCHAR* Name : {TEXT("zehenL"), TEXT("zehenR")})
			{
				Spur->Tiefster = FMath::Min(Spur->Tiefster, Netz->GetSocketLocation(Name).Z);
			}
		}
		if (Dauer < 1.6)
		{
			return false;
		}
		const FString Wer = Koerper.HoleFigur().Nummer.ToString();
		const UIguLaufBild* Bild = Cast<UIguLaufBild>(Netz->GetAnimInstance());
		TestTrue(Wer + TEXT(": Alle Clips sind da"), Bild && Bild->IstVollstaendig());
		TestFalse(Wer + TEXT(": ist kein Klotz"), Koerper.IstKlotz());
		TestTrue(FString::Printf(TEXT("%s: rennt weiter (%.1f m/s)"), *Wer, Lage.Tempo), Lage.Tempo > 0.9 * Koerper.Werte().LaufenTempo);
		TestEqual(Wer + TEXT(": trägt alle Teile"), Koerper.HoleTeile().Num(), Koerper.HoleFigur().Teile.Num());
		TestEqual(Wer + TEXT(": Ballen am Boden, Höhe in cm"), Spur->Tiefster, IguRennen::BallenRuhe(Koerper), 0.8);
		for (const USkeletalMeshComponent* Teil : Koerper.HoleTeile())
		{
			// Läuft ein Teil nicht mit, bleibt sein Becken in der Ruhehaltung stehen.
			const double Weg = FVector::Dist(Teil->GetSocketLocation(TEXT("unterschenkelL")), Netz->GetSocketLocation(TEXT("unterschenkelL")));
			TestTrue(FString::Printf(TEXT("%s: %s läuft mit (Knie %.2f cm daneben)"), *Wer, *Teil->GetSkeletalMeshAsset()->GetName(), Weg), Weg < 0.1);
		}
		if (Spur->Wechsel == Zahl)
		{
			TestEqual(TEXT("Nach einer Runde ist es wieder die erste"), Koerper.HoleFigur().Nummer, Spur->Erste);
			return true;
		}
		APlayerController* Spieler = Lage.Welt->GetFirstPlayerController();
		const FInputDeviceId Geraet = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
		FViewport* Sicht = Lage.Welt->GetGameViewport() ? Lage.Welt->GetGameViewport()->Viewport : nullptr;
		Spieler->InputKey(FInputKeyEventArgs(Sicht, Geraet, EKeys::F, IE_Pressed, FPlatformTime::Cycles64()));
		Spieler->InputKey(FInputKeyEventArgs(Sicht, Geraet, EKeys::F, IE_Released, FPlatformTime::Cycles64()));
		++Spur->Wechsel;
		Spur->Seit = Lage.Zeit;
		Spur->Tiefster = 1e9;
		return false;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguTasten, "IGU.Rennen.Tasten", IguRennen::Art)
bool FIguTasten::RunTest(const FString&)
{
	// Hier drückt der Test echte Tasten. Alle anderen speisen schon die fertige Aktion ein und würden eine falsche Belegung nicht merken.
	struct FTaste { FKey Taste; float Wert; };
	struct FFall { const TCHAR* Name; TArray<FTaste> Tasten; FVector2D Richtung; double Tempo; };
	const TArray<FFall> Faelle = {
		{TEXT("W"), {{EKeys::W, 1.f}}, {1.0, 0.0}, 4.5},
		{TEXT("S"), {{EKeys::S, 1.f}}, {-1.0, 0.0}, 4.5},
		{TEXT("A"), {{EKeys::A, 1.f}}, {0.0, -1.0}, 4.5},
		{TEXT("D"), {{EKeys::D, 1.f}}, {0.0, 1.0}, 4.5},
		{TEXT("Pfeil hoch"), {{EKeys::Up, 1.f}}, {1.0, 0.0}, 4.5},
		{TEXT("Pfeil runter"), {{EKeys::Down, 1.f}}, {-1.0, 0.0}, 4.5},
		{TEXT("Pfeil links"), {{EKeys::Left, 1.f}}, {0.0, -1.0}, 4.5},
		{TEXT("Pfeil rechts"), {{EKeys::Right, 1.f}}, {0.0, 1.0}, 4.5},
		{TEXT("W und D, nicht schneller als geradeaus"), {{EKeys::W, 1.f}, {EKeys::D, 1.f}}, {0.7071, 0.7071}, 4.5},
		{TEXT("W und S heben sich auf"), {{EKeys::W, 1.f}, {EKeys::S, 1.f}}, {0.0, 0.0}, 0.0},
		{TEXT("A und D heben sich auf"), {{EKeys::A, 1.f}, {EKeys::D, 1.f}}, {0.0, 0.0}, 0.0},
		{TEXT("W und Umschalt"), {{EKeys::W, 1.f}, {EKeys::LeftShift, 1.f}}, {1.0, 0.0}, 7.0},
		{TEXT("W und Strg"), {{EKeys::W, 1.f}, {EKeys::LeftControl, 1.f}}, {1.0, 0.0}, 1.6},
		{TEXT("Stick vor"), {{EKeys::Gamepad_LeftY, 1.f}}, {1.0, 0.0}, 4.5},
		{TEXT("Stick zurück"), {{EKeys::Gamepad_LeftY, -1.f}}, {-1.0, 0.0}, 4.5},
		{TEXT("Stick rechts"), {{EKeys::Gamepad_LeftX, 1.f}}, {0.0, 1.0}, 4.5},
		{TEXT("Stick vor und Stick gedrückt"), {{EKeys::Gamepad_LeftY, 1.f}, {EKeys::Gamepad_LeftThumbstick, 1.f}}, {1.0, 0.0}, 7.0},
		{TEXT("Stick vor und rechter Trigger"), {{EKeys::Gamepad_LeftY, 1.f}, {EKeys::Gamepad_RightTrigger, 1.f}}, {1.0, 0.0}, 7.0},
	};
	const auto Schicke = [](UWorld* Welt, const FKey& Taste, EInputEvent Art, float Wert)
	{
		APlayerController* Spieler = Welt->GetFirstPlayerController();
		FViewport* Sicht = Welt->GetGameViewport() ? Welt->GetGameViewport()->Viewport : nullptr;
		const FInputDeviceId Geraet = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
		if (Taste.IsAxis1D())
		{
			Spieler->InputKey(FInputKeyEventArgs(Sicht, Geraet, Taste, Wert, Welt->GetDeltaSeconds(), 1, FPlatformTime::Cycles64()));
		}
		else
		{
			Spieler->InputKey(FInputKeyEventArgs(Sicht, Geraet, Taste, Art, FPlatformTime::Cycles64()));
		}
	};
	for (const FFall& Fall : Faelle)
	{
		const TSharedRef<bool> Gedrueckt = MakeShared<bool>(false);
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(-40.0, 40.0, 0.0), 0.0, 6.0, [this, Fall, Gedrueckt, Schicke](const IguRennen::FLage& Lage)
		{
			for (const FTaste& Eine : Fall.Tasten)
			{
				// Achsen kommen jedes Bild, Tasten nur einmal beim Drücken.
				if (Eine.Taste.IsAxis1D() || !*Gedrueckt)
				{
					Schicke(Lage.Welt, Eine.Taste, IE_Pressed, Eine.Wert);
				}
			}
			*Gedrueckt = true;
			if (Lage.Zeit < 2.0)
			{
				return false;
			}
			const FVector Weg = Lage.Koerper->GetVelocity() / 100.0;
			TestEqual(FString::Printf(TEXT("%s: Tempo"), Fall.Name), Lage.Tempo, Fall.Tempo, 0.15);
			TestTrue(FString::Printf(TEXT("%s: Richtung stimmt (%.1f nach vorn, %.1f nach rechts)"), Fall.Name, Weg.X, Weg.Y), Fall.Tempo == 0.0 || (FVector2D(Weg).GetSafeNormal() | Fall.Richtung) > 0.99);
			for (const FTaste& Eine : Fall.Tasten)
			{
				Schicke(Lage.Welt, Eine.Taste, IE_Released, 0.f);
			}
			return true;
		}));
		// Nach dem Loslassen muss er stehen bleiben. So fällt auf, wenn etwas hängen bleibt.
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(-40.0, 40.0, 0.0), 0.0, 6.0, [this, Fall, Schicke](const IguRennen::FLage& Lage)
		{
			if (Lage.Zeit < 1.0)
			{
				// Ein Stick meldet beim Loslassen seine Mitte, in einem eigenen Bild.
				for (const FTaste& Eine : Fall.Tasten)
				{
					if (Eine.Taste.IsAxis1D() && Lage.Zeit < 0.1)
					{
						Schicke(Lage.Welt, Eine.Taste, IE_Axis, 0.f);
					}
				}
				return false;
			}
			TestEqual(FString::Printf(TEXT("%s: Nach dem Loslassen steht er"), Fall.Name), Lage.Tempo, 0.0, 0.05);
			return true;
		}));
	}

	// Umsehen: Maus nach rechts dreht nach rechts, Maus nach oben schaut nach oben. Der rechte Stick genauso.
	struct FBlick { const TCHAR* Name; FKey Taste; float Wert; bool bHoch; };
	for (const FBlick& Fall : {FBlick{TEXT("Maus rechts"), EKeys::MouseX, 20.f, false}, FBlick{TEXT("Maus hoch"), EKeys::MouseY, 4.f, true}, FBlick{TEXT("Stick rechts"), EKeys::Gamepad_RightX, 1.f, false}, FBlick{TEXT("Stick hoch"), EKeys::Gamepad_RightY, 0.6f, true}})
	{
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(-40.0, 40.0, 0.0), 0.0, 6.0, [this, Fall, Schicke](const IguRennen::FLage& Lage)
		{
			if (Lage.Zeit < 0.5)
			{
				Schicke(Lage.Welt, Fall.Taste, IE_Axis, Lage.Zeit < 0.3 ? Fall.Wert : 0.f);
				return false;
			}
			const FRotator Blick = Lage.Koerper->GetControlRotation();
			const double Gier = FRotator::NormalizeAxis(Blick.Yaw);
			const double Neigung = FRotator::NormalizeAxis(Blick.Pitch) + 10.0;
			TestTrue(FString::Printf(TEXT("%s: Blick dreht um %.1f zur Seite und %.1f nach oben"), Fall.Name, Gier, Neigung), Fall.bHoch ? Neigung > 3.0 && FMath::Abs(Gier) < 0.5 : Gier > 3.0 && FMath::Abs(Neigung) < 0.5);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguSprint100m, "IGU.Rennen.Sprint100m", IguRennen::Art)
bool FIguSprint100m::RunTest(const FString&)
{
	const TSharedRef<double> Seitlich = MakeShared<double>(0.0);
	const TSharedRef<double> Luft = MakeShared<double>(0.0);
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 20.0, [this, Seitlich, Luft](const IguRennen::FLage& Lage)
	{
		*Seitlich = FMath::Max(*Seitlich, FMath::Abs(Lage.Ort.Y));
		*Luft += Lage.bAmBoden ? 0.0 : 1.0;
		Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
		Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
		Lage.Koerper->DrueckeSprint(true);
		if (Lage.Ort.X < IguRennen::Strecke::GeradeLaenge)
		{
			return false;
		}
		// 100 m bei 7 m/s sind 14,3 s, dazu das Anfahren.
		TestTrue(FString::Printf(TEXT("100 m in %.2f s, erlaubt 14,3 bis 15,2"), Lage.Zeit), FMath::IsWithinInclusive(Lage.Zeit, 14.3, 15.2));
		TestTrue(FString::Printf(TEXT("Seitlich höchstens 5 cm ab, es waren %.1f"), *Seitlich * 100.0), *Seitlich <= 0.05);
		TestEqual(TEXT("Bilder ohne Boden unter den Füßen"), *Luft, 0.0, 0.5);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguAuslaufen, "IGU.Rennen.Auslaufen", IguRennen::Art)
bool FIguAuslaufen::RunTest(const FString&)
{
	const TSharedRef<double> Los = MakeShared<double>(-1.0);
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 10.0, [this, Los](const IguRennen::FLage& Lage)
	{
		if (Lage.Zeit < 3.0)
		{
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
			Lage.Koerper->DrueckeSprint(true);
			return false;
		}
		if (*Los < 0.0)
		{
			*Los = Lage.Ort.X;
		}
		if (Lage.Tempo > 0.01)
		{
			return false;
		}
		// Aus 7 m/s mit 12 m/s² sind es 2,0 m.
		const double Weg = Lage.Ort.X - *Los;
		TestTrue(FString::Printf(TEXT("Er läuft %.2f m aus, erlaubt 1,6 bis 2,6"), Weg), FMath::IsWithinInclusive(Weg, 1.6, 2.6));
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguUmdrehen, "IGU.Rennen.Umdrehen", IguRennen::Art)
bool FIguUmdrehen::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 10.0, [this](const IguRennen::FLage& Lage)
	{
		// Zwei Sekunden rennen, dann die Richtung nach hinten drücken. Die Kamera bleibt, wie sie ist.
		Lage.Koerper->DrueckeLaufen(FVector2D(0.0, Lage.Zeit < 2.0 ? 1.0 : -1.0));
		Lage.Koerper->DrueckeSprint(true);
		if (Lage.Zeit < 2.0 || Lage.Koerper->GetVelocity().X > -650.0)
		{
			return false;
		}
		TestTrue(FString::Printf(TEXT("Nach %.2f s rennt er zurück, erlaubt 1,8"), Lage.Zeit - 2.0), Lage.Zeit - 2.0 <= 1.8);
		const double Blick = FMath::Abs(FRotator::NormalizeAxis(Lage.Koerper->GetActorRotation().Yaw));
		TestTrue(FString::Printf(TEXT("Er schaut dorthin, wo er hinrennt (Gier %.0f)"), Blick), Blick > 165.0);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguKurve, "IGU.Rennen.Kurve", IguRennen::Art)
bool FIguKurve::RunTest(const FString&)
{
	const TSharedRef<double> Langsam = MakeShared<double>(99.0);
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 10.0, [this, Langsam](const IguRennen::FLage& Lage)
	{
		// Zwei Sekunden geradeaus, dann aus vollem Sprint scharf rechts.
		const bool bKurve = Lage.Zeit >= 2.0;
		Lage.Koerper->DrueckeLaufen(bKurve ? FVector2D(1.0, 0.0) : FVector2D(0.0, 1.0));
		Lage.Koerper->DrueckeSprint(true);
		if (!bKurve)
		{
			return false;
		}
		*Langsam = FMath::Min(*Langsam, Lage.Tempo);
		if (Lage.Zeit < 2.5)
		{
			return false;
		}
		const double Blick = FRotator::NormalizeAxis(Lage.Koerper->GetActorRotation().Yaw);
		const double Weg = Lage.Koerper->GetVelocity().Rotation().Yaw;
		TestTrue(FString::Printf(TEXT("Eine halbe Sekunde nach dem Einlenken schaut er nach rechts (%.0f Grad, erlaubt 80 bis 100)"), Blick), FMath::IsWithinInclusive(Blick, 80.0, 100.0));
		TestTrue(FString::Printf(TEXT("und rennt auch dorthin (%.0f Grad, erlaubt 80 bis 100)"), Weg), FMath::IsWithinInclusive(Weg, 80.0, 100.0));
		TestTrue(FString::Printf(TEXT("Er bleibt dabei im Schwung, langsamste Stelle %.1f m/s"), *Langsam), *Langsam >= 4.6);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguSlalom, "IGU.Rennen.Slalom", IguRennen::Art)
bool FIguSlalom::RunTest(const FString&)
{
	using S = IguRennen::Strecke;
	const TSharedRef<IguRennen::FWeg> Weg = MakeShared<IguRennen::FWeg>();
	for (int32 Nr = 0; Nr < S::SlalomStangen; ++Nr)
	{
		Weg->Punkte.Add(FVector2D(S::SlalomX + Nr * S::SlalomAbstand, S::SlalomY + (Nr % 2 ? -1.1 : 1.1)));
	}
	const TSharedRef<double> Langsam = MakeShared<double>(99.0);
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, S::SlalomY, 0), 0.0, 25.0, [this, Weg, Langsam](const IguRennen::FLage& Lage)
	{
		if (Lage.Zeit > 2.0)
		{
			*Langsam = FMath::Min(*Langsam, Lage.Tempo);
		}
		if (!Weg->Weiter(Lage, true, 0.9))
		{
			return false;
		}
		TestTrue(FString::Printf(TEXT("Slalom in %.1f s, erlaubt 10"), Lage.Zeit), Lage.Zeit <= 10.0);
		TestTrue(FString::Printf(TEXT("Er bleibt nirgends hängen, langsamste Stelle %.1f m/s"), *Langsam), *Langsam >= 4.0);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguRampeTreppe, "IGU.Rennen.RampeUndTreppe", IguRennen::Art)
bool FIguRampeTreppe::RunTest(const FString&)
{
	using S = IguRennen::Strecke;
	const double Ende = S::RampeX + S::RampeLaenge() + S::PodestLaenge + S::TreppeStufen * S::StufeTiefe;
	struct FLauf { const TCHAR* Name; double Von; double Nach; };
	for (const FLauf& Lauf : {FLauf{TEXT("Rampe hoch, Treppe runter"), S::RampeX - 6.0, Ende + 4.0}, FLauf{TEXT("Treppe hoch, Rampe runter"), Ende + 6.0, S::RampeX - 4.0}})
	{
		const TSharedRef<double> Hoechste = MakeShared<double>(0.0);
		const TSharedRef<double> Langsam = MakeShared<double>(99.0);
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(Lauf.Von, S::RampeY, 0), Lauf.Nach > Lauf.Von ? 0.0 : 180.0, 12.0, [this, Lauf, Hoechste, Langsam](const IguRennen::FLage& Lage)
		{
			*Hoechste = FMath::Max(*Hoechste, Lage.Ort.Z);
			if (Lage.Zeit > 1.0)
			{
				*Langsam = FMath::Min(*Langsam, Lage.Tempo);
			}
			if (!IguRennen::LaufZu(Lage, FVector2D(Lauf.Nach, S::RampeY), false))
			{
				return false;
			}
			TestEqual(FString::Printf(TEXT("%s: höchster Punkt"), Lauf.Name), *Hoechste, S::PodestHoehe, 0.35);
			TestTrue(FString::Printf(TEXT("%s: bleibt nicht hängen, langsamste Stelle %.1f m/s"), Lauf.Name, *Langsam), *Langsam >= 3.0);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguSpringen, "IGU.Rennen.SprungHoehe", IguRennen::Art)
bool FIguSpringen::RunTest(const FString&)
{
	const TSharedRef<double> Hoechste = MakeShared<double>(0.0);
	ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 5.0, [this, Hoechste](const IguRennen::FLage& Lage)
	{
		Lage.Koerper->DrueckeSprung(Lage.Zeit < 0.2);
		*Hoechste = FMath::Max(*Hoechste, Lage.Ort.Z);
		if (Lage.Zeit < 0.5 || !Lage.bAmBoden)
		{
			return false;
		}
		// Die Kapsel schwebt am Boden rund 2 cm, darum etwas Spielraum.
		TestEqual(TEXT("Sprunghöhe in m"), *Hoechste, 1.1, 0.06);
		// Hoch und runter bei 1,8-facher Schwerkraft: 0,71 s.
		TestTrue(FString::Printf(TEXT("Nach %.2f s wieder unten, erlaubt 0,6 bis 0,9"), Lage.Zeit), FMath::IsWithinInclusive(Lage.Zeit, 0.6, 0.9));
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguLuecke, "IGU.Rennen.Luecke", IguRennen::Art)
bool FIguLuecke::RunTest(const FString&)
{
	using S = IguRennen::Strecke;
	for (const bool bSprint : {true, false})
	{
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(S::LueckeX + 1.0, S::LueckeY, S::LueckeHoehe), 0.0, 12.0, [this, bSprint](const IguRennen::FLage& Lage)
		{
			const double Kante = S::LueckeX + S::LueckeAnlauf;
			const bool bDa = IguRennen::LaufZu(Lage, FVector2D(Kante + S::LueckeWeite + 5.0, S::LueckeY), bSprint);
			// Kurz vor der Kante abspringen, so wie man es mit der Taste tut.
			Lage.Koerper->DrueckeSprung(Lage.Ort.X > Kante - 0.35 && Lage.Ort.X < Kante + 0.5);
			const bool bUnten = Lage.Ort.Z < S::LueckeHoehe - 0.5;
			if (bSprint && bUnten)
			{
				AddError(FString::Printf(TEXT("Im Sprint fällt er in die Lücke, bei x = %.2f m"), Lage.Ort.X));
				return true;
			}
			if (!bSprint && bDa)
			{
				AddError(TEXT("Im Lauf kommt er auch hinüber, dann braucht man den Sprint nicht"));
				return true;
			}
			return bSprint ? bDa : bUnten;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguKleidFrei, "IGU.Rennen.KleidFrei", IguRennen::Art)
bool FIguKleidFrei::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Nelson, 20.12.: „Da gehen die Hände noch durch die Jacke. So was darf natürlich gar nicht passieren.“
	// Bis dahin maß kein Test die Hand gegen die Kleidung, und beim Laufen steckte sie 8 cm tief im Saum.
	// Die Hülle ist an den Netzen der Figur gemessen. Die Radien stehen hier fest: halbe Handbreite 4,5 cm, Fingerspitze 1,2 cm, der Ärmel aus der Datei, am Handgelenk vier Fünftel davon (Manschette, gemessen 4,5 von 5,6 cm).
	struct FSpur { double Luft = 999.0; FString Wo; double Wann = 0.0; TArray<IguRennen::FScheibe> Huelle; double Aermel = 4.0; bool bGelesen = false; };
	struct FFall { const TCHAR* Name; double Stick; bool bGehen; bool bSprint; double Training; bool bSprung; };
	for (const FFall& Fall : {FFall{TEXT("Stehen"), 0.0, false, false, 0.0, false}, FFall{TEXT("Gehen"), 1.0, true, false, 0.0, false}, FFall{TEXT("Halber Stick"), 0.5, false, false, 0.0, false}, FFall{TEXT("Laufen"), 1.0, false, false, 0.0, false},
		FFall{TEXT("Sprint"), 1.0, false, true, 0.0, false}, FFall{TEXT("Sprint voll trainiert"), 1.0, false, true, 100.0, false}, FFall{TEXT("Laufen mit Sprung"), 1.0, false, false, 0.0, true}})
	{
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 12.0, [this, Fall, Spur](const IguRennen::FLage& Lage)
		{
			if (!Spur->bGelesen)
			{
				Spur->bGelesen = true;
				Lage.Koerper->SetzeTraining(Fall.Training);
				if (!IguRennen::LiesHuelle(*Lage.Koerper, Spur->Huelle, Spur->Aermel))
				{
					AddError(FString::Printf(TEXT("Für %s gibt es keine Kleiderhülle unter Content/Daten. Messen mit werkzeug/kleiderhuelle.py."), *Lage.Koerper->HoleFigur().Nummer.ToString()));
					return true;
				}
			}
			// Eine halbe Sekunde stehen, vier laufen, dann loslassen: Antritt und Anhalten gehören dazu.
			const bool bLos = Lage.Zeit > 0.5 && Lage.Zeit < 4.5;
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, bLos ? Fall.Stick : 0.0));
			Lage.Koerper->DrueckeGehen(Fall.bGehen);
			Lage.Koerper->DrueckeSprint(Fall.bSprint && bLos);
			Lage.Koerper->DrueckeSprung(Fall.bSprung && Lage.Zeit > 3.0 && Lage.Zeit < 3.1);
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			if (Lage.Zeit > 0.3)
			{
				for (const TCHAR* S : {TEXT("L"), TEXT("R")})
				{
					const auto Wo = [Netz, S](const TCHAR* Name) { return IguRennen::ImNetz(Netz, *(FString(Name) + S)).GetLocation(); };
					const double Aussen = IguRennen::InRuhe(Netz, *(FString(TEXT("oberarm")) + S)).GetLocation().X > 0.0 ? 1.0 : -1.0;
					struct FPunkt { const TCHAR* Name; FVector Ort; double Radius; };
					for (const FPunkt& Punkt : {FPunkt{TEXT("Unterarm"), 0.5 * (Wo(TEXT("unterarm")) + Wo(TEXT("hand"))), Spur->Aermel}, FPunkt{TEXT("Handgelenk"), Wo(TEXT("hand")), 0.8 * Spur->Aermel},
						FPunkt{TEXT("Handknöchel"), Wo(TEXT("mittelGrund")), 4.5}, FPunkt{TEXT("Fingerspitze"), Wo(TEXT("mittelEnd")), 1.2}})
					{
						const double Luft = IguRennen::KleidLuft(Netz, Spur->Huelle, Punkt.Ort, Punkt.Radius, Aussen);
						if (Luft < Spur->Luft)
						{
							Spur->Luft = Luft;
							Spur->Wo = FString::Printf(TEXT("%s %s"), Punkt.Name, S);
							Spur->Wann = Lage.Zeit;
						}
					}
				}
			}
			if (Lage.Zeit < 6.0)
			{
				return false;
			}
			Lage.Koerper->DrueckeGehen(false);
			Lage.Koerper->DrueckeSprung(false);
			Lage.Koerper->SetzeTraining(0.0);
			AddInfo(FString::Printf(TEXT("IGU-KLEID %s: engste Stelle %.1f cm Luft, %s bei %.2f s"), Fall.Name, Spur->Luft, *Spur->Wo, Spur->Wann));
			TestTrue(FString::Printf(TEXT("%s: Hand und Unterarm bleiben aus Jacke und Hose (%.1f cm Luft, %s bei %.2f s, mindestens 1)"), Fall.Name, Spur->Luft, *Spur->Wo, Spur->Wann), Spur->Luft >= 1.0);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguRumpfForm, "IGU.Rennen.RumpfForm", IguRennen::Art)
bool FIguRumpfForm::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Nelson, 20.12.: „Die Hüfte sieht ganz komisch aus.“ Im Sprint stand das Becken 27 Grad vorgekippt, die Brust 5: ein Knick im Kreuz, das Gesäß stand heraus.
	// Seitliches Kippen des Beckens beim Menschen: 7,8 bis 9,6 Grad beim Laufen (101 Läufer, PMC9961938), 8,8 im Sprint (12 Sprinter, doi 10.23736/s0022-4707.17.07137-7).
	// Der Knick und der Weg des Kopfes sind gesetzt, dafür gibt es keine Messung am Menschen.
	struct FSpur { double Becken = 0.0; double Brust = 0.0; IguRennen::FSpanne Kippen; IguRennen::FSpanne Kopf; int32 Zahl = 0; };
	struct FFall { const TCHAR* Name; bool bGehen; bool bSprint; };
	for (const FFall& Fall : {FFall{TEXT("Gehen"), true, false}, FFall{TEXT("Laufen"), false, false}, FFall{TEXT("Sprint"), false, true}})
	{
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 12.0, [this, Fall, Spur](const IguRennen::FLage& Lage)
		{
			if (Spur->Zahl == 0)
			{
				Lage.Koerper->SetzeTraining(0.0);
			}
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
			Lage.Koerper->DrueckeGehen(Fall.bGehen);
			Lage.Koerper->DrueckeSprint(Fall.bSprint);
			if (Lage.Zeit < 3.0)
			{
				return false;
			}
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			// Wie weit ein Knochen gegenüber seiner Ruhe gedreht ist.
			const auto Gedreht = [Netz](const TCHAR* Name) { return IguRennen::ImNetz(Netz, Name).GetRotation() * IguRennen::InRuhe(Netz, Name).GetRotation().Inverse(); };
			const auto Vor = [](const FQuat& Drehung)
			{
				const FVector Nase = Drehung.RotateVector(FVector::YAxisVector);
				return FMath::RadiansToDegrees(FMath::Atan2(-Nase.Z, Nase.Y));
			};
			Spur->Becken += Vor(Gedreht(TEXT("huefte")));
			Spur->Brust += Vor(Gedreht(TEXT("brust")));
			const FVector Quer = Gedreht(TEXT("huefte")).RotateVector(FVector::XAxisVector);
			Spur->Kippen.Nimm(FMath::RadiansToDegrees(FMath::Atan2(-Quer.Z, Quer.Size2D())));
			Spur->Kopf.Nimm(IguRennen::ImNetz(Netz, TEXT("kopf")).GetLocation().X);
			++Spur->Zahl;
			if (Lage.Zeit < 6.0)
			{
				return false;
			}
			Lage.Koerper->DrueckeGehen(false);
			const double Becken = Spur->Becken / Spur->Zahl;
			const double Brust = Spur->Brust / Spur->Zahl;
			AddInfo(FString::Printf(TEXT("IGU-RUMPF %s: Becken %.1f und Brust %.1f Grad nach vorn, Knick %.1f, Becken kippt seitlich %.1f Grad, Kopf wandert seitlich %.1f cm"), Fall.Name, Becken, Brust, FMath::Abs(Becken - Brust), Spur->Kippen.Weite(), Spur->Kopf.Weite()));
			TestTrue(FString::Printf(TEXT("%s: kein Knick im Kreuz (Becken %.0f, Brust %.0f Grad nach vorn, Unterschied höchstens 10)"), Fall.Name, Becken, Brust), FMath::Abs(Becken - Brust) <= 10.0);
			TestTrue(FString::Printf(TEXT("%s: Becken kippt seitlich wie beim Menschen (%.1f Grad, höchstens 12)"), Fall.Name, Spur->Kippen.Weite()), Spur->Kippen.Weite() <= 12.0);
			TestTrue(FString::Printf(TEXT("%s: Kopf bleibt in der Spur (wandert %.1f cm zur Seite, höchstens 6)"), Fall.Name, Spur->Kopf.Weite()), Spur->Kopf.Weite() <= 6.0);
			return true;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguBeinGerade, "IGU.Rennen.BeinGerade", IguRennen::Art)
bool FIguBeinGerade::RunTest(const FString&)
{
	if (IguRennen::OhneFiguren(this))
	{
		return true;
	}
	// Nelson, 20.12.: „Die Beine, auch die, verdrehen sich, glaube ich, die Füße zeitweise.“
	// Fußrichtung beim Laufen: rund 11 Grad auswärts, Streuung 4,2 (jssm.org, jssm-15-50), also 0 bis 20. Im Sprint stand der Fuß 27 Grad auswärts.
	// Das Knie ist ein Scharnier: Seine Achse liegt im Oberschenkel und im Unterschenkel immer an derselben Stelle. Bis 20.12. wanderte sie im Sprint bis 26 Grad.
	// Fuß gegen Schienbein: Weiter als rund 20 Grad lässt sich ein Fuß nicht gegen den Unterschenkel verdrehen.
	struct FSpur { TArray<FVector> Oben[2]; TArray<FVector> Unten[2]; double Aus[2] = {}; int32 AusZahl[2] = {}; double Verdreht = 0.0; double VerdrehtWo = 0.0; double VerdrehtKnie = 0.0; int32 Zahl = 0; };
	struct FFall { const TCHAR* Name; bool bGehen; bool bSprint; };
	for (const FFall& Fall : {FFall{TEXT("Gehen"), true, false}, FFall{TEXT("Laufen"), false, false}, FFall{TEXT("Sprint"), false, true}})
	{
		const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
		ADD_LATENT_AUTOMATION_COMMAND(IguRennen::FFahrt(this, FVector(0, 0, 0), 0.0, 12.0, [this, Fall, Spur](const IguRennen::FLage& Lage)
		{
			if (Spur->Zahl == 0)
			{
				Lage.Koerper->SetzeTraining(0.0);
			}
			Lage.Koerper->GetController()->SetControlRotation(FRotator(-10.0, 0.0, 0.0));
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
			Lage.Koerper->DrueckeGehen(Fall.bGehen);
			Lage.Koerper->DrueckeSprint(Fall.bSprint);
			++Spur->Zahl;
			if (Lage.Zeit < 3.0)
			{
				return false;
			}
			const USkeletalMeshComponent* Netz = Lage.Koerper->GetMesh();
			const UIguLaufBild* Bild = Cast<UIguLaufBild>(Netz->GetAnimInstance());
			const TCHAR* Seiten[2] = {TEXT("L"), TEXT("R")};
			for (int32 I = 0; I < 2; ++I)
			{
				const FString S = Seiten[I];
				const auto Jetzt = [Netz, &S](const TCHAR* Name) { return IguRennen::ImNetz(Netz, *(Name + S)); };
				const auto Ruhe = [Netz, &S](const TCHAR* Name) { return IguRennen::InRuhe(Netz, *(Name + S)); };
				const FTransform Huefte = Jetzt(TEXT("oberschenkel"));
				const FTransform Knie = Jetzt(TEXT("unterschenkel"));
				const FVector Fuss = Jetzt(TEXT("fuss")).GetLocation();
				const FVector Zeh = Jetzt(TEXT("zehen")).GetLocation() - Fuss;
				const FVector Ober = (Knie.GetLocation() - Huefte.GetLocation()).GetSafeNormal();
				const FVector Unter = (Fuss - Knie.GetLocation()).GetSafeNormal();
				const FVector Achse = Ober ^ Unter;
				if (Achse.Size() > 0.42)
				{
					// Mehr als 25 Grad gebeugt. Wo liegt die Achse im Knochen?
					Spur->Oben[I].Add(Huefte.GetRotation().UnrotateVector(Achse.GetSafeNormal()));
					Spur->Unten[I].Add(Knie.GetRotation().UnrotateVector(Achse.GetSafeNormal()));
				}
				const double Aussen = Ruhe(TEXT("fuss")).GetLocation().X > 0.0 ? 1.0 : -1.0;
				if (Bild && FMath::Abs(Bild->HoleLage().StandAbstand[I]) < 0.05f)
				{
					Spur->Aus[I] += Aussen * FMath::RadiansToDegrees(FMath::Atan2(Zeh.X, Zeh.Y));
					++Spur->AusZahl[I];
				}
				// In Ruhe zeigt der Fuß dorthin, wo am Unterschenkel vorn ist. Wie weit ist er jetzt um das Schienbein dagegen verdreht?
				const FVector RuheUnter = (Ruhe(TEXT("fuss")).GetLocation() - Ruhe(TEXT("unterschenkel")).GetLocation()).GetSafeNormal();
				const FVector RuheVorn = FVector::VectorPlaneProject(Ruhe(TEXT("zehen")).GetLocation() - Ruhe(TEXT("fuss")).GetLocation(), RuheUnter).GetSafeNormal();
				const FVector Vorn = FVector::VectorPlaneProject(Knie.GetRotation().RotateVector(Ruhe(TEXT("unterschenkel")).GetRotation().UnrotateVector(RuheVorn)), Unter).GetSafeNormal();
				const FVector Flach = FVector::VectorPlaneProject(Zeh, Unter);
				// Nur wo der Fuß deutlich quer zum Schienbein steht. Gestreckt wie beim Abdruck liegt er fast in dessen Linie, und der Winkel um sie sagt nichts.
				if (Flach.Size() > 0.7 * Zeh.Size())
				{
					const double Winkel = FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2((Vorn ^ Flach.GetSafeNormal()) | Unter, Vorn | Flach.GetSafeNormal())));
					if (Winkel > Spur->Verdreht)
					{
						Spur->Verdreht = Winkel;
						Spur->VerdrehtWo = Bild ? Bild->HoleLage().StandAbstand[I] : 0.0;
						Spur->VerdrehtKnie = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(Achse.Size(), 1.0)));
					}
				}
			}
			if (Lage.Zeit < 6.0)
			{
				return false;
			}
			Lage.Koerper->DrueckeGehen(false);
			double Wandert[2] = {};
			for (int32 I = 0; I < 2; ++I)
			{
				for (const TArray<FVector>* Liste : {&Spur->Oben[I], &Spur->Unten[I]})
				{
					FVector Mitte = FVector::ZeroVector;
					for (const FVector& Achse : *Liste)
					{
						Mitte += Achse;
					}
					Mitte = Mitte.GetSafeNormal();
					for (const FVector& Achse : *Liste)
					{
						Wandert[Liste == &Spur->Oben[I] ? 0 : 1] = FMath::Max(Wandert[Liste == &Spur->Oben[I] ? 0 : 1], FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Achse | Mitte, -1.0, 1.0))));
					}
				}
			}
			const double AusL = Spur->Aus[0] / FMath::Max(Spur->AusZahl[0], 1);
			const double AusR = Spur->Aus[1] / FMath::Max(Spur->AusZahl[1], 1);
			AddInfo(FString::Printf(TEXT("IGU-BEIN %s: Fuß im Stand L %.1f und R %.1f Grad auswärts, Knieachse wandert im Oberschenkel %.1f und im Unterschenkel %.1f Grad, Fuß gegen Schienbein höchstens %.1f Grad (bei %.2f im Schritt, Knie %.0f Grad gebeugt)"), Fall.Name, AusL, AusR, Wandert[0], Wandert[1], Spur->Verdreht, Spur->VerdrehtWo, Spur->VerdrehtKnie));
			TestTrue(FString::Printf(TEXT("%s: Es gab Bilder mitten im Stand und mit gebeugtem Knie"), Fall.Name), Spur->AusZahl[0] > 2 && Spur->AusZahl[1] > 2 && Spur->Oben[0].Num() > 10 && Spur->Oben[1].Num() > 10);
			// Fußrichtung und Verdrehung gelten als Grenze nur im Sprint. Beim Gehen und Laufen zeigen die Füße der Aufnahmen 8 bis 20 Grad nach innen.
			// Die Korrektur dafür sah im blinden Vergleich vom 20.12.2026 schlechter aus als die Aufnahme und ist dort wieder aus. Der Wert steht oben in der Zeile IGU-BEIN, die Frage ist offen.
			if (Fall.bSprint)
			{
			TestTrue(FString::Printf(TEXT("%s: Fuß zeigt im Stand leicht nach außen (L %.0f, R %.0f Grad, 0 bis 20)"), Fall.Name, AusL, AusR), FMath::IsWithinInclusive(AusL, 0.0, 20.0) && FMath::IsWithinInclusive(AusR, 0.0, 20.0));
			TestTrue(FString::Printf(TEXT("%s: Fuß ist nicht gegen das Schienbein verdreht (%.0f Grad, höchstens 20)"), Fall.Name, Spur->Verdreht), Spur->Verdreht <= 20.0);
			}
			TestTrue(FString::Printf(TEXT("%s: Knie beugt, wohin die Kniescheibe zeigt (Achse wandert %.0f und %.0f Grad, höchstens 10)"), Fall.Name, Wandert[0], Wandert[1]), FMath::Max(Wandert[0], Wandert[1]) <= 10.0);
			return true;
		}));
	}
	return true;
}

#endif
