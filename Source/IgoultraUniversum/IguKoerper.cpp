// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguKoerper.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "IgoultraUniversum.h"
#include "IguLaufBild.h"
#include "IguWaschraum.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr float KapselRadius = 34.f;
	constexpr float KapselHalbeHoehe = 90.f;
	/** Unreal hält die Kapsel beim Gehen 1,9 bis 2,4 cm über dem Boden. Das Netz gleicht die Mitte davon aus. */
	constexpr float Schwebe = 2.15f;
	/** Zylinder und Würfel der Engine sind 100 cm hoch. */
	constexpr float KlotzHoehe = 178.f;
	/** Die Netze schauen nach +Y, Unreals Figuren laufen nach +X. */
	const FRotator NetzDrehung(0.0, -90.0, 0.0);
	/** Unreal liefert Mausschritte schon mal 0,07. Mit diesem Faktor sind 360 Grad bei 800 dpi rund 10 cm. */
	constexpr double MausGrad = 1.6;
	constexpr double BlickHoch = 60.0;
	constexpr double BlickRunter = -70.0;
}

AIguKoerper::AIguKoerper()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(KapselRadius, KapselHalbeHoehe);

	// Die Netze stehen mit den Füßen im Nullpunkt.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -KapselHalbeHoehe - Schwebe), NetzDrehung);
	GetMesh()->SetAnimInstanceClass(UIguLaufBild::StaticClass());
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Zylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Klotz = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Klotz"));
	Klotz->SetupAttachment(GetCapsuleComponent());
	Klotz->SetStaticMesh(Zylinder.Object);
	Klotz->SetRelativeScale3D(FVector(0.45, 0.45, KlotzHoehe / 100.0));
	Klotz->SetRelativeLocation(FVector(0.0, 0.0, KlotzHoehe * 0.5 - KapselHalbeHoehe - Schwebe));
	Klotz->SetCollisionProfileName(TEXT("NoCollision"));

	KameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("KameraArm"));
	KameraArm->SetupAttachment(GetCapsuleComponent());
	KameraArm->bUsePawnControlRotation = true;

	Kamera = CreateDefaultSubobject<UCameraComponent>(TEXT("Kamera"));
	Kamera->SetupAttachment(KameraArm);

	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Gang = GetCharacterMovement();
	Gang->bOrientRotationToMovement = true;
	// Bremsen allein über die Verzögerung aus der Tabelle, damit der Bremsweg nachrechenbar ist.
	Gang->bUseSeparateBrakingFriction = true;
	Gang->BrakingFriction = 0.f;
	Gang->SetWalkableFloorAngle(46.f);
}

void AIguKoerper::BeginPlay()
{
	Super::BeginPlay();
	Figur = AlleFiguren()[0];
	ZieheFigurAn(FigurNetz);
	FString Wunsch;
	if (FParse::Value(FCommandLine::Get(), TEXT("IguFigur="), Wunsch))
	{
		if (!WerdeFigur(*Wunsch))
		{
			UE_LOG(LogIgu, Error, TEXT("Figur %s gibt es nicht."), *Wunsch);
		}
	}
	else if (!StartFigur.IsNone() && StartFigur != Figur.Nummer && !WerdeFigur(StartFigur))
	{
		// Im Repo ohne Figuren fehlt ihr Netz. Dann bleibt die erste, das ist kein Fehler.
		UE_LOG(LogIgu, Display, TEXT("Startfigur %s fehlt, es bleibt %s."), *StartFigur.ToString(), *Figur.Nummer.ToString());
	}
	LadeBewegung();
	Start = FTransform(GetActorRotation(), FVector(GetActorLocation().X, GetActorLocation().Y, SohlenHoehe()));
}

