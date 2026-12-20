// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguTeststrecke.h"

#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AIguTeststrecke::AIguTeststrecke()
{
	PrimaryActorTick.bCanEverTick = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> WuerfelNetz(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GrauStoff(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Wuerfel = WuerfelNetz.Object;
	Grau = GrauStoff.Object;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Wurzel")));
}

double AIguTeststrecke::RampeLaenge()
{
	return PodestHoehe / FMath::Tan(FMath::DegreesToRadians(RampeGrad));
}

void AIguTeststrecke::BeginPlay()
{
	Super::BeginPlay();
	if (!bAufgebaut)
	{
		return;
	}

	UMaterialInstanceDynamic* Beton = Farbton(FLinearColor(0.28f, 0.28f, 0.28f));
	UMaterialInstanceDynamic* Dunkel = Farbton(FLinearColor(0.07f, 0.07f, 0.08f));
	UMaterialInstanceDynamic* Signal = Farbton(FLinearColor(0.75f, 0.22f, 0.03f));

	// 100 m gerade: alle 10 m ein Paar niedrige Steine, am Ziel ein Tor.
	for (double X = 10.0; X < GeradeLaenge; X += 10.0)
	{
		for (const double Seite : {-2.5, 2.5})
		{
			Quader(FVector(X, Seite, 0.15), FVector(0.3, 0.3, 0.3), 0.0, Dunkel);
		}
	}
	for (const double Seite : {-2.5, 2.5})
	{
		Quader(FVector(GeradeLaenge, Seite, 1.5), FVector(0.3, 0.3, 3.0), 0.0, Signal);
	}
	Quader(FVector(GeradeLaenge, 0.0, 3.1), FVector(0.3, 5.3, 0.3), 0.0, Signal);

	for (int32 Nr = 0; Nr < SlalomStangen; ++Nr)
	{
		Quader(FVector(SlalomX + Nr * SlalomAbstand, SlalomY, 1.0), FVector(SlalomDicke, SlalomDicke, 2.0), 0.0, Signal);
	}

	// Rampe: ein dickes Brett, dessen Oberseite genau von 0 auf Podesthöhe steigt.
	const double Winkel = FMath::DegreesToRadians(RampeGrad);
	const double Brett = 0.3;
	const double Schraege = PodestHoehe / FMath::Sin(Winkel);
	const FVector Oben(RampeX + RampeLaenge() * 0.5, RampeY, PodestHoehe * 0.5);
	Quader(Oben + FVector(FMath::Sin(Winkel), 0.0, -FMath::Cos(Winkel)) * Brett * 0.5, FVector(Schraege, RampeBreite, Brett), RampeGrad, Beton);
	const double PodestX = RampeX + RampeLaenge();
	Quader(FVector(PodestX + PodestLaenge * 0.5, RampeY, PodestHoehe * 0.5), FVector(PodestLaenge, RampeBreite, PodestHoehe), 0.0, Beton);
	for (int32 Nr = 1; Nr < TreppeStufen; ++Nr)
	{
		const double Hoehe = PodestHoehe - Nr * StufeHoehe;
		const double X = PodestX + PodestLaenge + (Nr - 0.5) * StufeTiefe;
		Quader(FVector(X, RampeY, Hoehe * 0.5), FVector(StufeTiefe, RampeBreite, Hoehe), 0.0, Nr % 2 ? Dunkel : Beton);
	}

	// Lücke: flache Rampe hoch, Anlauf, Loch, Landung. Daneben geht es ebenerdig zurück.
	const double Aufgang = 4.0;
	const double Neigung = FMath::RadiansToDegrees(FMath::Atan2(LueckeHoehe, Aufgang));
	const double Auf = FMath::DegreesToRadians(Neigung);
	const FVector Mitte(LueckeX - Aufgang * 0.5, LueckeY, LueckeHoehe * 0.5);
	Quader(Mitte + FVector(FMath::Sin(Auf), 0.0, -FMath::Cos(Auf)) * Brett * 0.5, FVector(FMath::Sqrt(Aufgang * Aufgang + LueckeHoehe * LueckeHoehe), 4.0, Brett), Neigung, Beton);
	Quader(FVector(LueckeX + LueckeAnlauf * 0.5, LueckeY, LueckeHoehe * 0.5), FVector(LueckeAnlauf, 4.0, LueckeHoehe), 0.0, Beton);
	const double Druben = LueckeX + LueckeAnlauf + LueckeWeite;
	Quader(FVector(Druben + LueckeLandung * 0.5, LueckeY, LueckeHoehe * 0.5), FVector(LueckeLandung, 4.0, LueckeHoehe), 0.0, Beton);
	// Die Absprungkante ist farbig, damit man sie im Sprint sieht.
	Quader(FVector(LueckeX + LueckeAnlauf - 0.15, LueckeY, LueckeHoehe + 0.005), FVector(0.3, 4.0, 0.01), 0.0, Signal);
}

void AIguTeststrecke::Quader(const FVector& Mitte, const FVector& Masse, double Neigung, UMaterialInterface* Farbe)
{
	UStaticMeshComponent* Teil = NewObject<UStaticMeshComponent>(this);
	Teil->SetStaticMesh(Wuerfel);
	Teil->SetMaterial(0, Farbe);
	Teil->SetMobility(EComponentMobility::Movable);
	Teil->SetCollisionProfileName(TEXT("BlockAll"));
	Teil->SetupAttachment(GetRootComponent());
	Teil->SetRelativeLocationAndRotation(Mitte * 100.0, FRotator(Neigung, 0.0, 0.0));
	Teil->SetRelativeScale3D(Masse);
	Teil->RegisterComponent();
}

UMaterialInstanceDynamic* AIguTeststrecke::Farbton(const FLinearColor& Farbe)
{
	UMaterialInstanceDynamic* Stoff = UMaterialInstanceDynamic::Create(Grau, this);
	Stoff->SetVectorParameterValue(TEXT("Color"), Farbe);
	return Stoff;
}
