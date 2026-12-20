// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "IguKoerper.h"
#include "IguStromkreis.h"
#include "IguWaschraum.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace IguLicht
{
	constexpr EAutomationTestFlags Art = EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;

	struct FLage
	{
		UWorld* Welt = nullptr;
		AIguKoerper* Koerper = nullptr;
		AIguWaschraum* Raum = nullptr;
		double Zeit = 0.0;
	};

	/** Stellt Raum und Körper auf Anfang und ruft dann jedes Bild den Schritt auf, bis er fertig ist. */
	class FSpiel : public IAutomationLatentCommand
	{
	public:
		FSpiel(FAutomationTestBase* InTest, const FVector& InStart, double InFrist, TFunction<bool(const FLage&)> InSchritt)
			: Test(InTest), Start(InStart), Frist(InFrist), Schritt(MoveTemp(InSchritt)), Uhr(FPlatformTime::Seconds())
		{
		}

		virtual bool Update() override
		{
			UWorld* Welt = AutomationCommon::GetAnyGameWorld();
			APlayerController* Spieler = Welt && Welt->HasBegunPlay() ? Welt->GetFirstPlayerController() : nullptr;
			FLage Lage;
			Lage.Welt = Welt;
			Lage.Koerper = Spieler ? Cast<AIguKoerper>(Spieler->GetPawn()) : nullptr;
			if (Lage.Koerper)
			{
				const TActorIterator<AIguWaschraum> Es(Welt);
				Lage.Raum = Es ? *Es : nullptr;
			}
			if (!Lage.Raum)
			{
				if (FPlatformTime::Seconds() - Uhr > 60.0)
				{
					Test->AddError(TEXT("Der Waschraum oder der Körper fehlt."));
					return true;
				}
				return false;
			}
			if (Beginn < 0.0)
			{
				Beginn = Welt->GetTimeSeconds();
				Lage.Raum->StelleZurueck();
				Lage.Koerper->SetzeAn(Start * 100.0, 0.0);
			}
			Lage.Zeit = Welt->GetTimeSeconds() - Beginn - 0.5;
			if (Lage.Zeit < 0.0)
			{
				return false;
			}
			const bool bZuSpaet = Lage.Zeit > Frist;
			if (bZuSpaet)
			{
				Test->AddError(FString::Printf(TEXT("Nach %.0f s nicht fertig."), Frist));
			}
			if (!bZuSpaet && !Schritt(Lage))
			{
				return false;
			}
			// Nichts darf in den nächsten Test hineinreichen.
			if (Lage.Raum->IstNah())
			{
				Lage.Raum->Benutze(*Lage.Koerper);
			}
			Lage.Raum->StelleZurueck();
			Lage.Koerper->SetzeAn(FVector::ZeroVector, 0.0);
			return true;
		}

	private:
		FAutomationTestBase* Test;
		FVector Start;
		double Frist;
		TFunction<bool(const FLage&)> Schritt;
		double Uhr;
		double Beginn = -1.0;
	};

	/** Vor dem Kasten, nah genug zum Benutzen. Füße am Boden, in Metern. */
	FVector VorDemKasten() { return AIguWaschraum::Mitte + FVector(0.2, 0.3, 0.0); }
	/** Im Raum, aber zu weit weg vom Kasten. */
	FVector Hinten() { return AIguWaschraum::Mitte + FVector(-0.9, -0.6, 0.0); }

	/** Greift ein Ende und lässt es zwei Zentimeter neben der Klemme los, wie ein Mensch, der nicht genau trifft. */
	bool StecktUm(AIguWaschraum& Raum, int32 Draht, int32 Ende, EIguKlemme Klemme)
	{
		const bool bGegriffen = Raum.Greife(Raum.EndeOrt(Draht, Ende));
		Raum.Fuehre(AIguWaschraum::KlemmenOrt(Klemme) + FVector2D(1.4, -1.4));
		Raum.LasseLos();
		return bGegriffen && Raum.HoleKreis().Draehte[Draht].Ende[Ende] == Klemme;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguLichtRechnung, "IGU.Licht.Rechnung", IguLicht::Art)
bool FIguLichtRechnung::RunTest(const FString&)
{
	// Von Hand: 4,5 V mal 4,5 V durch 0,9 W sind 22,5 Ohm. 4,5 V durch 22,5 Ohm sind 0,2 A.
	FIguStromkreis Kreis;
	Kreis.Draehte.SetNum(2);
	Kreis.Stecke(0, 0, EIguKlemme::Plus);
	Kreis.Stecke(0, 1, EIguKlemme::LampeA);
	Kreis.Rechne(1.0);
	TestFalse(TEXT("Ein Draht allein reicht nicht"), Kreis.IstGeschlossen());
	TestEqual(TEXT("und es fließt nichts"), Kreis.Strom, 0.0);
	Kreis.Stecke(1, 0, EIguKlemme::LampeB);
	Kreis.Stecke(1, 1, EIguKlemme::Minus);
	Kreis.Rechne(0.0);
	TestTrue(TEXT("Der kalte Faden zieht zuerst viel mehr Strom"), Kreis.Strom > 1.0);
	for (int32 I = 0; I < 60; ++I)
	{
		Kreis.Rechne(1.0 / 60.0);
	}
	TestEqual(TEXT("Nach einer Sekunde fließen 0,2 A"), Kreis.Strom, 0.2, 0.002);
	TestEqual(TEXT("Warm hat das Lämpchen 22,5 Ohm"), Kreis.WiderstandWarm(), 22.5, 0.01);

	FIguStromkreis Voll;
	Voll.Draehte.SetNum(2);
	Voll.Stecke(0, 0, EIguKlemme::Plus);
	Voll.Stecke(0, 1, EIguKlemme::Plus);
	TestFalse(TEXT("Ein drittes Ende passt nicht an die Klemme"), Voll.Stecke(1, 0, EIguKlemme::Plus));

	// Alle Arten, zwei Drähte zu stecken. Verglichen wird mit einer zweiten, ganz anderen Rechnung: Schritt für Schritt von Plus aus weitergehen.
	int32 Hell = 0;
	int32 Kurz = 0;
	int32 Falsch = 0;
	for (int32 Nummer = 0; Nummer < 625; ++Nummer)
	{
		FIguStromkreis Probe;
		Probe.Draehte.SetNum(2);
		const int32 Stelle[4] = {Nummer % 5, Nummer / 5 % 5, Nummer / 25 % 5, Nummer / 125};
		bool bGeht = true;
		for (int32 I = 0; I < 4; ++I)
		{
			bGeht &= Probe.Stecke(I / 2, I % 2, static_cast<EIguKlemme>(Stelle[I]));
		}
		if (!bGeht)
		{
			continue;
		}
		const auto Erreicht = [&Stelle](int32 Von, int32 Nach)
		{
			bool bDa[5] = {};
			bDa[Von] = true;
			for (int32 Runde = 0; Runde < 4; ++Runde)
			{
				for (int32 D = 0; D < 2; ++D)
				{
					const int32 A = Stelle[D * 2];
					const int32 B = Stelle[D * 2 + 1];
					if (A < 4 && B < 4 && (bDa[A] || bDa[B]))
					{
						bDa[A] = bDa[B] = true;
					}
				}
			}
			return bDa[Nach];
		};
		const bool bKurz = Erreicht(0, 1);
		const bool bHell = !bKurz && ((Erreicht(0, 2) && Erreicht(1, 3)) || (Erreicht(0, 3) && Erreicht(1, 2)));
		Probe.Rechne(0.0);
		Probe.Rechne(1.0);
		Falsch += Probe.bKurzschluss != bKurz || Probe.IstGeschlossen() != bHell || !FMath::IsNearlyEqual(Probe.Strom, bHell ? 0.2 : 0.0, 0.002);
		Hell += bHell;
		Kurz += bKurz;
	}
	AddInfo(FString::Printf(TEXT("IGU-LICHT Rechnung: %d Schaltungen leuchten, %d sind Kurzschlüsse, %d falsch gerechnet"), Hell, Kurz, Falsch));
	TestEqual(TEXT("Falsch gerechnete Schaltungen"), Falsch, 0);
	TestTrue(TEXT("Unter den Schaltungen sind helle und Kurzschlüsse"), Hell > 0 && Kurz > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguLichtWaschraum, "IGU.Licht.Waschraum", IguLicht::Art)
bool FIguLichtWaschraum::RunTest(const FString&)
{
	// Zu Fuß durch die Tür an den Kasten, Draht stecken, messen, wieder hinaus und in den Spiegel schauen.
	struct FSpur { int32 Schritt = 0; double Seit = 0.0; FVector Ort = FVector::ZeroVector; };
	const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
	ADD_LATENT_AUTOMATION_COMMAND(IguLicht::FSpiel(this, AIguWaschraum::Ankunft(), 20.0, [this, Spur](const IguLicht::FLage& Lage)
	{
		AController* Spieler = Lage.Koerper->GetController();
		const double Dauer = Lage.Zeit - Spur->Seit;
		const auto Weiter = [&]() { ++Spur->Schritt; Spur->Seit = Lage.Zeit; return false; };
		switch (Spur->Schritt)
		{
		case 0:
		{
			const FVector Weg = IguLicht::VorDemKasten() - Lage.Koerper->GetActorLocation() / 100.0;
			if (Weg.Size2D() > 0.4)
			{
				Spieler->SetControlRotation(FRotator(-5.0, FMath::RadiansToDegrees(FMath::Atan2(Weg.Y, Weg.X)), 0.0));
				Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
				Lage.Koerper->DrueckeGehen(true);
				return false;
			}
			TestTrue(TEXT("Er ist durch die Tür im Raum"), Lage.Raum->IstImRaum(*Lage.Koerper));
			TestTrue(TEXT("Am Kasten steht „Benutzen“"), Lage.Raum->ZeigeBenutzen());
			Lage.Raum->Benutze(*Lage.Koerper);
			TestTrue(TEXT("Die Nahansicht ist auf"), Lage.Raum->IstNah());
			TestFalse(TEXT("Beim ersten Mal sagt jemand etwas dazu"), Lage.Raum->Untertitel().IsEmpty());
			return Weiter();
		}
		case 1:
			if (Dauer < 1.0)
			{
				return false;
			}
			TestEqual(TEXT("Mit einem Draht fließt nichts"), Lage.Raum->HoleKreis().Strom, 0.0);
			TestTrue(TEXT("Das erste Ende rastet an der Lampe ein"), IguLicht::StecktUm(*Lage.Raum, 1, 1, EIguKlemme::LampeB));
			TestFalse(TEXT("Es bleibt dunkel"), Lage.Raum->HoleKreis().IstGeschlossen());
			TestTrue(TEXT("Das zweite Ende rastet an Minus ein"), IguLicht::StecktUm(*Lage.Raum, 1, 0, EIguKlemme::Minus));
			return Weiter();
		case 2:
			if (Dauer < 1.0)
			{
				return false;
			}
			AddInfo(FString::Printf(TEXT("IGU-LICHT Waschraum: %.4f A, Faden %.4f"), Lage.Raum->HoleKreis().Strom, Lage.Raum->HoleKreis().Faden));
			TestEqual(TEXT("Eine Sekunde nach dem Stecken fließen 0,2 A"), Lage.Raum->HoleKreis().Strom, 0.2, 0.002);
			Lage.Raum->Benutze(*Lage.Koerper);
			TestFalse(TEXT("Die Nahansicht ist wieder zu"), Lage.Raum->IstNah());
			TestEqual(TEXT("Er schaut zum Spiegel"), FRotator::NormalizeAxis(Spieler->GetControlRotation().Yaw), -90.0, 1.0);
			Spur->Ort = Lage.Koerper->GetActorLocation();
			return Weiter();
		case 3:
			if (Dauer < 1.0)
			{
				// Er kann wieder laufen.
				Lage.Koerper->DrueckeLaufen(FVector2D(1.0, 0.0));
				Lage.Koerper->DrueckeGehen(true);
				return false;
			}
			TestTrue(FString::Printf(TEXT("Danach läuft er wieder (%.0f cm in einer Sekunde, mindestens 50)"), FVector::Dist2D(Lage.Koerper->GetActorLocation(), Spur->Ort)), FVector::Dist2D(Lage.Koerper->GetActorLocation(), Spur->Ort) >= 50.0);
			TestTrue(TEXT("und das Licht bleibt an"), Lage.Raum->HoleKreis().IstGeschlossen());
			return true;
		default:
			return true;
		}
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguLichtKurzschluss, "IGU.Licht.Kurzschluss", IguLicht::Art)
bool FIguLichtKurzschluss::RunTest(const FString&)
{
	struct FSpur { int32 Schritt = 0; double Seit = 0.0; double KurzSeit = -1.0; double Laengster = 0.0; int32 Zahl = 0; int32 Kurz = 0; double Wild = 0.0; FRandomStream Zufall{2037}; };
	const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
	ADD_LATENT_AUTOMATION_COMMAND(IguLicht::FSpiel(this, IguLicht::VorDemKasten(), 100.0, [this, Spur](const IguLicht::FLage& Lage)
	{
		AIguWaschraum& Raum = *Lage.Raum;
		if (Spur->Schritt == 0)
		{
			Raum.Benutze(*Lage.Koerper);
			TestTrue(TEXT("Das eine Ende an Plus"), IguLicht::StecktUm(Raum, 1, 0, EIguKlemme::Plus));
			TestTrue(TEXT("das andere an Minus"), IguLicht::StecktUm(Raum, 1, 1, EIguKlemme::Minus));
			TestTrue(TEXT("Das ist ein Kurzschluss"), Raum.HoleKreis().bKurzschluss);
			TestEqual(TEXT("Die Lampe bekommt nichts"), Raum.HoleKreis().Strom, 0.0);
			Spur->Schritt = 1;
			Spur->Seit = Lage.Zeit;
			return false;
		}
		if (Spur->Schritt == 1)
		{
			const double Dauer = Lage.Zeit - Spur->Seit;
			if (Dauer < 0.7)
			{
				return false;
			}
			if (Dauer < 0.8)
			{
				TestTrue(TEXT("Vor Ablauf einer Sekunde hängt der Draht noch"), Raum.HoleKreis().bKurzschluss);
			}
			if (Dauer < 1.4)
			{
				return false;
			}
			TestFalse(TEXT("Danach ist der Kurzschluss weg"), Raum.HoleKreis().bKurzschluss);
			TestTrue(TEXT("Das zuletzt gesteckte Ende ist ab"), Raum.HoleKreis().Draehte[1].Ende[1] == EIguKlemme::Lose);
			TestTrue(TEXT("Das andere steckt noch"), Raum.HoleKreis().Draehte[1].Ende[0] == EIguKlemme::Plus);
			TestFalse(TEXT("Jemand sagt dazu etwas"), Raum.Untertitel().IsEmpty());
			Spur->Schritt = 2;
			Spur->Wild = Lage.Zeit;
			return false;
		}
		if (Raum.HoleKreis().bKurzschluss)
		{
			// Hände weg: Der Draht muss von selbst abspringen. Griffe der Test weiter zu, zöge er ihn selbst ab und merkte nichts.
			Spur->Kurz += Spur->KurzSeit < 0.0;
			Spur->KurzSeit = Spur->KurzSeit < 0.0 ? Lage.Zeit : Spur->KurzSeit;
			Spur->Laengster = FMath::Max(Spur->Laengster, Lage.Zeit - Spur->KurzSeit);
			if (Spur->Laengster <= 1.2)
			{
				return false;
			}
			AddError(FString::Printf(TEXT("Nach %d Griffen hält ein Kurzschluss länger als 1,2 s."), Spur->Zahl));
			return true;
		}
		Spur->KurzSeit = -1.0;
		// Und jetzt wild durcheinander: greifen, irgendwo loslassen, oft genau auf einer Klemme. Nichts darf abstürzen oder hängen bleiben.
		if (Spur->Zahl % 3 == 0)
		{
			Raum.Greife(Raum.EndeOrt(Spur->Zufall.RandRange(0, 1), Spur->Zufall.RandRange(0, 1)));
		}
		else if (Spur->Zahl % 3 == 1)
		{
			const FVector2D Irgendwo(Spur->Zufall.FRandRange(-40.f, 40.f), Spur->Zufall.FRandRange(-30.f, 30.f));
			Raum.Fuehre(Spur->Zufall.FRand() < 0.7f ? AIguWaschraum::KlemmenOrt(static_cast<EIguKlemme>(Spur->Zufall.RandRange(0, 3))) : Irgendwo);
		}
		else
		{
			Raum.LasseLos();
		}
		++Spur->Zahl;
		const FIguStromkreis& Kreis = Raum.HoleKreis();
		bool bGesund = FMath::IsFinite(Kreis.Strom) && FMath::IsFinite(Kreis.Faden) && Kreis.Strom >= 0.0 && Kreis.Strom < 2.5;
		for (int32 I = 0; I < IguKlemmenZahl; ++I)
		{
			bGesund &= Kreis.Belegt(static_cast<EIguKlemme>(I)) <= 2;
		}
		for (int32 D = 0; D < 2; ++D)
		{
			bGesund &= FVector2D::Distance(Raum.EndeOrt(D, 0), Raum.EndeOrt(D, 1)) <= 30.0;
		}
		if (!bGesund)
		{
			AddError(FString::Printf(TEXT("Nach %d Griffen stimmt der Zustand nicht: %.3f A, Faden %.3f"), Spur->Zahl, Kreis.Strom, Kreis.Faden));
			return true;
		}
		// Nach Spielzeit aufhören, nicht nach Griffen. Sonst hängt die Dauer an der Bildrate.
		if (Lage.Zeit - Spur->Wild < 80.0)
		{
			return false;
		}
		AddInfo(FString::Printf(TEXT("IGU-LICHT Kurzschluss: %d Griffe, %d Kurzschlüsse, der längste %.2f s"), Spur->Zahl, Spur->Kurz, Spur->Laengster));
		TestTrue(TEXT("Dabei gab es auch Kurzschlüsse"), Spur->Kurz > 10);
		TestTrue(FString::Printf(TEXT("Jeder hielt eine Sekunde, nicht weniger (%.2f)"), Spur->Laengster), Spur->Laengster >= 0.9);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguLichtHilfen, "IGU.Licht.Hilfen", IguLicht::Art)
bool FIguLichtHilfen::RunTest(const FString&)
{
	// Nichts tun und warten. Zuerst im Raum, weit weg vom Kasten.
	const TSharedRef<int32> Stufe = MakeShared<int32>(0);
	ADD_LATENT_AUTOMATION_COMMAND(IguLicht::FSpiel(this, IguLicht::Hinten(), 75.0, [this, Stufe](const IguLicht::FLage& Lage)
	{
		static const double Wann[] = {19.0, 21.0, 41.0, 59.0, 67.0};
		static const int32 Soll[] = {0, 1, 2, 2, 3};
		if (Lage.Zeit < Wann[*Stufe])
		{
			return false;
		}
		TestEqual(FString::Printf(TEXT("Im Raum, nach %.0f s: Hilfe"), Wann[*Stufe]), Lage.Raum->HoleHilfe(), Soll[*Stufe]);
		if (*Stufe == 1)
		{
			TestFalse(TEXT("Nach 21 s steht „Benutzen“ noch nicht im ganzen Raum"), Lage.Raum->ZeigeBenutzen());
		}
		if (*Stufe == 2)
		{
			TestTrue(TEXT("Nach 41 s schon"), Lage.Raum->ZeigeBenutzen());
		}
		if (++*Stufe < 5)
		{
			return false;
		}
		const FVector Hin = (Lage.Raum->KastenOrt() - Lage.Koerper->GetActorLocation()).GetSafeNormal2D();
		const double Ab = FMath::RadiansToDegrees(FMath::Acos(Hin | FRotator(0.0, Lage.Koerper->GetController()->GetControlRotation().Yaw, 0.0).Vector()));
		TestTrue(FString::Printf(TEXT("Der Blick ist zum Kasten gezogen (noch %.0f Grad daneben, höchstens 15)"), Ab), Ab <= 15.0);
		return true;
	}));

	// Dann am Kasten. Hier beginnt die Zeit bei jedem Stecken neu.
	struct FSpur { int32 Schritt = 0; double Seit = 0.0; };
	const TSharedRef<FSpur> Spur = MakeShared<FSpur>();
	ADD_LATENT_AUTOMATION_COMMAND(IguLicht::FSpiel(this, IguLicht::VorDemKasten(), 130.0, [this, Spur](const IguLicht::FLage& Lage)
	{
		AIguWaschraum& Raum = *Lage.Raum;
		const double Dauer = Lage.Zeit - Spur->Seit;
		const auto Weiter = [&](bool bNeu) { ++Spur->Schritt; Spur->Seit = bNeu ? Lage.Zeit : Spur->Seit; return false; };
		switch (Spur->Schritt)
		{
		case 0:
			Raum.Benutze(*Lage.Koerper);
			return Weiter(true);
		case 1:
			if (Dauer < 21.0)
			{
				return false;
			}
			TestEqual(TEXT("Am Kasten, nach 21 s: Hilfe"), Raum.HoleHilfe(), 1);
			TestFalse(TEXT("mit einem Satz dazu"), Raum.Untertitel().IsEmpty());
			// Falsch gesteckt ist auch gesteckt.
			TestTrue(TEXT("Ein Ende an Minus"), IguLicht::StecktUm(Raum, 1, 0, EIguKlemme::Minus));
			return Weiter(true);
		case 2:
			if (Dauer < 15.0)
			{
				return false;
			}
			TestEqual(TEXT("15 s nach dem Stecken: wieder keine Hilfe"), Raum.HoleHilfe(), 0);
			return Weiter(false);
		case 3:
			if (Dauer < 41.0)
			{
				return false;
			}
			TestEqual(TEXT("41 s nach dem Stecken: Hilfe"), Raum.HoleHilfe(), 2);
			return Weiter(false);
		case 4:
		{
			if (Dauer < 61.0)
			{
				return false;
			}
			TestEqual(TEXT("61 s nach dem Stecken: Hilfe"), Raum.HoleHilfe(), 3);
			const double Weit = FVector2D::Distance(Raum.EndeOrt(1, 1), AIguWaschraum::KlemmenOrt(EIguKlemme::LampeB));
			TestTrue(FString::Printf(TEXT("Das lose Ende hängt neben der richtigen Klemme (%.1f cm, 3 bis 6)"), Weit), Weit > 3.0 && Weit < 6.0);
			TestFalse(TEXT("Den letzten Griff macht man selbst"), Raum.HoleKreis().IstGeschlossen());
			TestTrue(TEXT("Der letzte Griff"), IguLicht::StecktUm(Raum, 1, 1, EIguKlemme::LampeB));
			TestTrue(TEXT("macht Licht"), Raum.HoleKreis().IstGeschlossen());
			return Weiter(true);
		}
		default:
			if (Dauer < 0.2)
			{
				return false;
			}
			TestEqual(TEXT("Wenn es hell ist, hilft niemand mehr"), Raum.HoleHilfe(), 0);
			return true;
		}
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguLichtTasten, "IGU.Licht.Tasten", IguLicht::Art)
bool FIguLichtTasten::RunTest(const FString&)
{
	// Hier drückt der Test die echten Tasten: L bringt einen hin, E geht heran, R bringt einen zurück.
	const TSharedRef<int32> Schritt = MakeShared<int32>(0);
	ADD_LATENT_AUTOMATION_COMMAND(IguLicht::FSpiel(this, FVector::ZeroVector, 10.0, [this, Schritt](const IguLicht::FLage& Lage)
	{
		const auto Tippe = [&Lage](const FKey& Taste)
		{
			APlayerController* Spieler = Lage.Welt->GetFirstPlayerController();
			FViewport* Sicht = Lage.Welt->GetGameViewport() ? Lage.Welt->GetGameViewport()->Viewport : nullptr;
			const FInputDeviceId Geraet = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
			Spieler->InputKey(FInputKeyEventArgs(Sicht, Geraet, Taste, IE_Pressed, FPlatformTime::Cycles64()));
			Spieler->InputKey(FInputKeyEventArgs(Sicht, Geraet, Taste, IE_Released, FPlatformTime::Cycles64()));
		};
		const auto Nahe = [&Lage](const FVector& Ort) { return FVector::Dist2D(Lage.Koerper->GetActorLocation() / 100.0, Ort) < 0.3; };
		if (*Schritt == 12)
		{
			Lage.Koerper->DrueckeLaufen(FVector2D(0.0, 1.0));
		}
		// Jeder Schritt bekommt eine halbe Sekunde.
		if (Lage.Zeit < 0.5 * *Schritt)
		{
			return false;
		}
		switch ((*Schritt)++)
		{
		case 0:
			Tippe(EKeys::E);
			return false;
		case 1:
			TestFalse(TEXT("Auf der Strecke tut E nichts"), Lage.Raum->IstNah());
			Tippe(EKeys::L);
			return false;
		case 2:
			TestTrue(TEXT("L bringt einen in den Flur"), Nahe(AIguWaschraum::Ankunft()));
			TestFalse(TEXT("Im Flur ist man noch nicht im Raum"), Lage.Raum->IstImRaum(*Lage.Koerper));
			Lage.Koerper->SetzeAn(IguLicht::VorDemKasten() * 100.0, 90.0);
			return false;
		case 3:
			Tippe(EKeys::E);
			return false;
		case 4:
			TestTrue(TEXT("E geht an den Kasten heran"), Lage.Raum->IstNah());
			Tippe(EKeys::E);
			return false;
		case 5:
			TestFalse(TEXT("E geht wieder weg"), Lage.Raum->IstNah());
			Tippe(EKeys::E);
			return false;
		case 6:
			TestTrue(TEXT("und wieder heran"), Lage.Raum->IstNah());
			Tippe(EKeys::R);
			return false;
		case 7:
			TestFalse(TEXT("R verlässt auch die Nahansicht"), Lage.Raum->IstNah());
			TestTrue(TEXT("und bringt einen zum Start"), Nahe(FVector::ZeroVector));
			Lage.Koerper->SetzeAn(IguLicht::VorDemKasten() * 100.0, 90.0);
			return false;
		case 8:
			Tippe(EKeys::E);
			return false;
		case 9:
			TestTrue(TEXT("Wieder am Kasten"), Lage.Raum->IstNah());
			// Escape tritt nur zurück. Beendete es hier das Spiel, fehlte der ganze Bericht.
			Tippe(EKeys::Escape);
			return false;
		case 10:
			TestFalse(TEXT("Escape verlässt die Nahansicht"), Lage.Raum->IstNah());
			Tippe(EKeys::E);
			return false;
		case 11:
			TestTrue(TEXT("E geht noch einmal heran"), Lage.Raum->IstNah());
			Tippe(EKeys::R);
			return false;
		case 12:
			return false;
		default:
		{
			const APlayerController* Spieler = Lage.Welt->GetFirstPlayerController();
			TestTrue(TEXT("Nach R steht er auf dem Boden"), FMath::Abs(Lage.Koerper->FussHoehe()) < 4.0);
			TestFalse(TEXT("ist er zu sehen"), Lage.Koerper->IsHidden());
			TestFalse(TEXT("ist der Mauszeiger weg"), Spieler->bShowMouseCursor);
			TestTrue(TEXT("schaut die Kamera wieder ihm zu"), Spieler->GetViewTarget() == Lage.Koerper);
			TestEqual(TEXT("zeigt der Blick die Strecke entlang"), FRotator::NormalizeAxis(Spieler->GetControlRotation().Yaw), 0.0, 1.0);
			TestTrue(TEXT("und er kann losrennen"), Lage.Koerper->GetActorLocation().X > 40.0);
			return true;
		}
		}
	}));
	return true;
}

#endif
