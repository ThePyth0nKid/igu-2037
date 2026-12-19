// IGU 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "IguBewegung.h"
#include "IguKoerper.generated.h"

class UCameraComponent;
class UInputAction;
class UInputMappingContext;
class USpringArmComponent;
class UStaticMeshComponent;
struct FInputActionValue;

/** Der Körper, den man spielt. Kennt nur die Nummer der Figur. Fehlt ihr Netz, steht ein Klotz da. */
UCLASS(Config = Game)
class IGOULTRAUNIVERSUM_API AIguKoerper : public ACharacter
{
	GENERATED_BODY()

public:
	AIguKoerper();

	/** Nummer der Figur aus dem Register. */
	UPROPERTY(Config, EditAnywhere, Category = "IGU")
	FName FigurNummer;

	/** Netz der Figur. Leer oder nicht vorhanden heißt: Klotz. */
	UPROPERTY(Config, EditAnywhere, Category = "IGU")
	FSoftObjectPath FigurNetz;

	/** Aus: Fehlt das Netz, sieht man gar nichts statt eines Klotzes. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bKlotzZeigen = true;

	/** Aus: Keine Taste ist belegt. Nur, um zu zeigen, dass der Test es merkt. */
	UPROPERTY(Config)
	bool bTastenBelegt = true;

	/** Setzt das Netz. Gibt false zurück und zeigt den Klotz, wenn es fehlt. */
	bool ZieheFigurAn(const FSoftObjectPath& Netz);

	bool IstKlotz() const;

	/** Ist die Figur oder der Klotz zu sehen? */
	bool IstSichtbar() const;

	/** Höhe der Füße in Weltkoordinaten. */
	double FussHoehe() const;

	/** Unterkante des sichtbaren Körpers in Ruhe, in Weltkoordinaten. Die Kapsel schwebt immer rund 2 cm, das Netz darf es nicht. */
	double SohlenHoehe() const;

	/** Höhe des sichtbaren Körpers in cm, so wie er in der Welt steht. Liegt er oder ist er verkleinert, sieht man es hier. */
	double KoerperHoehe() const;

	/** Stellt ihn mit den Füßen an einen Ort, ohne Schwung, Blick und Kamera in eine Richtung. */
	void SetzeAn(const FVector& Fuesse, double Gier);

	/** Liest die Tabelle neu und übernimmt alle Werte sofort. */
	void LadeBewegung();
	const FIguBewegung& Werte() const { return Bewegung; }

	/** Kam die Tabelle wirklich aus der Datei? Sonst gelten die Vorgaben im Code. */
	bool IstTabelleGelesen() const { return bTabelleGelesen; }

	/** Höhe der Kamera gegenüber der Kapsel in cm und Neigung zur Seite in Grad. Kommt vom Laufbild: Stufen, Schritte, Kurven. */
	void SetzeKameraAusgleich(double Hoehe, double Rollen = 0.0);

	/** Trainingsstand, 0 bis 100. Er macht zeitweise schneller, solange die Puste reicht. */
	void SetzeTraining(double Stand);
	double HolePuste() const { return Puste; }

	/** 0 beim normalen Sprint, 1 bei 10 m/s. Darüber hinaus nicht mehr. */
	double VollgasAnteil() const;

	/** Für den Autopiloten: speist dieselben Eingaben ein, die Tasten und Sticks auslösen. Gilt für ein Bild. */
	void DrueckeLaufen(const FVector2D& Richtung);
	void DrueckeSprint(bool bGedrueckt);
	void DrueckeGehen(bool bGedrueckt);
	void DrueckeSprung(bool bGedrueckt);

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float Zeit) override;
	virtual void PawnClientRestart() override;
	virtual void Landed(const FHitResult& Treffer) override;
	virtual void SetupPlayerInputComponent(UInputComponent* Eingabe) override;

private:
	/** Grenzen des sichtbaren Körpers in Ruhe, mit Lage, Drehung und Größe in der Welt. */
	FBox SichtbareGrenzen() const;

	void BaueEingaben();
	void Druecke(const UInputAction* Aktion, const FVector& Wert);

	void Laufen(const FInputActionValue& Wert);
	void LaufenEnde();
	void MausUmsehen(const FInputActionValue& Wert);
	void StickUmsehen(const FInputActionValue& Wert);
	void Umsehen(const FVector2D& Grad);
	void SprintUmschalten();
	void ZumStart();
	void Beenden();

	/** 0 beim Laufen und langsamer, 1 bei vollem Sprint. */
	double SprintAnteil() const;

	FIguBewegung Bewegung;
	FTransform Start;
	bool bTabelleGeladen = false;
	bool bTabelleGelesen = false;
	/** 1 ausgeruht, 0 ausgepumpt. */
	double Puste = 1.0;
	double KameraStufen = 0.0;
	/** Beim Antritt läuft er der Kamera davon, dann holt sie auf. In cm. */
	double KameraZurueck = 0.0;
	double LetztesTempo = 0.0;
	bool bSprint = false;
	bool bGehen = false;
	/** Der linke Stick schaltet den Sprint ein, bis man ihn loslässt. */
	bool bStickSprint = false;

	UPROPERTY(VisibleAnywhere, Category = "IGU") TObjectPtr<USpringArmComponent> KameraArm;
	UPROPERTY(VisibleAnywhere, Category = "IGU") TObjectPtr<UCameraComponent> Kamera;
	UPROPERTY(VisibleAnywhere, Category = "IGU") TObjectPtr<UStaticMeshComponent> Klotz;

	UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Tasten;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TunLaufen;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TunMaus;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TunStick;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TunSprint;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TunStickSprint;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TunGehen;
	UPROPERTY(Transient) TObjectPtr<UInputAction> TunSprung;
};