void AIguKoerper::LadeBewegung()
{
	TArray<FString> Maengel;
	Bewegung = FIguBewegung::AusDatei(Maengel, &bTabelleGelesen);
	// Ausgeruht, damit man eine Änderung am Training sofort spürt.
	Puste = 1.0;

	UCharacterMovementComponent* Gang = GetCharacterMovement();
	const double Schwere = 980.0 * Bewegung.Schwerkraft;
	Gang->GravityScale = Bewegung.Schwerkraft;
	Gang->JumpZVelocity = FMath::Sqrt(2.0 * Schwere * Bewegung.Sprunghoehe * 100.0);
	Gang->MaxAcceleration = Bewegung.Anfahren * 100.0;
	Gang->BrakingDecelerationWalking = Bewegung.Bremsen * 100.0;
	Gang->AirControl = Bewegung.Luftsteuerung;
	Gang->MaxStepHeight = Bewegung.Stufenhoehe * 100.0;
	if (!bTabelleGeladen)
	{
		// Nur beim ersten Mal. Lädt man mitten im Sprint neu, gleitet die Kamera von selbst auf die neuen Werte.
		KameraArm->TargetArmLength = Bewegung.KameraAbstand * 100.0;
		Kamera->SetFieldOfView(Bewegung.Sichtwinkel);
	}
	bTabelleGeladen = true;
	KameraArm->SocketOffset = FVector(0.0, Bewegung.KameraSchulter * 100.0, 0.0);
	SetzeKameraAusgleich(0.0);

	for (const FString& Mangel : Maengel)
	{
		UE_LOG(LogIgu, Warning, TEXT("Bewegung.csv: %s"), *Mangel);
	}
	if (GEngine && HasActorBegunPlay())
	{
		const FString Text = Maengel.IsEmpty() ? FString(TEXT("Tabelle neu geladen")) : TEXT("Tabelle geladen, aber: ") + FString::Join(Maengel, TEXT("\n"));
		GEngine->AddOnScreenDebugMessage(2037, 6.f, Maengel.IsEmpty() ? FColor::Green : FColor::Orange, Text);
	}
}

void AIguKoerper::HalteKamera(double Abstand, double Hoehe, double Winkel)
{
	bKameraFest = true;
	KameraArm->SocketOffset = FVector::ZeroVector;
	KameraArm->TargetOffset = FVector(0.0, 0.0, Hoehe);
	KameraArm->TargetArmLength = Abstand;
	Kamera->SetRelativeRotation(FRotator::ZeroRotator);
	Kamera->SetFieldOfView(Winkel);
}

void AIguKoerper::SetzeKameraAusgleich(double Hoehe, double Rollen)
{
	if (bKameraFest)
	{
		return;
	}
	// Im Sprint sitzt die Kamera tiefer. Der Boden zieht näher vorbei, das macht das Tempo spürbar.
	const double Tiefer = 18.0 * SprintAnteil() + 12.0 * VollgasAnteil();
	KameraStufen = FMath::FInterpTo(KameraStufen, Tiefer, GetWorld()->GetDeltaSeconds(), 3.0);
	KameraArm->TargetOffset.Z = Bewegung.KameraHoehe * 100.0 + Hoehe - KameraStufen;
	Kamera->SetRelativeRotation(FRotator(0.0, 0.0, Rollen));
}

void AIguKoerper::SetzeTraining(double Stand)
{
	Bewegung.Training = FMath::Clamp(Stand, 0.0, 100.0);
	Puste = 1.0;
}

double AIguKoerper::VollgasAnteil() const
{
	return FMath::Clamp((GetVelocity().Size2D() / 100.0 - Bewegung.SprintTempo) / FMath::Max(10.0 - Bewegung.SprintTempo, 0.5), 0.0, 1.0);
}

double AIguKoerper::SprintAnteil() const
{
	const double Spanne = FMath::Max(Bewegung.SprintTempo - Bewegung.LaufenTempo, 0.1);
	return FMath::Clamp((GetVelocity().Size2D() / 100.0 - Bewegung.LaufenTempo) / Spanne, 0.0, 1.0);
}

