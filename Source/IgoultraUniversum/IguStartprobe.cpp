// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguStartprobe.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "IgoultraUniversum.h"
#include "Components/SkeletalMeshComponent.h"
#include "IguKoerper.h"
#include "IguLaufBild.h"
#include "IguPlatz.h"
#include "IguTeststrecke.h"
#include "IguWaschraum.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreMisc.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UnrealClient.h"

namespace
{
	using S = AIguTeststrecke;

	enum class EGang : uint8 { Gehen, Laufen, Sprint };

	/** Ein Stück der Runde: Ziel in Metern und Gangart. */
	struct FStueck
	{
		double X;
		double Y;
		EGang Gang;
		bool bSprung = false;
	};

	TArray<FStueck> BaueRunde()
	{
		// Nur gehen: geradeaus, wenden, zurück und stehen bleiben.
		if (FParse::Param(FCommandLine::Get(), TEXT("IguNurGehen")))
		{
			return {{14.0, 0.0, EGang::Gehen}, {14.0, 3.0, EGang::Gehen}, {3.0, 3.0, EGang::Gehen}};
		}
		// Erst gehen, laufen, sprinten auf der Geraden, damit man alle drei Gangarten sieht.
		TArray<FStueck> Runde = {{4.0, 0.0, EGang::Gehen}, {16.0, 0.0, EGang::Laufen}, {52.0, 0.0, EGang::Sprint}, {60.0, 7.0, EGang::Sprint}};
		for (int32 Nr = S::SlalomStangen - 1; Nr >= 0; --Nr)
		{
			Runde.Add({S::SlalomX + Nr * S::SlalomAbstand, S::SlalomY + (Nr % 2 ? -1.2 : 1.2), EGang::Sprint});
		}
		// Rampe hoch, Treppe runter.
		const double TreppeEnde = S::RampeX + S::RampeLaenge() + S::PodestLaenge + S::TreppeStufen * S::StufeTiefe;
		Runde.Append({{3.0, 6.0, EGang::Laufen}, {3.0, -8.0, EGang::Laufen}, {S::RampeX - 4.0, S::RampeY, EGang::Laufen}, {TreppeEnde + 3.0, S::RampeY, EGang::Laufen}});
		// Und andersherum: Treppe hoch, Rampe runter, dann außen herum zurück.
		Runde.Append({{TreppeEnde + 5.0, S::RampeY - 1.0, EGang::Laufen}, {TreppeEnde + 2.0, S::RampeY, EGang::Laufen}, {S::RampeX - 3.0, S::RampeY, EGang::Laufen}, {S::RampeX - 2.0, -18.0, EGang::Laufen}});
		// Zurück zum Anlauf und im Sprint über die Lücke.
		const double Kante = S::LueckeX + S::LueckeAnlauf;
		Runde.Append({{1.0, S::LueckeY, EGang::Laufen}, {Kante + 8.0, S::LueckeY, EGang::Sprint, true}, {Kante + 24.0, S::LueckeY, EGang::Laufen}});
		return Runde;
	}
}

bool UIguStartprobe::ShouldCreateSubsystem(UObject* Aussen) const
{
	const UWorld* Welt = Cast<UWorld>(Aussen);
	FString Ziel;
	return Welt && Welt->IsGameWorld() && FParse::Value(FCommandLine::Get(), TEXT("IguStartprobe="), Ziel) && Super::ShouldCreateSubsystem(Aussen);
}

void UIguStartprobe::Initialize(FSubsystemCollectionBase& Sammlung)
{
	Super::Initialize(Sammlung);
	FParse::Value(FCommandLine::Get(), TEXT("IguStartprobe="), Datei);
	FParse::Value(FCommandLine::Get(), TEXT("IguMessdauer="), Messdauer);
	FParse::Value(FCommandLine::Get(), TEXT("IguEtappen="), Etappen);
	FParse::Value(FCommandLine::Get(), TEXT("IguAb="), AbEtappe);
	FParse::Value(FCommandLine::Get(), TEXT("IguBlick="), Blick);
	FParse::Value(FCommandLine::Get(), TEXT("IguRundum="), Rundum);
	bLicht = FParse::Param(FCommandLine::Get(), TEXT("IguLicht"));
	FParse::Value(FCommandLine::Get(), TEXT("IguDrehen="), RundumGrad);
	bRunde = FParse::Param(FCommandLine::Get(), TEXT("IguRunde"));
}

TStatId UIguStartprobe::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UIguStartprobe, STATGROUP_Tickables);
}

