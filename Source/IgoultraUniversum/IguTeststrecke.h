// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IguTeststrecke.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;

/**
 * Die Strecke zum Rennen: 100 m gerade, Slalom, Rampe mit 20 Grad, Treppe und Lücke.
 * Alles in Metern vom Start aus. X zeigt nach vorn, Y nach rechts.
 */
UCLASS(Config = Game)
class IGOULTRAUNIVERSUM_API AIguTeststrecke : public AActor
{
	GENERATED_BODY()

public:
	AIguTeststrecke();

	/** Aus: Die Strecke fehlt. Damit zeigen wir, dass die Tests rot werden können. */
	UPROPERTY(Config, EditAnywhere, Category = "IGU")
	bool bAufgebaut = true;

	/** Dicke der Slalomstangen in m. Sehr dick heißt: Er bleibt hängen. Damit zeigen wir, dass der Slalomtest es merkt. */
	UPROPERTY(Config, EditAnywhere, Category = "IGU")
	double SlalomDicke = 0.15;

	static constexpr double GeradeLaenge = 100.0;

	static constexpr double SlalomY = 15.0;
	static constexpr double SlalomX = 10.0;
	static constexpr double SlalomAbstand = 6.0;
	static constexpr int32 SlalomStangen = 8;

	/** Rampe hoch, Podest, Treppe runter. */
	static constexpr double RampeY = -12.0;
	static constexpr double RampeX = 10.0;
	static constexpr double RampeGrad = 20.0;
	static constexpr double RampeBreite = 4.0;
	static constexpr int32 TreppeStufen = 12;
	static constexpr double StufeHoehe = 0.17;
	static constexpr double StufeTiefe = 0.29;
	static constexpr double PodestHoehe = TreppeStufen * StufeHoehe;
	static constexpr double PodestLaenge = 4.0;
	static double RampeLaenge();

	/** Zwei Podeste mit einer Lücke. Im Lauf reicht der Sprung nicht, im Sprint schon. */
	static constexpr double LueckeY = -24.0;
	static constexpr double LueckeX = 10.0;
	static constexpr double LueckeHoehe = 1.0;
	static constexpr double LueckeAnlauf = 16.0;
	static constexpr double LueckeWeite = 3.8;
	static constexpr double LueckeLandung = 12.0;

protected:
	virtual void BeginPlay() override;

private:
	/** Quader in Metern: Mitte, Maße, Neigung nach oben in Grad. */
	void Quader(const FVector& Mitte, const FVector& Masse, double Neigung, UMaterialInterface* Farbe);
	UMaterialInstanceDynamic* Farbton(const FLinearColor& Farbe);

	UPROPERTY() TObjectPtr<UStaticMesh> Wuerfel;
	UPROPERTY() TObjectPtr<UMaterialInterface> Grau;
};