void AIguKoerper::Tick(float Zeit)
{
	Super::Tick(Zeit);

	UCharacterMovementComponent* Gang = GetCharacterMovement();
	const bool bRennen = (bSprint || bStickSprint) && !bGehen;
	const double Tempo = GetVelocity().Size2D() / 100.0;

	// Training macht zeitweise schneller. Ist die Puste weg, bleibt der normale Sprint.
	const double Stand = Bewegung.Training / 100.0;
	const double Spitze = FMath::Max(Bewegung.SprintTempo, FMath::Lerp(Bewegung.SprintTempo, Bewegung.SprintTempoTrainiert, Stand));
	// Es zählt, was er tut, nicht welche Taste gedrückt ist. Sonst käme man mit gehaltenem Umschalt nie zu Atem und liefe mit Springen endlos Höchsttempo.
	const bool bBoden = Gang->IsMovingOnGround();
	const bool bPumpt = Tempo > Bewegung.SprintTempo * 1.01;
	const bool bErholt = bBoden && Tempo <= Bewegung.LaufenTempo * 1.05;
	Puste = FMath::Clamp(Puste + (bPumpt ? -Zeit / FMath::Lerp(Bewegung.PusteUntrainiert, Bewegung.PusteTrainiert, Stand) : bErholt ? Zeit / Bewegung.PusteErholen : 0.0), 0.0, 1.0);
	const double SprintZiel = FMath::Lerp(Bewegung.SprintTempo, Spitze, FMath::SmoothStep(0.0, 0.2, Puste));
	Gang->MaxWalkSpeed = 100.0 * (bGehen ? Bewegung.GehenTempo : bRennen ? SprintZiel : Bewegung.LaufenTempo);
	// Der Antritt ist kräftig, die letzten Meter je Sekunde muss man sich holen. So sieht man ihn beschleunigen.
	const double Zaeh = bRennen ? FMath::GetMappedRangeValueClamped(FVector2D(Bewegung.LaufenTempo, Bewegung.SprintTempo * 1.2), FVector2D(1.0, 0.35), Tempo) : 1.0;
	// In der Luft nicht, sonst ließe sich ein Sprung aus dem Sprint kaum noch lenken.
	Gang->MaxAcceleration = Bewegung.Anfahren * 100.0 * (bBoden ? Zaeh : 1.0);

	const double Anteil = SprintAnteil();
	// Es zählt die Taste, nicht das Tempo: In der Kurve wird er langsamer und würde sonst plötzlich schneller drehen.
	Gang->RotationRate = FRotator(0.0, bRennen ? Bewegung.DrehenSprint : Bewegung.DrehenLaufen, 0.0);

	if (bKameraFest)
	{
		return;
	}
	const double Folgen = Bewegung.KameraTraegheit;
	const double Zug = bRennen && Zeit > 0.f ? FMath::Clamp((Tempo - LetztesTempo) / Zeit, 0.0, 12.0) : 0.0;
	LetztesTempo = Tempo;
	KameraZurueck = FMath::FInterpTo(KameraZurueck, 11.0 * Zug, Zeit, Zug * 11.0 > KameraZurueck ? 6.0 : 2.2);
	KameraArm->TargetArmLength = FMath::FInterpTo(KameraArm->TargetArmLength, 100.0 * FMath::Lerp(Bewegung.KameraAbstand, Bewegung.KameraAbstandSprint, Anteil) + KameraZurueck, Zeit, Folgen);
	Kamera->SetFieldOfView(FMath::FInterpTo(Kamera->FieldOfView, FMath::Lerp(Bewegung.Sichtwinkel, Bewegung.SichtwinkelSprint, Anteil) + 8.0 * VollgasAnteil(), Zeit, Folgen));
}

void AIguKoerper::Landed(const FHitResult& Treffer)
{
	Super::Landed(Treffer);
	if (UIguLaufBild* Bild = Cast<UIguLaufBild>(GetMesh()->GetAnimInstance()))
	{
		Bild->Gelandet(-GetVelocity().Z / 100.0, GetVelocity().Size2D() / 100.0);
	}
}

// ---------------------------------------------------------------- Eingaben