bool UIguStartprobe::RenneRundum(AIguKoerper& Koerper, float Zeit)
{
	// Erst in den Tritt kommen, dann sechs Sekunden Fahrt.
	constexpr double Anlaufen = 3.0;
	constexpr double Fahrt = 6.0;
	RundumZeit += Zeit;
	Schnellstes = FMath::Max(Schnellstes, Koerper.GetVelocity().Size2D() / 100.0);
	if (RundumZeit > Anlaufen + Fahrt)
	{
		Steht = 3.0;
		return true;
	}
	const double Gier = Blick + RundumGrad * FMath::Clamp((RundumZeit - Anlaufen) / Fahrt, 0.0, 1.0);
	Koerper.HalteKamera(400.0, 2.0, 46.0);
	Koerper.GetController()->SetControlRotation(FRotator(-5.0, Gier, 0.0));
	const FVector2D Richtung = FVector2D(1.0, 0.0).GetRotated(-Gier);
	Koerper.DrueckeLaufen(FVector2D(Richtung.Y, Richtung.X));
	Koerper.DrueckeGehen(Rundum == 1);
	Koerper.DrueckeSprint(Rundum == 3);
	return false;
}

bool UIguStartprobe::MacheLicht(AIguKoerper& Koerper, float Zeit)
{
	const TActorIterator<AIguWaschraum> Es(GetWorld());
	if (!Es)
	{
		return true;
	}
	AIguWaschraum& Raum = **Es;
	AController* Spieler = Koerper.GetController();
	LichtUhr += Zeit;
	const auto Weiter = [this]() { ++LichtSchritt; LichtUhr = 0.0; return false; };
	// Führt die Hand in dieser Zeit weich von hier nach da.
	const auto Ziehe = [&](const FVector2D& Von, const FVector2D& Nach, double Dauer)
	{
		if (LichtUhr - Zeit <= 0.0)
		{
			Raum.Greife(Von);
		}
		Raum.Fuehre(FMath::Lerp(Von, Nach, FMath::SmoothStep(0.0, Dauer, LichtUhr)));
		if (LichtUhr < Dauer + 0.25)
		{
			return false;
		}
		Raum.LasseLos();
		return true;
	};
	switch (LichtSchritt)
	{
	case 0:
		Koerper.SetzeAn(AIguWaschraum::Ankunft() * 100.0, 0.0);
		return Weiter();
	case 1:
		return LichtUhr > 1.0 ? Weiter() : false;
	case 2:
	{
		const FVector Weg = AIguWaschraum::Mitte + FVector(0.2, 0.2, 0.0) - Koerper.GetActorLocation() / 100.0;
		if (Weg.Size2D() < 0.35 || LichtUhr > 8.0)
		{
			return Weiter();
		}
		Spieler->SetControlRotation(FMath::RInterpTo(Spieler->GetControlRotation(), FRotator(-6.0, FMath::RadiansToDegrees(FMath::Atan2(Weg.Y, Weg.X)), 0.0), Zeit, 4.f));
		const FVector2D Richtung = FVector2D(Weg).GetSafeNormal().GetRotated(-Spieler->GetControlRotation().Yaw);
		Koerper.DrueckeLaufen(FVector2D(Richtung.Y, Richtung.X));
		Koerper.DrueckeGehen(true);
		return false;
	}
	case 3:
		Spieler->SetControlRotation(FMath::RInterpTo(Spieler->GetControlRotation(), FRotator(-4.0, 90.0, 0.0), Zeit, 4.f));
		if (LichtUhr > 1.2)
		{
			Raum.Benutze(Koerper);
			return Weiter();
		}
		return false;
	case 4:
		return LichtUhr > 2.2 ? Weiter() : false;
	case 5:
		return Ziehe(Raum.EndeOrt(1, 1), AIguWaschraum::KlemmenOrt(EIguKlemme::LampeB) + FVector2D(0.8, -0.6), 1.4) ? Weiter() : false;
	case 6:
		return LichtUhr > 0.5 ? Weiter() : false;
	case 7:
		return Ziehe(Raum.EndeOrt(1, 0), AIguWaschraum::KlemmenOrt(EIguKlemme::Minus) + FVector2D(-0.7, 0.5), 1.4) ? Weiter() : false;
	case 8:
		LichtAmpere = Raum.HoleKreis().Strom;
		if (LichtUhr > 3.0)
		{
			Raum.Benutze(Koerper);
			return Weiter();
		}
		return false;
	case 9:
		return LichtUhr > 3.5 ? Weiter() : false;
	case 10:
		Koerper.SetzeAn(FVector::ZeroVector, 0.0);
		return Weiter();
	default:
		Steht += Zeit;
		return Steht > 2.0;
	}
}

