// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguWaschraum.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "IguKoerper.h"
#include "InputCoreTypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/ConstructorHelpers.h"

const FVector AIguWaschraum::Mitte(-62.5, 62.5, 0.02);

namespace
{
	// Der Raum, in Metern. Die Tür sitzt in der kurzen Wand bei -X, der Kasten in der langen bei +Y, der Spiegel gegenüber.
	constexpr double HalbLang = 1.5;
	constexpr double HalbBreit = 1.2;
	constexpr double Hoch = 2.5;
	constexpr double Wand = 0.2;
	constexpr double TuerBreit = 1.1;
	constexpr double TuerHoch = 2.1;
	constexpr double FlurLang = 3.0;
	constexpr double FlurHalbBreit = 0.7;
	const FVector Kasten(0.3, HalbBreit, 1.3);
	constexpr double BenutzenNah = 1.5;

	// Der Draht, in cm.
	constexpr double DrahtLang = 30.0;
	constexpr double GreifNah = 2.5;
	constexpr double DrahtTiefe = 3.0;
	/** Hier liegen lose Enden: unten im Kasten. Erst der rote, dann der schwarze Draht. */
	const FVector2D Ablage[2][2] = {{{-13.0, -12.0}, {1.0, -12.0}}, {{-5.0, -11.0}, {9.0, -11.0}}};

	/** Lichtstärke des Lämpchens im Spiel. Ein Bildwert, kein Messwert: Die Sonne der Teststrecke hat auch nur 6 Lux, damit beide Orte mit einer festen Belichtung auskommen. */
	constexpr float LampeCandela = 3.0f;

	constexpr double SpringtNach = 1.0;
	constexpr double HilfeNach[3] = {20.0, 40.0, 60.0};
	/** So weit neben der richtigen Klemme hält der Begleiter das Ende hin. Den letzten Griff macht man selbst. */
	constexpr double HinhaltenCm = 4.5;

	/** Was dasteht, wenn die eigenen Texte fehlen. */
	const TCHAR* NeutraleTexte[4] = {
		TEXT("Der rote Draht ist angeschlossen, der schwarze liegt noch lose da."),
		TEXT("Strom braucht auch einen Weg zurück zur Batterie."),
		TEXT("Kurzschluss: Plus und Minus sind direkt verbunden."),
		TEXT("Nur in einem geschlossenen Kreis fließt Strom."),
	};
}