void AIguKoerper::BaueEingaben()
{
	if (Tasten)
	{
		return;
	}
	Tasten = NewObject<UInputMappingContext>(this);
	const auto Aktion = [this](const TCHAR* Name, EInputActionValueType Art)
	{
		UInputAction* Neu = NewObject<UInputAction>(this, Name);
		Neu->ValueType = Art;
		return Neu;
	};
	TunLaufen = Aktion(TEXT("TunLaufen"), EInputActionValueType::Axis2D);
	// Links und rechts zusammen heben sich auf. Ohne das gewänne die zuletzt eingetragene Taste.
	TunLaufen->AccumulationBehavior = EInputActionAccumulationBehavior::Cumulative;
	TunMaus = Aktion(TEXT("TunMaus"), EInputActionValueType::Axis2D);
	TunStick = Aktion(TEXT("TunStick"), EInputActionValueType::Axis2D);
	TunSprint = Aktion(TEXT("TunSprint"), EInputActionValueType::Boolean);
	TunStickSprint = Aktion(TEXT("TunStickSprint"), EInputActionValueType::Boolean);
	TunGehen = Aktion(TEXT("TunGehen"), EInputActionValueType::Boolean);
	TunSprung = Aktion(TEXT("TunSprung"), EInputActionValueType::Boolean);

	if (!bTastenBelegt)
	{
		return;
	}

	// Eine Taste liefert 1 auf X. Vor und zurück brauchen Y, links und zurück das Gegenteil.
	const auto Richtung = [this](const FKey& Taste, bool bHochachse, bool bUmgekehrt)
	{
		FEnhancedActionKeyMapping& Neu = Tasten->MapKey(TunLaufen, Taste);
		if (bHochachse)
		{
			Neu.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(Tasten));
		}
		if (bUmgekehrt)
		{
			Neu.Modifiers.Add(NewObject<UInputModifierNegate>(Tasten));
		}
	};
	Richtung(EKeys::W, true, false);
	Richtung(EKeys::S, true, true);
	Richtung(EKeys::A, false, true);
	Richtung(EKeys::D, false, false);
	Richtung(EKeys::Up, true, false);
	Richtung(EKeys::Down, true, true);
	Richtung(EKeys::Left, false, true);
	Richtung(EKeys::Right, false, false);

	Tasten->MapKey(TunLaufen, EKeys::Gamepad_Left2D).Modifiers.Add(NewObject<UInputModifierDeadZone>(Tasten));
	Tasten->MapKey(TunStick, EKeys::Gamepad_Right2D).Modifiers.Add(NewObject<UInputModifierDeadZone>(Tasten));
	Tasten->MapKey(TunMaus, EKeys::Mouse2D);
	Tasten->MapKey(TunSprint, EKeys::LeftShift);
	Tasten->MapKey(TunSprint, EKeys::Gamepad_RightTrigger);
	Tasten->MapKey(TunStickSprint, EKeys::Gamepad_LeftThumbstick);
	Tasten->MapKey(TunGehen, EKeys::LeftControl);
	Tasten->MapKey(TunSprung, EKeys::SpaceBar);
	Tasten->MapKey(TunSprung, EKeys::Gamepad_FaceButton_Bottom);
}

