// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguPlatz.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** Der Würfel der Engine hat 100 cm Kante und seinen Nullpunkt in der Mitte. */
	constexpr float WuerfelKante = 100.f;
	constexpr float BodenDicke = 100.f;
	/** Belichtung in EV100, passend zur Sonne unten. */
	constexpr float HelligkeitEv = 0.5f;
}

AIguPlatz::AIguPlatz()
{
	PrimaryActorTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Wuerfel(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Grau(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	WuerfelNetz = Wuerfel.Object;

	Boden = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Boden"));
	Boden->SetStaticMesh(Wuerfel.Object);
	Boden->SetMaterial(0, Grau.Object);
	Boden->SetMobility(EComponentMobility::Movable);
	SetRootComponent(Boden);

	Sonne = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sonne"));
	Sonne->SetupAttachment(Boden);
	Sonne->SetMobility(EComponentMobility::Movable);
	Sonne->SetUsingAbsoluteRotation(true);
	Sonne->SetRelativeRotation(FRotator(-42.f, 35.f, 0.f));
	Sonne->SetIntensity(6.f);

	Luft = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Luft"));
	Luft->SetupAttachment(Boden);

	Himmel = CreateDefaultSubobject<USkyLightComponent>(TEXT("Himmel"));
	Himmel->SetupAttachment(Boden);
	Himmel->SetMobility(EComponentMobility::Movable);
	Himmel->bRealTimeCapture = true;

	// Feste Belichtung, damit Bilder von zwei Tagen vergleichbar bleiben.
	Belichtung = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Belichtung"));
	Belichtung->SetupAttachment(Boden);
	Belichtung->bUnbound = true;
	Belichtung->Settings.bOverride_AutoExposureMinBrightness = true;
	Belichtung->Settings.AutoExposureMinBrightness = HelligkeitEv;
	Belichtung->Settings.bOverride_AutoExposureMaxBrightness = true;
	Belichtung->Settings.AutoExposureMaxBrightness = HelligkeitEv;
	Belichtung->Settings.bOverride_MotionBlurAmount = true;
	// Unscharf wird nur, was sich bewegt. Im Stand sind Bilder weiter vergleichbar.
	Belichtung->Settings.MotionBlurAmount = 0.45f;
	Belichtung->Settings.bOverride_MotionBlurMax = true;
	Belichtung->Settings.MotionBlurMax = 3.f;
}

void AIguPlatz::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	const float Kante = KanteMeter * 100.f / WuerfelKante;
	Boden->SetWorldScale3D(FVector(Kante, Kante, BodenDicke / WuerfelKante));
	Boden->SetWorldLocation(FVector(0.0, 0.0, -BodenDicke * 0.5));
	Boden->SetCollisionProfileName(bBodenTraegt ? TEXT("BlockAll") : TEXT("NoCollision"));
}

void AIguPlatz::BeginPlay()
{
	Super::BeginPlay();

	UMaterialInterface* Grau = Boden->GetMaterial(0);
	UMaterialInstanceDynamic* Beton = UMaterialInstanceDynamic::Create(Grau, this);
	Beton->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.16f, 0.16f));
	Boden->SetMaterial(0, Beton);
	UMaterialInstanceDynamic* Strich = UMaterialInstanceDynamic::Create(Grau, this);
	Strich->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.42f, 0.42f, 0.42f));

	const int32 Anzahl = FMath::FloorToInt32(RasterReichweite / FMath::Max(RasterMeter, 1.f));
	const double Laenge = 2.0 * Anzahl * RasterMeter * 100.0;
	for (int32 Nr = -Anzahl; Nr <= Anzahl; ++Nr)
	{
		const double Ort = Nr * RasterMeter * 100.0;
		const double Breite = Nr == 0 ? 12.0 : 7.0;
		ZieheLinie(FVector(Ort, 0.0, BodenHoehe()), FVector(Breite, Laenge, 0.8), Strich);
		ZieheLinie(FVector(0.0, Ort, BodenHoehe()), FVector(Laenge, Breite, 0.8), Strich);
	}
	StreueFlecken();
}

void AIguPlatz::StreueFlecken()
{
	// Auf einer glatten Fläche spürt man kein Tempo. Flecken im Beton ziehen vorbei. Immer dieselben, damit Bilder vergleichbar bleiben.
	FRandomStream Zufall(2037);
	UMaterialInstanceDynamic* Toene[3];
	const float Grau[3] = {0.11f, 0.20f, 0.24f};
	for (int32 I = 0; I < 3; ++I)
	{
		Toene[I] = UMaterialInstanceDynamic::Create(Boden->GetMaterial(0), this);
		Toene[I]->SetVectorParameterValue(TEXT("Color"), FLinearColor(Grau[I], Grau[I], Grau[I]));
	}
	UMaterialInstanceDynamic* Stein = UMaterialInstanceDynamic::Create(Boden->GetMaterial(0), this);
	Stein->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.05f, 0.05f, 0.055f));
	for (double X = 250.0; X < 9900.0; X += 250.0)
	{
		for (const double Seite : {-190.0, 190.0})
		{
			ZieheLinie(FVector(X, Seite, BodenHoehe()), FVector(70.0, 12.0, 8.0), Stein);
		}
	}
	for (int32 Nr = 0; Nr < 420; ++Nr)
	{
		const FVector Mitte(Zufall.FRandRange(-1500.f, 11000.f), Zufall.FRandRange(-3200.f, 2800.f), BodenHoehe());
		const FVector Masse(Zufall.FRandRange(12.f, 110.f), Zufall.FRandRange(8.f, 45.f), 0.2f + 0.15f * (Nr % 3));
		ZieheLinie(Mitte, Masse, Toene[Nr % 3]);
	}
}

void AIguPlatz::ZieheLinie(const FVector& Mitte, const FVector& MasseCm, UMaterialInterface* Farbe)
{
	UStaticMeshComponent* Linie = NewObject<UStaticMeshComponent>(this);
	Linie->SetStaticMesh(WuerfelNetz);
	Linie->SetMaterial(0, Farbe);
	Linie->SetMobility(EComponentMobility::Movable);
	Linie->SetCollisionProfileName(TEXT("NoCollision"));
	Linie->SetCastShadow(false);
	Linie->SetupAttachment(Boden);
	Linie->SetUsingAbsoluteLocation(true);
	Linie->SetUsingAbsoluteRotation(true);
	Linie->SetUsingAbsoluteScale(true);
	Linie->SetRelativeLocation(Mitte);
	Linie->SetRelativeScale3D(MasseCm / WuerfelKante);
	Linie->RegisterComponent();
}

double AIguPlatz::BodenHoehe() const
{
	return Boden->Bounds.Origin.Z + Boden->Bounds.BoxExtent.Z;
}

FTransform AIguPlatz::StartOrt() const
{
	return FTransform(FRotator::ZeroRotator, FVector(0.0, 0.0, BodenHoehe()));
}
