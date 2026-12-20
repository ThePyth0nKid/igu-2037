// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "IguKoerper.h"
#include "IguPlatz.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Tests/AutomationCommon.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	constexpr EAutomationTestFlags Art = EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter;
	constexpr double Standzeit = 2.0;
	constexpr double Frist = 30.0;

	template <typename T>
	T* Finde(const UWorld* Welt)
	{
		if (Welt)
		{
			for (TActorIterator<T> Es(Welt); Es; ++Es)
			{
				return *Es;
			}
		}
		return nullptr;
	}

	/** Wartet Spielzeit ab, nicht Uhrzeit. Läuft die Spielzeit nicht, ist der Lauf ungültig und wird rot. */
	class FWarteUndPruefe : public IAutomationLatentCommand
	{
	public:
		FWarteUndPruefe(FAutomationTestBase* InTest, TFunction<void(UWorld*)> InPruefung)
			: Test(InTest), Pruefung(MoveTemp(InPruefung)), Beginn(FPlatformTime::Seconds())
		{
		}

		virtual bool Update() override
		{
			UWorld* Welt = AutomationCommon::GetAnyGameWorld();
			if (Welt && Welt->HasBegunPlay())
			{
				if (SpielBeginn < 0.0)
				{
					SpielBeginn = Welt->GetTimeSeconds();
				}
				if (Welt->GetTimeSeconds() - SpielBeginn >= Standzeit)
				{
					Pruefung(Welt);
					return true;
				}
			}
			if (FPlatformTime::Seconds() - Beginn > Frist)
			{
				Test->AddError(TEXT("Die Spielzeit läuft nicht, der Lauf ist ungültig."));
				return true;
			}
			return false;
		}

	private:
		FAutomationTestBase* Test;
		TFunction<void(UWorld*)> Pruefung;
		double Beginn;
		double SpielBeginn = -1.0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguPlatzTraegt, "IGU.Fundament.PlatzTraegt", Art)