void AIguKoerper::SetupPlayerInputComponent(UInputComponent* Eingabe)
{
	Super::SetupPlayerInputComponent(Eingabe);
	BaueEingaben();

	UEnhancedInputComponent* Neu = CastChecked<UEnhancedInputComponent>(Eingabe);
	Neu->BindAction(TunLaufen, ETriggerEvent::Triggered, this, &AIguKoerper::Laufen);
	Neu->BindAction(TunLaufen, ETriggerEvent::Completed, this, &AIguKoerper::LaufenEnde);
	Neu->BindAction(TunMaus, ETriggerEvent::Triggered, this, &AIguKoerper::MausUmsehen);
	Neu->BindAction(TunStick, ETriggerEvent::Triggered, this, &AIguKoerper::StickUmsehen);
	Neu->BindActionValueLambda(TunSprint, ETriggerEvent::Started, [this](const FInputActionValue&) { bSprint = true; });
	Neu->BindActionValueLambda(TunSprint, ETriggerEvent::Completed, [this](const FInputActionValue&) { bSprint = false; });
	Neu->BindAction(TunStickSprint, ETriggerEvent::Started, this, &AIguKoerper::SprintUmschalten);
	Neu->BindActionValueLambda(TunGehen, ETriggerEvent::Started, [this](const FInputActionValue&) { bGehen = true; });
	Neu->BindActionValueLambda(TunGehen, ETriggerEvent::Completed, [this](const FInputActionValue&) { bGehen = false; });
	Neu->BindAction(TunSprung, ETriggerEvent::Started, this, &ACharacter::Jump);
	Neu->BindAction(TunSprung, ETriggerEvent::Completed, this, &ACharacter::StopJumping);

	Eingabe->BindKey(EKeys::Escape, IE_Pressed, this, &AIguKoerper::Beenden);
	// T wie Tabelle. F5 schaltet in Unreal zusätzlich eine Prüfansicht ein.
	Eingabe->BindKey(EKeys::T, IE_Pressed, this, &AIguKoerper::LadeBewegung);
	Eingabe->BindKey(EKeys::R, IE_Pressed, this, &AIguKoerper::ZumStart);
	// L wie Licht. Die Teststrecke bleibt, wie sie ist, R bringt einen zurück.
	Eingabe->BindKey(EKeys::L, IE_Pressed, this, &AIguKoerper::ZumWaschraum);
	Eingabe->BindKey(EKeys::E, IE_Pressed, this, &AIguKoerper::Benutzen);
	Eingabe->BindKey(EKeys::F, IE_Pressed, this, &AIguKoerper::NaechsteFigur);
	Eingabe->BindKey(EKeys::Gamepad_Special_Left, IE_Pressed, this, &AIguKoerper::ZumStart);
}

void AIguKoerper::PawnClientRestart()
{
	Super::PawnClientRestart();
	const APlayerController* Spieler = Cast<APlayerController>(GetController());
	if (UEnhancedInputLocalPlayerSubsystem* System = Spieler ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Spieler->GetLocalPlayer()) : nullptr)
	{
		BaueEingaben();
		System->AddMappingContext(Tasten, 0);
	}
}

void AIguKoerper::Laufen(const FInputActionValue& Wert)
{
	if (!GetController() || bFestgehalten)
	{
		return;
	}
	const FVector2D Richtung = Wert.Get<FVector2D>();
	const FRotationMatrix Blick(FRotator(0.0, GetControlRotation().Yaw, 0.0));
	AddMovementInput(Blick.GetUnitAxis(EAxis::X), Richtung.Y);
	AddMovementInput(Blick.GetUnitAxis(EAxis::Y), Richtung.X);
}

void AIguKoerper::LaufenEnde()
{
	bStickSprint = false;
}

void AIguKoerper::SprintUmschalten()
{
	bStickSprint = !bStickSprint;
}

void AIguKoerper::MausUmsehen(const FInputActionValue& Wert)
{
	Umsehen(Wert.Get<FVector2D>() * MausGrad * Bewegung.MausTempo);
}

void AIguKoerper::StickUmsehen(const FInputActionValue& Wert)
{
	// Quadratisch: kleine Ausschläge zielen fein, volle drehen schnell.
	const FVector2D Ausschlag = Wert.Get<FVector2D>();
	Umsehen(Ausschlag * Ausschlag.Size() * Bewegung.StickTempo * GetWorld()->GetDeltaSeconds());
}

void AIguKoerper::Umsehen(const FVector2D& Grad)
{
	if (AController* Spieler = bFestgehalten ? nullptr : GetController())
	{
		const FRotator Blick = Spieler->GetControlRotation();
		const double Neigung = FMath::Clamp(FRotator::NormalizeAxis(Blick.Pitch) + Grad.Y, BlickRunter, BlickHoch);
		Spieler->SetControlRotation(FRotator(Neigung, Blick.Yaw + Grad.X, 0.0));
	}
}