AIguWaschraum::AIguWaschraum()
{
	PrimaryActorTick.bCanEverTick = true;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WuerfelNetz(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ZylinderNetz(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> KugelNetz(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> MattStoff(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> LeuchtStoff(TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial"));
	Wuerfel = WuerfelNetz.Object;
	Zylinder = ZylinderNetz.Object;
	Kugel = KugelNetz.Object;
	Matt = MattStoff.Object;
	Leuchtend = LeuchtStoff.Object;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Wurzel")));
	GetRootComponent()->SetMobility(EComponentMobility::Movable);
	NahKamera = CreateDefaultSubobject<UCameraComponent>(TEXT("NahKamera"));
	NahKamera->SetupAttachment(GetRootComponent());
	NahKamera->SetRelativeLocationAndRotation((Kasten + FVector(0.0, -0.64, 0.0)) * 100.0, FRotator(0.0, 90.0, 0.0));
	NahKamera->SetFieldOfView(50.f);

	const auto Licht = [this](const TCHAR* Name)
	{
		UPointLightComponent* Neu = CreateDefaultSubobject<UPointLightComponent>(Name);
		Neu->SetupAttachment(GetRootComponent());
		Neu->SetMobility(EComponentMobility::Movable);
		Neu->SetIntensityUnits(ELightUnits::Candelas);
		Neu->SetIntensity(0.f);
		Neu->SetAttenuationRadius(700.f);
		return Neu;
	};
	LampenLicht = Licht(TEXT("LampenLicht"));
	DrahtLicht = Licht(TEXT("DrahtLicht"));
	DrahtLicht->SetCastShadows(false);
	KastenLicht = Licht(TEXT("KastenLicht"));
	KastenLicht->SetRelativeLocation((Kasten + FVector(0.16, -0.55, 0.22)) * 100.0);
	KastenLicht->SetSourceRadius(6.f);
	KastenLicht->LightingChannels.bChannel0 = false;
	KastenLicht->LightingChannels.bChannel1 = true;
	DrahtLicht->LightingChannels.bChannel1 = true;
}

FVector AIguWaschraum::Ankunft()
{
	return Mitte + FVector(-HalbLang - Wand - 1.8, 0.0, 0.0);
}

FVector AIguWaschraum::KastenOrt() const
{
	return (Mitte + Kasten) * 100.0;
}

FVector2D AIguWaschraum::KlemmenOrt(EIguKlemme Klemme)
{
	switch (Klemme)
	{
	case EIguKlemme::Plus: return {-12.5, 1.5};
	case EIguKlemme::Minus: return {-6.5, 1.5};
	case EIguKlemme::LampeA: return {5.0, -5.0};
	case EIguKlemme::LampeB: return {12.0, -5.0};
	default: return FVector2D::ZeroVector;
	}
}

FVector AIguWaschraum::InWelt(const FVector2D& Punkt, double Tiefe) const
{
	// Wer vor dem Kasten steht, schaut nach +Y. Rechts ist dann -X.
	return KastenOrt() + FVector(-Punkt.X, -Tiefe, Punkt.Y);
}

// ---------------------------------------------------------------- Bauen

void AIguWaschraum::BeginPlay()
{
	Super::BeginPlay();
	SetActorLocation(Mitte * 100.0);
	BaueRaum();
	BaueKasten();
	BaueSpiegel();
	LadeTexte();
	StelleZurueck();
	Zeichne();
}

UStaticMeshComponent* AIguWaschraum::Teil(UStaticMesh* Form, const FVector& Ort, const FVector& Masse, UMaterialInterface* Stoff, bool bFest, const FRotator& Drehung)
{
	UStaticMeshComponent* Neu = NewObject<UStaticMeshComponent>(this);
	Neu->SetStaticMesh(Form);
	Neu->SetMaterial(0, Stoff);
	Neu->SetMobility(EComponentMobility::Movable);
	Neu->SetCollisionProfileName(bFest ? TEXT("BlockAll") : TEXT("NoCollision"));
	Neu->SetupAttachment(GetRootComponent());
	Neu->SetRelativeLocationAndRotation(Ort * 100.0, Drehung);
	Neu->SetRelativeScale3D(Masse);
	Neu->RegisterComponent();
	return Neu;
}

UMaterialInstanceDynamic* AIguWaschraum::Farbton(const FLinearColor& Farbe, bool bLeuchtet)
{
	UMaterialInstanceDynamic* Stoff = UMaterialInstanceDynamic::Create(bLeuchtet ? Leuchtend : Matt, this);
	Stoff->SetVectorParameterValue(TEXT("Color"), Farbe);
	return Stoff;
}

void AIguWaschraum::BaueRaum()
{
	UMaterialInstanceDynamic* Kachel = Farbton(FLinearColor(0.42f, 0.44f, 0.44f));
	UMaterialInstanceDynamic* Grund = Farbton(FLinearColor(0.16f, 0.16f, 0.17f));
	const double H = Hoch * 0.5;
	const double Aussen = HalbLang + Wand * 0.5;
	const double Seite = HalbBreit + Wand * 0.5;

	Teil(Wuerfel, FVector(0.0, 0.0, -0.05), FVector(2.0 * HalbLang + 2.0 * Wand, 2.0 * HalbBreit + 2.0 * Wand, 0.1), Grund, true);
	Teil(Wuerfel, FVector(0.0, 0.0, Hoch + 0.1), FVector(2.0 * HalbLang + 2.0 * Wand, 2.0 * HalbBreit + 2.0 * Wand, 0.2), Kachel, true);
	for (const double Y : {-Seite, Seite})
	{
		Teil(Wuerfel, FVector(0.0, Y, H), FVector(2.0 * HalbLang + 2.0 * Wand, Wand, Hoch), Kachel, true);
	}
	Teil(Wuerfel, FVector(Aussen, 0.0, H), FVector(Wand, 2.0 * HalbBreit, Hoch), Kachel, true);
	// Die Wand mit der Tür: links, rechts und darüber.
	const double Rest = HalbBreit - TuerBreit * 0.5;
	for (const double Y : {-1.0, 1.0})
	{
		Teil(Wuerfel, FVector(-Aussen, Y * (TuerBreit * 0.5 + Rest * 0.5), H), FVector(Wand, Rest, Hoch), Kachel, true);
	}
	Teil(Wuerfel, FVector(-Aussen, 0.0, (Hoch + TuerHoch) * 0.5), FVector(Wand, TuerBreit, Hoch - TuerHoch), Kachel, true);

	// Der Flur davor. Er ist zu, damit nur seine eigene Lampe durch die Tür scheint und nicht die Sonne.
	const double FlurMitte = -HalbLang - Wand - FlurLang * 0.5;
	Teil(Wuerfel, FVector(FlurMitte, 0.0, -0.05), FVector(FlurLang + 0.4, 2.0 * FlurHalbBreit + 0.4, 0.1), Grund, true);
	Teil(Wuerfel, FVector(FlurMitte, 0.0, Hoch + 0.1), FVector(FlurLang + 0.4, 2.0 * FlurHalbBreit + 0.4, 0.2), Kachel, true);
	for (const double Y : {-1.0, 1.0})
	{
		Teil(Wuerfel, FVector(FlurMitte, Y * (FlurHalbBreit + Wand * 0.5), H), FVector(FlurLang + 0.02, Wand, Hoch), Kachel, true);
	}
	Teil(Wuerfel, FVector(FlurMitte - FlurLang * 0.5 - Wand * 0.5, 0.0, H), FVector(Wand, 2.0 * FlurHalbBreit + 2.0 * Wand, Hoch), Kachel, true);

	UPointLightComponent* FlurLicht = NewObject<UPointLightComponent>(this);
	FlurLicht->SetupAttachment(GetRootComponent());
	FlurLicht->SetMobility(EComponentMobility::Movable);
	FlurLicht->SetRelativeLocation(FVector(FlurMitte - 0.9, -0.2, 2.2) * 100.0);
	FlurLicht->SetIntensityUnits(ELightUnits::Candelas);
	FlurLicht->SetIntensity(1.1f);
	FlurLicht->SetLightColor(FLinearColor(1.f, 0.82f, 0.6f));
	FlurLicht->SetAttenuationRadius(900.f);
	FlurLicht->RegisterComponent();

	// Wer mitgeht, lehnt in der Tür. Vorerst ein Klotz.
	Begleiter = Teil(Wuerfel, FVector::ZeroVector, FVector(0.28, 0.45, 1.85), Farbton(FLinearColor(0.10f, 0.10f, 0.12f)), false);
}

void AIguWaschraum::BaueKasten()
{
	UMaterialInstanceDynamic* Blech = Farbton(FLinearColor(0.20f, 0.23f, 0.22f));
	UMaterialInstanceDynamic* Innen = Farbton(FLinearColor(0.33f, 0.34f, 0.32f));
	UMaterialInstanceDynamic* Huelle = Farbton(FLinearColor(0.05f, 0.10f, 0.22f));
	UMaterialInstanceDynamic* Keramik = Farbton(FLinearColor(0.6f, 0.58f, 0.52f));
	UMaterialInstanceDynamic* Weiss = Farbton(FLinearColor(0.8f, 0.8f, 0.78f));
	UMaterialInstanceDynamic* Rot = Farbton(FLinearColor(0.6f, 0.04f, 0.03f));
	const auto ImKasten = [this](const FVector2D& Ort, double Tiefe) { return (InWelt(Ort, Tiefe) / 100.0) - Mitte; };
	// Maße in cm: breit, tief, hoch.
	const auto Kiste = [&](const FVector2D& Ort, double Tiefe, const FVector& Cm, UMaterialInterface* Stoff)
	{
		UStaticMeshComponent* Neu = Teil(Wuerfel, ImKasten(Ort, Tiefe), Cm / 100.0, Stoff, false);
		Neu->SetLightingChannels(false, true, false);
		return Neu;
	};

	Kiste({0.0, 0.0}, 0.5, {40.0, 1.0, 30.0}, Innen);
	// Unsichtbare Seiten fangen das Lämpchen ab. So fällt sein Licht nach vorn in den Raum und nicht aus 10 cm auf die Wand neben dem Kasten.
	// Das sichtbare Blech bleibt im Licht des Kastens, sonst glüht es aus 15 cm weiß.
	const auto Schatten = [&](const FVector2D& Ort, const FVector& Cm)
	{
		UStaticMeshComponent* Neu = Teil(Wuerfel, ImKasten(Ort, 4.0), Cm / 100.0, Blech, false);
		Neu->SetLightingChannels(true, false, false);
		Neu->bCastHiddenShadow = true;
		Neu->SetHiddenInGame(true);
		Neu->MarkRenderStateDirty();
	};
	for (const double S : {-1.0, 1.0})
	{
		Kiste({S * 20.5, 0.0}, 4.0, {1.0, 8.0, 32.0}, Blech);
		Kiste({0.0, S * 15.5}, 4.0, {42.0, 8.0, 1.0}, Blech);
		Schatten({S * 20.5, 0.0}, {0.8, 8.0, 32.0});
		Schatten({0.0, S * 15.5}, {42.0, 8.0, 0.8});
	}
	// Flachbatterie 3R12: 62 breit, 67 hoch, 22 mm tief. Die Zeichen sind groß genug zum Lesen.
	Kiste({-9.5, -3.5}, 2.1, {6.2, 2.2, 6.7}, Huelle);
	Kiste({-11.0, -2.5}, 3.3, {2.2, 0.2, 0.6}, Rot);
	Kiste({-11.0, -2.5}, 3.3, {0.6, 0.2, 2.2}, Rot);
	Kiste({-8.0, -2.5}, 3.3, {2.2, 0.2, 0.6}, Weiss);
	// Lämpchen in der Fassung.
	Teil(Zylinder, ImKasten({8.5, -1.0}, 2.2), FVector(0.044, 0.044, 0.024), Keramik, false, FRotator(0.0, 0.0, 90.0))->SetLightingChannels(false, true, false);
	Kiste({8.5, -5.0}, 1.4, {10.0, 0.8, 1.6}, Keramik);
	FadenStoff = Farbton(FLinearColor(0.05f, 0.045f, 0.04f), true);
	UStaticMeshComponent* Birne = Teil(Kugel, ImKasten({8.5, -1.0}, 4.4), FVector(0.024, 0.024, 0.024), FadenStoff, false);
	Birne->SetCastShadow(false);
	LampenLicht->SetRelativeLocation(ImKasten({8.5, -1.0}, 6.0) * 100.0);

	for (int32 I = 0; I < IguKlemmenZahl; ++I)
	{
		KlemmenStoff.Add(Farbton(FLinearColor(0.75f, 0.55f, 0.16f)));
		KlemmenGlut.Add(Farbton(FLinearColor::Black, true));
		KlemmenTeile.Add(Kiste(KlemmenOrt(static_cast<EIguKlemme>(I)), 2.4, {1.3, 1.2, 1.8}, KlemmenStoff[I]));
	}
	SpitzenStoff = Farbton(FLinearColor(0.80f, 0.42f, 0.18f));
	for (int32 D = 0; D < DrahtZahl; ++D)
	{
		DrahtStoff.Add(Farbton(D == 0 ? FLinearColor(0.62f, 0.02f, 0.015f) : FLinearColor(0.012f, 0.012f, 0.014f)));
		DrahtGlut.Add(Farbton(FLinearColor::Black, true));
		for (int32 I = 0; I < Glieder; ++I)
		{
			DrahtTeile.Add(Teil(Zylinder, FVector::ZeroVector, FVector(0.0035, 0.0035, 0.01), DrahtStoff[D], false));
			DrahtTeile.Last()->SetLightingChannels(false, true, false);
		}
		for (int32 E = 0; E < 2; ++E)
		{
			DrahtSpitzen.Add(Teil(Kugel, FVector::ZeroVector, FVector(0.009, 0.009, 0.009), SpitzenStoff, false));
			DrahtSpitzen.Last()->SetLightingChannels(false, true, false);
		}
	}
	Hand = Teil(Kugel, FVector::ZeroVector, FVector(0.022, 0.03, 0.022), Farbton(FLinearColor(0.45f, 0.30f, 0.22f)), false);
	Hand->SetLightingChannels(true, true, false);
	Hand->SetVisibility(false);
}

void AIguWaschraum::BaueSpiegel()
{
	UMaterialInstanceDynamic* Glas = Farbton(FLinearColor(0.015f, 0.018f, 0.02f));
	UMaterialInstanceDynamic* Dunkel = Farbton(FLinearColor(0.02f, 0.02f, 0.02f));
	UMaterialInstanceDynamic* Becken = Farbton(FLinearColor(0.55f, 0.56f, 0.55f));
	const double X = Kasten.X;
	Teil(Wuerfel, FVector(X, -HalbBreit + 0.01, 1.5), FVector(0.6, 0.02, 0.8), Glas, false);
	LadeSpiegelbild(FVector(X, -HalbBreit + 0.02, 1.5));
	Teil(Wuerfel, FVector(X, -HalbBreit + 0.22, 0.82), FVector(0.55, 0.44, 0.14), Becken, true);
	Teil(Wuerfel, FVector(X, -HalbBreit + 0.22, 0.895), FVector(0.42, 0.30, 0.02), Dunkel, false);
}

void AIguWaschraum::LadeSpiegelbild(const FVector& Glas)
{
	// Zeile: Form;Seite;Höhe;Abstand;Breite;Tiefe;Hoch;Grau. Alles in cm von der Mitte des Spiegels aus.
	FString Inhalt;
	TArray<FString> Zeilen;
	FFileHelper::LoadFileToString(Inhalt, *(FPaths::ProjectContentDir() / TEXT("Privat/Spiegel.csv")));
	Inhalt.ParseIntoArrayLines(Zeilen);
	for (const FString& Zeile : Zeilen)
	{
		TArray<FString> Felder;
		Zeile.ParseIntoArray(Felder, TEXT(";"), false);
		if (Felder.Num() != 8 || !Felder[1].IsNumeric())
		{
			continue;
		}
		const auto Zahl = [&Felder](int32 Spalte) { return FCString::Atod(*Felder[Spalte]) / 100.0; };
		const float Grau = static_cast<float>(FCString::Atod(*Felder[7]));
		Teil(Felder[0] == TEXT("Kugel") ? Kugel : Wuerfel, Glas + FVector(Zahl(1), Zahl(3), Zahl(2)), FVector(Zahl(4), Zahl(5), Zahl(6)), Farbton(FLinearColor(Grau, Grau, Grau)), false);
	}
}

void AIguWaschraum::LadeTexte()
{
	Texte.Reset();
	for (const TCHAR* Text : NeutraleTexte)
	{
		Texte.Add(Text);
	}
	// Eigene Sätze liegen nur auf unseren Rechnern. Zeile: Nummer;Name;Satz
	FString Inhalt;
	TArray<FString> Zeilen;
	bEigeneTexte = FFileHelper::LoadFileToString(Inhalt, *(FPaths::ProjectContentDir() / TEXT("Privat/Waschraum.csv")));
	Inhalt.ParseIntoArrayLines(Zeilen);
	for (const FString& Zeile : Zeilen)
	{
		TArray<FString> Felder;
		Zeile.ParseIntoArray(Felder, TEXT(";"), false);
		const int32 Nummer = Felder.Num() == 3 ? FCString::Atoi(*Felder[0]) - 1 : INDEX_NONE;
		if (Texte.IsValidIndex(Nummer))
		{
			Texte[Nummer] = Felder[1].IsEmpty() ? Felder[2] : Felder[1] + TEXT(": ") + Felder[2];
		}
	}
}

void AIguWaschraum::StelleZurueck()
{
	Kreis = FIguStromkreis();
	Kreis.LampeWatt = LampeWatt;
	Kreis.Draehte.SetNum(DrahtZahl);
	Kreis.Stecke(0, 0, EIguKlemme::Plus);
	Kreis.Stecke(0, 1, EIguKlemme::LampeA);
	for (int32 D = 0; D < DrahtZahl; ++D)
	{
		for (int32 E = 0; E < 2; ++E)
		{
			const EIguKlemme Klemme = Kreis.Draehte[D].Ende[E];
			Enden[D][E] = Klemme == EIguKlemme::Lose ? Ablage[D][E] : KlemmenOrt(Klemme);
		}
	}
	HandDraht = INDEX_NONE;
	LetzterDraht = INDEX_NONE;
	KurzZeit = LichtZeit = SuchZeit = StockZeit = Klopfen = SatzRest = ZiehRest = 0.0;
	Hilfe = 0;
	Satz = INDEX_NONE;
	bLichtGesagt = bMitangepackt = false;
	bErstesMal = true;
}

// ---------------------------------------------------------------- Spielen

bool AIguWaschraum::IstImRaum(const AIguKoerper& Koerper) const
{
	const FVector Ort = Koerper.GetActorLocation() / 100.0 - Mitte;
	return FMath::Abs(Ort.X) < HalbLang && FMath::Abs(Ort.Y) < HalbBreit && Ort.Z < Hoch;
}

bool AIguWaschraum::KannBenutzen(const AIguKoerper& Koerper) const
{
	return IstImRaum(Koerper) && FVector::Dist2D(Koerper.GetActorLocation(), KastenOrt()) <= BenutzenNah * 100.0;
}

void AIguWaschraum::Benutze(AIguKoerper& Koerper)
{
	if (!bNah && !KannBenutzen(Koerper))
	{
		return;
	}
	bNah = !bNah;
	if (!bNah)
	{
		LasseLos();
	}
	Koerper.HalteFest(bNah);
	Koerper.SetActorHiddenInGame(bNah);
	if (APlayerController* Spieler = Cast<APlayerController>(Koerper.GetController()))
	{
		Spieler->SetViewTargetWithBlend(bNah ? static_cast<AActor*>(this) : &Koerper, 0.45f, VTBlend_Cubic);
		Spieler->bShowMouseCursor = bNah;
		if (bNah)
		{
			FInputModeGameAndUI Art;
			Art.SetHideCursorDuringCapture(false);
			Spieler->SetInputMode(Art);
		}
		else
		{
			Spieler->SetInputMode(FInputModeGameOnly());
			// Man kommt mit Blick auf den Spiegel heraus, sobald es hell ist. Wer mit R oder L ganz weggeht, behält den Blick von dort.
			if (IstImRaum(Koerper))
			{
				Spieler->SetControlRotation(FRotator(-4.0, Kreis.IstGeschlossen() ? -90.0 : 90.0, 0.0));
			}
		}
	}
	if (bNah && bErstesMal)
	{
		bErstesMal = false;
		Sage(0, 6.0);
	}
}

void AIguWaschraum::DrahtPunkte(int32 Draht, FVector2D (&Punkte)[Glieder + 1]) const
{
	const FVector2D Von = Enden[Draht][0];
	const FVector2D Nach = Enden[Draht][1];
	// Was der Draht länger ist als die Strecke, hängt durch.
	const double Durchhang = FMath::Min(0.28 * FMath::Sqrt(FMath::Max(0.0, DrahtLang * DrahtLang - (Nach - Von).SizeSquared())), 6.5);
	for (int32 I = 0; I <= Glieder; ++I)
	{
		const double T = static_cast<double>(I) / Glieder;
		Punkte[I] = FMath::Lerp(Von, Nach, T) - FVector2D(0.0, 4.0 * Durchhang * T * (1.0 - T));
	}
}

bool AIguWaschraum::Greife(const FVector2D& Punkt)
{
	if (!bNah || HandDraht != INDEX_NONE)
	{
		return false;
	}
	double Naechste = GreifNah;
	for (int32 D = 0; D < DrahtZahl; ++D)
	{
		FVector2D Punkte[Glieder + 1];
		DrahtPunkte(D, Punkte);
		for (int32 I = 0; I < Glieder; ++I)
		{
			const FVector Auf = FMath::ClosestPointOnSegment(FVector(Punkt, 0.0), FVector(Punkte[I], 0.0), FVector(Punkte[I + 1], 0.0));
			const double Weit = FVector2D::Distance(Punkt, FVector2D(Auf));
			if (Weit < Naechste)
			{
				Naechste = Weit;
				HandDraht = D;
				HandEnde = I < Glieder / 2 ? 0 : 1;
			}
		}
	}
	if (HandDraht == INDEX_NONE)
	{
		return false;
	}
	Kreis.Stecke(HandDraht, HandEnde, EIguKlemme::Lose);
	Kreis.Rechne(0.0);
	Fuehre(Punkt);
	return true;
}

void AIguWaschraum::Fuehre(const FVector2D& Punkt)
{
	if (HandDraht == INDEX_NONE)
	{
		return;
	}
	// Der Draht ist nur 30 cm lang, und aus dem Kasten kommt er nicht heraus.
	const FVector2D Fest = Enden[HandDraht][1 - HandEnde];
	const FVector2D ImKasten(FMath::Clamp(Punkt.X, -18.5, 18.5), FMath::Clamp(Punkt.Y, -13.5, 13.5));
	Enden[HandDraht][HandEnde] = Fest + (ImKasten - Fest).GetClampedToMaxSize(DrahtLang - 0.5);
}

void AIguWaschraum::LasseLos()
{
	if (HandDraht == INDEX_NONE)
	{
		return;
	}
	FVector2D& Ende = Enden[HandDraht][HandEnde];
	EIguKlemme Ziel = EIguKlemme::Lose;
	double Naechste = Einrasten;
	for (int32 I = 0; I < IguKlemmenZahl; ++I)
	{
		const EIguKlemme Klemme = static_cast<EIguKlemme>(I);
		const double Weit = FVector2D::Distance(Ende, KlemmenOrt(Klemme));
		if (Weit <= Naechste && Kreis.Belegt(Klemme) < 2)
		{
			Naechste = Weit;
			Ziel = Klemme;
		}
	}
	if (Ziel != EIguKlemme::Lose && Kreis.Stecke(HandDraht, HandEnde, Ziel))
	{
		Ende = KlemmenOrt(Ziel);
		LetzterDraht = HandDraht;
		LetztesEnde = HandEnde;
		// Wer etwas versucht, bekommt neue Zeit.
		StockZeit = 0.0;
		Hilfe = 0;
		bMitangepackt = false;
	}
	else
	{
		Ende = Ablage[HandDraht][HandEnde];
	}
	HandDraht = INDEX_NONE;
	Kreis.Rechne(0.0);
}

void AIguWaschraum::Sage(int32 Nummer, double Dauer)
{
	Satz = Nummer;
	SatzRest = Dauer;
}

FString AIguWaschraum::Untertitel() const
{
	return SatzRest > 0.0 && Texte.IsValidIndex(Satz) ? Texte[Satz] : FString();
}

bool AIguWaschraum::ZeigeBenutzen() const
{
	const APlayerController* Spieler = GetWorld()->GetFirstPlayerController();
	const AIguKoerper* Koerper = Spieler ? Cast<AIguKoerper>(Spieler->GetPawn()) : nullptr;
	return Koerper && !bNah && (KannBenutzen(*Koerper) || (Hilfe >= 2 && IstImRaum(*Koerper)));
}

bool AIguWaschraum::MausImKasten(FVector2D& Punkt) const
{
	const APlayerController* Spieler = GetWorld()->GetFirstPlayerController();
	FVector Ort;
	FVector Richtung;
	if (!Spieler || !Spieler->DeprojectMousePositionToWorld(Ort, Richtung) || Richtung.Y < 0.01)
	{
		return false;
	}
	const FVector Treffer = Ort + Richtung * ((KastenOrt().Y - DrahtTiefe - Ort.Y) / Richtung.Y);
	Punkt = FVector2D(KastenOrt().X - Treffer.X, Treffer.Z - KastenOrt().Z);
	return true;
}

bool AIguWaschraum::FindeLoesung(FIguDraht (&Ziel)[DrahtZahl]) const
{
	double Wenigste = 1e9;
	constexpr int32 Alle = 5 * 5 * 5 * 5;
	for (int32 Nummer = 0; Nummer < Alle; ++Nummer)
	{
		FIguStromkreis Probe = Kreis;
		double Muehe = 0.0;
		int32 Rest = Nummer;
		for (int32 D = 0; D < DrahtZahl; ++D)
		{
			for (int32 E = 0; E < 2; ++E, Rest /= 5)
			{
				const EIguKlemme Neu = static_cast<EIguKlemme>(Rest % 5);
				const EIguKlemme Alt = Kreis.Draehte[D].Ende[E];
				Probe.Draehte[D].Ende[E] = Neu;
				// Lieber ein loses Ende stecken als ein gestecktes wieder abziehen.
				Muehe += Neu == Alt ? 0.0 : Alt == EIguKlemme::Lose ? 1.0 : 1.5;
			}
		}
		bool bPasst = true;
		for (int32 I = 0; I < IguKlemmenZahl; ++I)
		{
			bPasst &= Probe.Belegt(static_cast<EIguKlemme>(I)) <= 2;
		}
		Probe.Rechne(0.0);
		if (bPasst && Probe.IstGeschlossen() && Muehe < Wenigste)
		{
			Wenigste = Muehe;
			for (int32 D = 0; D < DrahtZahl; ++D)
			{
				Ziel[D] = Probe.Draehte[D];
			}
		}
	}
	return Wenigste < 1e9;
}

void AIguWaschraum::Helfe(float Zeit, AIguKoerper* Koerper)
{
	const bool bDrin = Koerper && IstImRaum(*Koerper);
	if (!bHilfen || !bDrin || Kreis.IstGeschlossen())
	{
		Hilfe = 0;
		if (!bDrin)
		{
			// Wer den Raum verlässt, fängt beim nächsten Mal von vorn an zu suchen.
			SuchZeit = ZiehRest = 0.0;
		}
		return;
	}
	double& Uhr = bNah ? StockZeit : SuchZeit;
	Uhr += Zeit;
	const int32 Vorher = Hilfe;
	Hilfe = Uhr >= HilfeNach[2] ? 3 : Uhr >= HilfeNach[1] ? 2 : Uhr >= HilfeNach[0] ? 1 : 0;
	if (bNah)
	{
		if (Hilfe == 1 && Vorher < 1)
		{
			Sage(1, 6.0);
		}
		if (Hilfe == 3 && !bMitangepackt && HandDraht == INDEX_NONE)
		{
			// Jemand packt mit an: steckt alles bis auf das letzte Ende und hält dieses neben die richtige Klemme.
			FIguDraht Ziel[DrahtZahl];
			if (FindeLoesung(Ziel))
			{
				bMitangepackt = true;
				int32 LetzterD = INDEX_NONE;
				int32 LetzterE = 0;
				for (int32 D = 0; D < DrahtZahl; ++D)
				{
					for (int32 E = 0; E < 2; ++E)
					{
						if (Kreis.Draehte[D].Ende[E] == Ziel[D].Ende[E])
						{
							continue;
						}
						Kreis.Stecke(D, E, EIguKlemme::Lose);
						if (LetzterD != INDEX_NONE)
						{
							Kreis.Stecke(LetzterD, LetzterE, Ziel[LetzterD].Ende[LetzterE]);
							Enden[LetzterD][LetzterE] = KlemmenOrt(Ziel[LetzterD].Ende[LetzterE]);
						}
						LetzterD = D;
						LetzterE = E;
					}
				}
				const EIguKlemme Klemme = LetzterD == INDEX_NONE ? EIguKlemme::Lose : Ziel[LetzterD].Ende[LetzterE];
				if (Klemme != EIguKlemme::Lose)
				{
					Enden[LetzterD][LetzterE] = KlemmenOrt(Klemme) + FVector2D(0.0, HinhaltenCm);
				}
				Kreis.Rechne(0.0);
			}
		}
		return;
	}
	if (Hilfe >= 1)
	{
		// Er klopft an den Kasten, alle vier Sekunden wieder.
		Klopfen = Klopfen > 0.0 ? Klopfen - Zeit : 4.0;
	}
	// Der Blick wird einmal kurz hingezogen. Danach gehört die Kamera wieder dem Spieler.
	ZiehRest = Hilfe == 3 && Vorher < 3 ? 2.5 : FMath::Max(0.0, ZiehRest - Zeit);
	if (ZiehRest > 0.0)
	{
		AController* Spieler = Koerper->GetController();
		const FVector Hin = KastenOrt() - (Koerper->GetActorLocation() + FVector(0.0, 0.0, 45.0));
		Spieler->SetControlRotation(FMath::RInterpTo(Spieler->GetControlRotation(), Hin.Rotation(), Zeit, 1.1f));
	}
}

void AIguWaschraum::Tick(float Zeit)
{
	Super::Tick(Zeit);
	APlayerController* Spieler = GetWorld()->GetFirstPlayerController();
	AIguKoerper* Koerper = Spieler ? Cast<AIguKoerper>(Spieler->GetPawn()) : nullptr;
	if (bNah && Koerper && (!IstImRaum(*Koerper) || Spieler->IsInputKeyDown(EKeys::S) || Spieler->IsInputKeyDown(EKeys::Down)))
	{
		Benutze(*Koerper);
	}
	if (bNah && Spieler)
	{
		FVector2D Punkt;
		const bool bMaus = Spieler->IsInputKeyDown(EKeys::LeftMouseButton);
		if (bMaus && MausImKasten(Punkt))
		{
			if (!bMausWar)
			{
				Greife(Punkt);
			}
			Fuehre(Punkt);
		}
		if (!bMaus && bMausWar)
		{
			LasseLos();
		}
		bMausWar = bMaus;
	}

	SatzRest = FMath::Max(0.0, SatzRest - Zeit);
	Kreis.Rechne(Zeit);

	// Kurzschluss: Der Draht glüht, nach einer Sekunde springt das zuletzt gesteckte Ende ab.
	if (Kreis.bKurzschluss)
	{
		if (KurzZeit == 0.0)
		{
			Sage(2, 5.0);
		}
		KurzZeit += Zeit;
		if (KurzZeit >= SpringtNach && bDrahtSpringtAb)
		{
			int32 D = LetzterDraht;
			int32 E = LetztesEnde;
			if (D == INDEX_NONE || !Kreis.IstImKurzschluss(D) || Kreis.Draehte[D].Ende[E] == EIguKlemme::Lose)
			{
				D = Kreis.IstImKurzschluss(0) ? 0 : 1;
				E = 1;
			}
			Kreis.Stecke(D, E, EIguKlemme::Lose);
			Enden[D][E] = Ablage[D][E];
			LetzterDraht = INDEX_NONE;
			KurzZeit = 0.0;
			Kreis.Rechne(0.0);
		}
	}
	else
	{
		KurzZeit = 0.0;
	}

	LichtZeit = Kreis.IstGeschlossen() ? LichtZeit + Zeit : 0.0;
	if (LichtZeit >= 1.0 && !bLichtGesagt)
	{
		bLichtGesagt = true;
		Sage(3, 7.0);
	}
	Helfe(Zeit, Koerper);
	// Auf der Teststrecke sieht ihn niemand, da kostet er auch nichts.
	if (!Koerper || FVector::Dist2D(Koerper->GetActorLocation(), KastenOrt()) < 2000.0)
	{
		Zeichne();
	}
}

void AIguWaschraum::Zeichne()
{
	// Lämpchen: erst rot, dann warm gelb. Die Helligkeit wächst viel schneller als die Wärme.
	const float Hell = static_cast<float>(FMath::Pow(Kreis.Faden, 4.0));
	const FLinearColor Glut = FMath::Lerp(FLinearColor(1.f, 0.10f, 0.01f), FLinearColor(1.f, 0.66f, 0.30f), static_cast<float>(FMath::SmoothStep(0.3, 1.0, Kreis.Faden)));
	LampenLicht->SetIntensity(LampeCandela * Hell);
	LampenLicht->SetLightColor(Glut);
	FadenStoff->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.03f, 0.028f, 0.025f) + Glut * (6.f * Hell));

	const double Uhr = GetWorld()->GetTimeSeconds();
	// Durch die Tür fällt ein wenig Licht auf den Kasten. Plus, Minus und das lose Ende muss man auch im Dunkeln erkennen.
	KastenLicht->SetIntensity(0.22f + 1.0f * Hell);
	KastenLicht->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.82f, 0.6f), Glut, FMath::Min(1.f, 3.f * Hell)));
	for (int32 I = 0; I < IguKlemmenZahl; ++I)
	{
		const bool bSchimmert = bNah && Hilfe >= 2 && Kreis.Belegt(static_cast<EIguKlemme>(I)) == 0;
		KlemmenGlut[I]->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.75f, 0.55f, 0.16f) * (0.5f + 0.3f * static_cast<float>(FMath::Sin(4.0 * Uhr))));
		KlemmenTeile[I]->SetMaterial(0, bSchimmert ? KlemmenGlut[I] : KlemmenStoff[I]);
	}

	const FVector Grund = Mitte * 100.0;
	float Glueht = 0.f;
	for (int32 D = 0; D < DrahtZahl; ++D)
	{
		const float Heiss = Kreis.IstImKurzschluss(D) ? static_cast<float>(FMath::Clamp(KurzZeit / SpringtNach, 0.0, 1.0)) : 0.f;
		Glueht = FMath::Max(Glueht, Heiss);
		DrahtGlut[D]->SetVectorParameterValue(TEXT("Color"), FLinearColor(3.f, 0.5f, 0.05f) * Heiss);
		FVector2D Punkte[Glieder + 1];
		DrahtPunkte(D, Punkte);
		for (int32 I = 0; I < Glieder; ++I)
		{
			const FVector Von = InWelt(Punkte[I], DrahtTiefe) - Grund;
			const FVector Nach = InWelt(Punkte[I + 1], DrahtTiefe) - Grund;
			UStaticMeshComponent* Glied = DrahtTeile[D * Glieder + I];
			Glied->SetMaterial(0, Heiss > 0.05f ? DrahtGlut[D] : DrahtStoff[D]);
			Glied->SetRelativeLocationAndRotation((Von + Nach) * 0.5, FRotationMatrix::MakeFromZ(Nach - Von).Rotator());
			Glied->SetRelativeScale3D(FVector(0.0035, 0.0035, FMath::Max((Nach - Von).Size(), 0.05) / 100.0 * 1.06));
		}
		DrahtSpitzen[D * 2]->SetRelativeLocation(InWelt(Punkte[0], DrahtTiefe) - Grund);
		DrahtSpitzen[D * 2 + 1]->SetRelativeLocation(InWelt(Punkte[Glieder], DrahtTiefe) - Grund);
	}
	DrahtLicht->SetIntensity(0.25f * Glueht);
	DrahtLicht->SetLightColor(FLinearColor(1.f, 0.25f, 0.05f));
	DrahtLicht->SetRelativeLocation(InWelt(FVector2D(0.0, -3.0), 10.0) - Grund);

	FVector2D Maus;
	const bool bHand = bNah && (HandDraht != INDEX_NONE || MausImKasten(Maus));
	Hand->SetVisibility(bHand);
	if (bHand)
	{
		const FVector2D Ort = HandDraht != INDEX_NONE ? Enden[HandDraht][HandEnde] : Maus;
		Hand->SetRelativeLocation(InWelt(Ort - FVector2D(0.0, 1.6), DrahtTiefe + 2.5) - Grund);
	}

	// In der Tür lehnen, zum Klopfen und Anpacken an den Kasten kommen.
	const bool bAmKasten = Hilfe == 3 || (!bNah && Hilfe >= 1);
	const double Schlag = !bNah && Hilfe >= 1 && Klopfen > 3.2 ? 0.02 * FMath::Abs(FMath::Sin(20.0 * Klopfen)) : 0.0;
	const FVector Wo = bAmKasten ? FVector(Kasten.X - 0.55, HalbBreit - 0.25 + Schlag, 0.925) : FVector(-HalbLang - Wand - 0.2, 0.47, 0.925);
	Begleiter->SetRelativeLocation(FMath::VInterpTo(Begleiter->GetRelativeLocation(), Wo * 100.0, GetWorld()->GetDeltaSeconds(), 5.f));
}