bool FIguPlatzTraegt::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FWarteUndPruefe(this, [this](UWorld* Welt)
	{
		const AIguPlatz* Platz = Finde<AIguPlatz>(Welt);
		if (!TestNotNull(TEXT("Der Platz ist da"), Platz))
		{
			return;
		}
		// Feste Punkte. Aus der Größe des Bodens berechnet, würde der Test mit einem zu kleinen Boden mitschrumpfen.
		constexpr double Weit = 20000.0;
		const FVector2D Punkte[] = {{0.0, 0.0}, {Weit, Weit}, {Weit, -Weit}, {-Weit, Weit}, {-Weit, -Weit}};
		for (const FVector2D& Punkt : Punkte)
		{
			FHitResult Treffer;
			FCollisionQueryParams Ohne;
			Ohne.AddIgnoredActor(Finde<AIguKoerper>(Welt));
			const bool bTraegt = Welt->LineTraceSingleByChannel(Treffer, FVector(Punkt, 500.0), FVector(Punkt, -500.0), ECC_Visibility, Ohne);
			TestTrue(FString::Printf(TEXT("Boden trägt bei %s"), *Punkt.ToString()), bTraegt);
			if (bTraegt)
			{
				TestEqual(TEXT("Oberkante des Bodens"), Treffer.ImpactPoint.Z, Platz->BodenHoehe(), 0.5);
			}
		}
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguPlatzHatLinien, "IGU.Fundament.PlatzHatLinien", Art)
bool FIguPlatzHatLinien::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FWarteUndPruefe(this, [this](UWorld* Welt)
	{
		const AIguPlatz* Platz = Finde<AIguPlatz>(Welt);
		if (!TestNotNull(TEXT("Der Platz ist da"), Platz))
		{
			return;
		}
		// Linien sind flach, lang und sichtbar. Alle fünf Meter eine, je 100 m in beide Richtungen: 41 mal 2.
		int32 Linien = 0;
		TInlineComponentArray<UStaticMeshComponent*> Teile(Platz);
		for (const UStaticMeshComponent* Teil : Teile)
		{
			const FVector Masse = Teil->Bounds.BoxExtent * 2.0;
			Linien += Teil->IsVisible() && Masse.Z < 1.0 && Masse.GetMax() > 15000.0;
		}
		TestEqual(TEXT("Linien am Boden"), Linien, 82);
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguKoerperSteht, "IGU.Fundament.KoerperSteht", Art)
bool FIguKoerperSteht::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FWarteUndPruefe(this, [this](UWorld* Welt)
	{
		const AIguPlatz* Platz = Finde<AIguPlatz>(Welt);
		const APlayerController* Spieler = Welt->GetFirstPlayerController();
		const AIguKoerper* Koerper = Spieler ? Cast<AIguKoerper>(Spieler->GetPawn()) : nullptr;
		if (!TestNotNull(TEXT("Der Platz ist da"), Platz) || !TestNotNull(TEXT("Der Spieler hat einen Körper"), Koerper))
		{
			return;
		}
		TestTrue(TEXT("Er steht auf dem Boden"), Koerper->GetCharacterMovement()->IsMovingOnGround());
		TestEqual(TEXT("Füße auf Bodenhöhe"), Koerper->FussHoehe(), Platz->BodenHoehe(), 3.0);
		TestEqual(TEXT("Sichtbare Sohlen auf dem Boden"), Koerper->SohlenHoehe(), Platz->BodenHoehe(), 0.5);
		TestEqual(TEXT("Er bewegt sich nicht"), Koerper->GetVelocity().Size(), 0.0, 1.0);
		TestTrue(TEXT("Er ist zu sehen"), Koerper->IstSichtbar());
		TestTrue(TEXT("Er ist 1,60 bis 2,00 m hoch und steht aufrecht"), FMath::IsWithinInclusive(Koerper->KoerperHoehe(), 160.0, 200.0));
		// Wer das Repo ohne Figuren hat, startet mit -IguOhneFiguren. Sonst ist der Klotz ein Fehler.
		if (!FParse::Param(FCommandLine::Get(), TEXT("IguOhneFiguren")))
		{
			TestFalse(TEXT("Statt der Figur steht ein Klotz da"), Koerper->IstKlotz());
		}
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FIguKlotzOhneNetz, "IGU.Fundament.KlotzOhneNetz", Art)
bool FIguKlotzOhneNetz::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FWarteUndPruefe(this, [this](UWorld* Welt)
	{
		// Ein eigener Körper zehn Meter daneben. Den des Spielers fasst der Test nicht an, sonst verdeckt er Fehler beim Start.
		AIguKoerper* Koerper = Welt->SpawnActor<AIguKoerper>(FVector(0.0, 1000.0, 300.0), FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Ein zweiter Körper lässt sich bauen"), Koerper))
		{
			return;
		}
		TestFalse(TEXT("Ohne Netz wird trotzdem etwas angezogen"), Koerper->ZieheFigurAn(FSoftObjectPath()));
		TestTrue(TEXT("Der Klotz steht da"), Koerper->IstKlotz());
		TestTrue(TEXT("Der Klotz ist zu sehen"), Koerper->IstSichtbar());
		// Beim Stehen hält Unreal die Kapsel 1,9 bis 2,4 cm über dem Boden, der Klotz muss das ausgleichen.
		TestEqual(TEXT("Klotz gleicht das Schweben der Kapsel aus"), Koerper->FussHoehe() - Koerper->SohlenHoehe(), 2.15, 0.3);
		TestTrue(TEXT("Klotzhöhe zwischen 1,60 und 2,00 m"), FMath::IsWithinInclusive(Koerper->KoerperHoehe(), 160.0, 200.0));
		Koerper->Destroy();
	}));
	return true;
}

#endif