void AIguKoerper::ZumStart()
{
	Puste = 1.0;
	SetzeAn(Start.GetLocation(), Start.Rotator().Yaw);
}

void AIguKoerper::ZumWaschraum()
{
	SetzeAn(AIguWaschraum::Ankunft() * 100.0, 0.0);
}

void AIguKoerper::Benutzen()
{
	for (TActorIterator<AIguWaschraum> Es(GetWorld()); Es; ++Es)
	{
		Es->Benutze(*this);
	}
}

void AIguKoerper::NaechsteFigur()
{
	const TArray<FIguFigur> Alle = AlleFiguren();
	const int32 Jetzt = Alle.IndexOfByPredicate([this](const FIguFigur& Eine) { return Eine.Nummer == Figur.Nummer; });
	for (int32 Schritt = 1; !bFestgehalten && Schritt < Alle.Num(); ++Schritt)
	{
		if (WerdeFigur(Alle[(Jetzt + Schritt) % Alle.Num()].Nummer))
		{
			return;
		}
	}
}

void AIguKoerper::HalteFest(bool bFest)
{
	bFestgehalten = bFest;
	if (bFest)
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
	}
	else
	{
		GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
}

void AIguKoerper::SetzeAn(const FVector& Fuesse, double Gier)
{
	StopJumping();
	GetCharacterMovement()->StopMovementImmediately();
	const FRotator Blick(0.0, Gier, 0.0);
	SetActorLocationAndRotation(Fuesse + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + Schwebe), Blick, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Spieler = GetController())
	{
		Spieler->SetControlRotation(FRotator(-10.0, Gier, 0.0));
	}
}

void AIguKoerper::Beenden()
{
	if (bFestgehalten)
	{
		// Am Kasten heißt Escape: zurücktreten. Erst danach beendet es das Spiel.
		Benutzen();
		return;
	}
	UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
}

// ---------------------------------------------------------------- Autopilot

void AIguKoerper::Druecke(const UInputAction* Aktion, const FVector& Wert)
{
	const APlayerController* Spieler = Cast<APlayerController>(GetController());
	UEnhancedInputLocalPlayerSubsystem* System = Spieler ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Spieler->GetLocalPlayer()) : nullptr;
	if (System && Aktion)
	{
		System->InjectInputForAction(Aktion, FInputActionValue(Aktion->ValueType, Wert), {}, {});
	}
}

void AIguKoerper::DrueckeLaufen(const FVector2D& Richtung)
{
	Druecke(TunLaufen, FVector(Richtung, 0.0));
}

void AIguKoerper::DrueckeSprint(bool bGedrueckt)
{
	if (bGedrueckt)
	{
		Druecke(TunSprint, FVector::ForwardVector);
	}
}

void AIguKoerper::DrueckeGehen(bool bGedrueckt)
{
	if (bGedrueckt)
	{
		Druecke(TunGehen, FVector::ForwardVector);
	}
}

void AIguKoerper::DrueckeSprung(bool bGedrueckt)
{
	if (bGedrueckt)
	{
		Druecke(TunSprung, FVector::ForwardVector);
	}
}

// ---------------------------------------------------------------- Figur

TArray<FIguFigur> AIguKoerper::AlleFiguren() const
{
	FIguFigur Erste;
	Erste.Nummer = FigurNummer;
	Erste.Netz = FigurNetz;
	TArray<FIguFigur> Alle = {Erste};
	Alle.Append(WeitereFiguren);
	return Alle;
}

bool AIguKoerper::WerdeFigur(FName Nummer)
{
	const TArray<FIguFigur> Alle = AlleFiguren();
	const FIguFigur* Neue = Alle.FindByPredicate([Nummer](const FIguFigur& Eine) { return Eine.Nummer == Nummer; });
	if (!Neue || !Cast<USkeletalMesh>(Neue->Netz.TryLoad()))
	{
		return false;
	}
	// Erst die Nummer, dann das Netz: Beim Wechsel des Netzes holt sich das Laufbild die Clips dieser Figur.
	Figur = *Neue;
	return ZieheFigurAn(Neue->Netz);
}

