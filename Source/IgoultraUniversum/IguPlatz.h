// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IguPlatz.generated.h"

class UDirectionalLightComponent;
class UMaterialInterface;
class UPostProcessComponent;
class USkyAtmosphereComponent;
class USkyLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Der graue Platz. Boden, Sonne und Himmel kommen aus dem Code, darum braucht er keine Kartendatei. */
UCLASS(Config = Game)
class IGOULTRAUNIVERSUM_API AIguPlatz : public AActor
{
	GENERATED_BODY()

public:
	AIguPlatz();

	/** Kantenlänge des Bodens in Metern. So groß, dass seine Kante am Horizont nicht mehr auffällt. */
	UPROPERTY(Config, EditAnywhere, Category = "IGU")
	float KanteMeter = 2000.f;

	/** Abstand der Linien am Boden in Metern. Daran sieht man Tempo und Strecke. */
	UPROPERTY(Config, EditAnywhere, Category = "IGU", meta = (ClampMin = "1"))
	float RasterMeter = 5.f;

	/** So weit reichen die Linien von der Mitte aus, in Metern. */
	UPROPERTY(Config, EditAnywhere, Category = "IGU")
	float RasterReichweite = 100.f;

	/** Aus: Der Boden trägt nichts mehr. Damit zeigen wir, dass der Test rot werden kann. */
	UPROPERTY(Config, EditAnywhere, Category = "IGU")
	bool bBodenTraegt = true;

	/** Oberkante des Bodens in Weltkoordinaten. */
	double BodenHoehe() const;

	/** Hier steht die Figur beim Start, Füße auf dem Boden. */
	FTransform StartOrt() const;

protected:
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;

private:
	void StreueFlecken();
	void ZieheLinie(const FVector& Mitte, const FVector& MasseCm, UMaterialInterface* Farbe);

	UPROPERTY() TObjectPtr<UStaticMesh> WuerfelNetz;
	UPROPERTY(VisibleAnywhere, Category = "IGU") TObjectPtr<UStaticMeshComponent> Boden;
	UPROPERTY(VisibleAnywhere, Category = "IGU") TObjectPtr<UDirectionalLightComponent> Sonne;
	UPROPERTY(VisibleAnywhere, Category = "IGU") TObjectPtr<USkyAtmosphereComponent> Luft;
	UPROPERTY(VisibleAnywhere, Category = "IGU") TObjectPtr<USkyLightComponent> Himmel;
	UPROPERTY(VisibleAnywhere, Category = "IGU") TObjectPtr<UPostProcessComponent> Belichtung;
};