bool UIguStartprobe::RenneRunde(AIguKoerper& Koerper, float Zeit)
{
	static const TArray<FStueck> Runde = BaueRunde();
	const int32 Letzte = FMath::Min(Runde.Num(), Etappen);
	if (AbEtappe > Etappe && Runde.IsValidIndex(AbEtappe))
	{
		const FStueck& Davor = Runde[AbEtappe - 1];
		Etappe = AbEtappe;
		KameraGier = FMath::RadiansToDegrees(FMath::Atan2(Runde[Etappe].Y - Davor.Y, Runde[Etappe].X - Davor.X));
		Koerper.SetzeAn(FVector(Davor.X, Davor.Y, 0.0) * 100.0, KameraGier);
	}
	const FVector Ort = Koerper.GetActorLocation() / 100.0;
	Schnellstes = FMath::Max(Schnellstes, Koerper.GetVelocity().Size2D() / 100.0);
	if (Etappe >= Letzte)
	{
		// Am Ende noch auslaufen und kurz stehen, auch das soll man sehen.
		Steht += Zeit;
		return Steht > 2.0;
	}
	const FStueck& Stueck = Runde[Etappe];
	const FVector2D Weg(Stueck.X - Ort.X, Stueck.Y - Ort.Y);
	if (Weg.Size() < 1.1)
	{
		++Etappe;
		return false;
	}
	// Die Kamera dreht weich hinterher wie bei einem Menschen. Gelaufen wird trotzdem genau zum Ziel.
	const double Ziel = FMath::RadiansToDegrees(FMath::Atan2(Weg.Y, Weg.X));
	KameraGier += FRotator::NormalizeAxis(Ziel - KameraGier) * FMath::Min(1.0, 3.0 * Zeit);
	const double Gier = KameraGier + Blick;
	Koerper.GetController()->SetControlRotation(FRotator(-9.0, Gier, 0.0));
	const FVector2D Richtung = Weg.GetSafeNormal().GetRotated(-Gier);
	Koerper.DrueckeLaufen(FVector2D(Richtung.Y, Richtung.X));
	Koerper.DrueckeGehen(Stueck.Gang == EGang::Gehen);
	Koerper.DrueckeSprint(Stueck.Gang == EGang::Sprint);
	const double Kante = S::LueckeX + S::LueckeAnlauf;
	Koerper.DrueckeSprung(Stueck.bSprung && Ort.X > Kante - 0.45 && Ort.X < Kante + 0.5);
	return false;
}

void UIguStartprobe::Tick(float Zeit)
{
	Super::Tick(Zeit);
	const UWorld* Welt = GetWorld();
	if (!Welt->HasBegunPlay())
	{
		return;
	}

	// Beim Aufnehmen eines Clips läuft die Spielzeit in festen Schritten, dann zählt sie statt der Uhr.
	const double Jetzt = FApp::IsBenchmarking() ? Welt->GetRealTimeSeconds() : FPlatformTime::Seconds();
	if (!bGestartet)
	{
		bGestartet = true;
		StartZeit = Jetzt;
		Ladezeit = FPlatformTime::Seconds() - GStartTime;
	}
	const APlayerController* Spieler = Welt->GetFirstPlayerController();
	AIguKoerper* Koerper = Spieler ? Cast<AIguKoerper>(Spieler->GetPawn()) : nullptr;

	if (BerichtZeit > 0.0)
	{
		// Dem Bild Zeit zum Schreiben lassen, dann aufhören.
		if (Jetzt - BerichtZeit > 2.0)
		{
			FPlatformMisc::RequestExit(false);
		}
		return;
	}

	const double Bildzeit = LetzteZeit > 0.0 ? Jetzt - LetzteZeit : 0.0;
	LetzteZeit = Jetzt;
	if (!bRunde && Koerper)
	{
		// Ohne Runde fährt die Kamera einmal um ihn herum.
		Koerper->GetController()->SetControlRotation(FRotator(-8.0, 180.0 + 360.0 * Welt->GetTimeSeconds() / (Anlauf + Messdauer), 0.0));
	}
	else if (Koerper && MessBeginn == 0.0)
	{
		Koerper->GetController()->SetControlRotation(FRotator(-9.0, Blick, 0.0));
	}
	if (MessBeginn == 0.0)
	{
		++AnlaufGezaehlt;
		AnlaufLaengstesBild = FMath::Max(AnlaufLaengstesBild, Bildzeit);
		// Beim Aufnehmen gibt es nichts zu messen, da reicht eine Sekunde Stillstand vor dem Loslaufen.
		const bool bKurz = bRunde && FApp::IsBenchmarking();
		if (Jetzt - StartZeit > (bKurz ? 1.0 : Anlauf) && AnlaufGezaehlt >= (bKurz ? 30 : AnlaufBilder))
		{
			MessBeginn = Jetzt;
		}
		return;
	}
	Bildzeiten.Add(Bildzeit);

	const bool bFertig = bRunde && Koerper ? (bLicht ? MacheLicht(*Koerper, Zeit) : Rundum > 0 ? RenneRundum(*Koerper, Zeit) : RenneRunde(*Koerper, Zeit)) : Jetzt - MessBeginn > Messdauer;
	if (bFertig || Jetzt - MessBeginn > 120.0)
	{
		SchreibeBericht();
		FScreenshotRequest::RequestScreenshot(FPaths::ChangeExtension(Datei, TEXT("png")), false, false);
		BerichtZeit = Jetzt;
	}
}