bool AIguKoerper::ZieheFigurAn(const FSoftObjectPath& Netz)
{
	USkeletalMesh* Neues = Netz.IsNull() ? nullptr : Cast<USkeletalMesh>(Netz.TryLoad());
	GetMesh()->SetSkeletalMeshAsset(Neues);
	Klotz->SetVisibility(Neues == nullptr && bKlotzZeigen);
	ZieheTeileAn();
	UE_LOG(LogIgu, Display, TEXT("Figur %s: %s, %d Teile"), *Figur.Nummer.ToString(), Neues ? *Neues->GetPathName() : TEXT("Klotz, Netz fehlt"), Teile.Num());
	return Neues != nullptr;
}

void AIguKoerper::ZieheTeileAn()
{
	for (USkeletalMeshComponent* Altes : Teile)
	{
		Altes->DestroyComponent();
	}
	Teile.Reset();
	const USkeletalMesh* Koerper = GetMesh()->GetSkeletalMeshAsset();
	const FSkeletalMeshRenderData* Daten = Koerper ? Koerper->GetResourceForRendering() : nullptr;
	for (int32 Stufe = 0; Daten && Stufe < Daten->LODRenderData.Num(); ++Stufe)
	{
		GetMesh()->ShowAllMaterialSections(Stufe);
		const TArray<FSkelMeshRenderSection>& Stuecke = Daten->LODRenderData[Stufe].RenderSections;
		for (int32 Nummer = 0; Nummer < Stuecke.Num(); ++Nummer)
		{
			const int32 Platz = Stuecke[Nummer].MaterialIndex;
			if (Koerper->GetMaterials().IsValidIndex(Platz) && Figur.Verdeckt.Contains(Koerper->GetMaterials()[Platz].MaterialSlotName))
			{
				GetMesh()->ShowMaterialSection(Platz, Nummer, false, Stufe);
			}
		}
	}
	for (const FSoftObjectPath& Pfad : Figur.Teile)
	{
		USkeletalMesh* Netz = Koerper ? Cast<USkeletalMesh>(Pfad.TryLoad()) : nullptr;
		if (!Netz)
		{
			continue;
		}
		USkeletalMeshComponent* Teil = NewObject<USkeletalMeshComponent>(this);
		Teil->SetupAttachment(GetMesh());
		Teil->SetSkeletalMeshAsset(Netz);
		Teil->SetCollisionProfileName(TEXT("NoCollision"));
		// Jeder Knochen folgt dem gleichnamigen des Körpers. Die Skelette dürfen verschieden sein, die Ruhehaltung nicht.
		Teil->SetLeaderPoseComponent(GetMesh(), true);
		Teil->bUseAttachParentBound = true;
		Teil->RegisterComponent();
		Teile.Add(Teil);
	}
}

bool AIguKoerper::IstKlotz() const
{
	return Klotz->IsVisible();
}

double AIguKoerper::FussHoehe() const
{
	return GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
}

FBox AIguKoerper::SichtbareGrenzen() const
{
	const USkeletalMesh* Netz = IstKlotz() ? nullptr : GetMesh()->GetSkeletalMeshAsset();
	return Netz ? Netz->GetImportedBounds().TransformBy(GetMesh()->GetComponentTransform()).GetBox() : Klotz->Bounds.GetBox();
}

double AIguKoerper::SohlenHoehe() const
{
	return SichtbareGrenzen().Min.Z;
}

double AIguKoerper::KoerperHoehe() const
{
	return SichtbareGrenzen().GetSize().Z;
}

bool AIguKoerper::IstSichtbar() const
{
	return !IsHidden() && (IstKlotz() || (GetMesh()->IsVisible() && GetMesh()->GetSkeletalMeshAsset()));
}