void UIguStartprobe::SchreibeBericht() const
{
	const UWorld* Welt = GetWorld();
	TArray<double> Sortiert = Bildzeiten;
	Sortiert.Sort();
	double Summe = 0.0;
	for (const double Wert : Sortiert)
	{
		Summe += Wert;
	}

	const TSharedRef<FJsonObject> Bericht = MakeShared<FJsonObject>();
	Bericht->SetStringField(TEXT("geschrieben"), FDateTime::UtcNow().ToIso8601());
	Bericht->SetStringField(TEXT("karte"), Welt->GetMapName());
	Bericht->SetNumberField(TEXT("spielzeit_s"), Welt->GetTimeSeconds());
	Bericht->SetNumberField(TEXT("ladezeit_s"), Ladezeit);
	Bericht->SetStringField(TEXT("grafikkarte"), GRHIAdapterName);
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Groesse = FVector2D::ZeroVector;
		GEngine->GameViewport->GetViewportSize(Groesse);
		Bericht->SetNumberField(TEXT("breite"), Groesse.X);
		Bericht->SetNumberField(TEXT("hoehe"), Groesse.Y);
	}

	Bericht->SetBoolField(TEXT("feste_zeitschritte"), FApp::IsBenchmarking());
	Bericht->SetNumberField(TEXT("anlauf_laengstes_bild_ms"), AnlaufLaengstesBild * 1000.0);
	Bericht->SetNumberField(TEXT("bilder"), Sortiert.Num());
	if (Sortiert.Num() > 0)
	{
		Bericht->SetNumberField(TEXT("bilder_je_s_mittel"), Sortiert.Num() / Summe);
		Bericht->SetNumberField(TEXT("bildzeit_p99_ms"), Sortiert[FMath::Min(Sortiert.Num() - 1, Sortiert.Num() * 99 / 100)] * 1000.0);
		Bericht->SetNumberField(TEXT("bildzeit_max_ms"), Sortiert.Last() * 1000.0);
	}
	if (bRunde)
	{
		Bericht->SetBoolField(TEXT("runde_fertig"), Steht > 2.0);
		Bericht->SetNumberField(TEXT("runde_etappe"), Etappe);
		Bericht->SetNumberField(TEXT("runde_s"), LetzteZeit - MessBeginn);
		Bericht->SetNumberField(TEXT("schnellstes_ms"), Schnellstes);
		Bericht->SetNumberField(TEXT("licht_ampere"), LichtAmpere);
	}

	const TActorIterator<AIguPlatz> Platz(Welt);
	const TActorIterator<AIguKoerper> Koerper(Welt);
	Bericht->SetBoolField(TEXT("platz_da"), static_cast<bool>(Platz));
	Bericht->SetBoolField(TEXT("koerper_da"), static_cast<bool>(Koerper));
	if (Platz && Koerper)
	{
		const UIguLaufBild* Bild = Cast<UIguLaufBild>(Koerper->GetMesh()->GetAnimInstance());
		Bericht->SetBoolField(TEXT("tabelle_gelesen"), Koerper->IstTabelleGelesen());
		Bericht->SetBoolField(TEXT("laufbild_vollstaendig"), Bild && Bild->IstVollstaendig());
		Bericht->SetBoolField(TEXT("steht_auf_boden"), Koerper->GetCharacterMovement()->IsMovingOnGround());
		Bericht->SetNumberField(TEXT("fuss_ueber_boden_cm"), Koerper->FussHoehe() - Platz->BodenHoehe());
		Bericht->SetNumberField(TEXT("sohle_ueber_boden_cm"), Koerper->SohlenHoehe() - Platz->BodenHoehe());
		Bericht->SetNumberField(TEXT("koerperhoehe_cm"), Koerper->KoerperHoehe());
		Bericht->SetStringField(TEXT("figur"), Koerper->IstKlotz() ? TEXT("Klotz") : Koerper->HoleFigur().Nummer.ToString());
	}

	FString Text;
	const TSharedRef<TJsonWriter<>> Schreiber = TJsonWriterFactory<>::Create(&Text);
	FJsonSerializer::Serialize(Bericht, Schreiber);
	const bool bOk = FFileHelper::SaveStringToFile(Text, *Datei, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogIgu, Display, TEXT("Startprobe %s: %s"), bOk ? TEXT("geschrieben") : TEXT("NICHT geschrieben"), *Datei);
}
