// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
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

/** Eine Figur: ihr Netz, ihre Bewegungen und was sie trägt. Jedes Skelett hat andere Maße, darum gehören die Clips zur Figur. */
USTRUCT()
struct FIguFigur
{
	GENERATED_BODY()

	/** Nummer aus dem Register. */
	UPROPERTY(Config) FName Nummer;
	UPROPERTY(Config) FSoftObjectPath Netz;
	/** Ordner und Anfang aller Clipnamen. */
	UPROPERTY(Config) FString Clips = TEXT("/Game/Bewegung/IGU_");
	/** Messwerte dieser Clips, unter Content. */
	UPROPERTY(Config) FString Masse = TEXT("Daten/Laufclips.csv");
	/** Netze, die auf demselben Skelett mitlaufen: Augen, Kleidung. */
	UPROPERTY(Config) TArray<FSoftObjectPath> Teile;
	/** Materialplätze des Körpers, die unter der Kleidung liegen und sonst durchstechen. */
	UPROPERTY(Config) TArray<FName> Verdeckt;
};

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

	/** Weitere Figuren, mit F der Reihe nach. Fehlt ihr Netz, bleibt die alte. */
	UPROPERTY(Config)
	TArray<FIguFigur> WeitereFiguren;

	/** Mit dieser Figur fängt das Spiel an. Leer oder ohne Netz: die erste. -IguFigur= geht vor. */
	UPROPERTY(Config)
	FName StartFigur;

	/** Aus: Fehlt das Netz, sieht man gar nichts statt eines Klotzes. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bKlotzZeigen = true;

	/** Aus: Keine Taste ist belegt. Nur, um zu zeigen, dass der Test es merkt. */
	UPROPERTY(Config)
	bool bTastenBelegt = true;

	/** Setzt das Netz. Gibt false zurück und zeigt den Klotz, wenn es fehlt. */
	bool ZieheFigurAn(const FSoftObjectPath& Netz);

	/** Wechselt Netz, Bewegungen und Kleidung. Gibt false zurück und ändert nichts, wenn es die Figur nicht gibt. */
	bool WerdeFigur(FName Nummer);
	const FIguFigur& HoleFigur() const { return Figur; }
	const TArray<TObjectPtr<USkeletalMeshComponent>>& HoleTeile() const { return Teile; }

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

	/** Hält ihn an Ort und Stelle: Laufen, Springen und Umsehen gehen nicht, solange die Hände etwas anderes tun. */
	void HalteFest(bool bFest);

	/** Nur für Aufnahmen: Die Kamera bleibt in festem Abstand und fester Höhe, statt dem Tempo zu folgen. Zentimeter und Grad. */
	void HalteKamera(double Abstand, double Hoehe, double Winkel);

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
	/** Bringt ihn in den Flur vor dem Waschraum. */
	void ZumWaschraum();
	void Benutzen();
	void NaechsteFigur();
	void Beenden();

	/** 0 beim Laufen und langsamer, 1 bei vollem Sprint. */
	double SprintAnteil() const;

	/** Alle Figuren in der Reihenfolge, in der F sie zeigt. Die erste ist die aus FigurNummer und FigurNetz. */
	TArray<FIguFigur> AlleFiguren() const;
	void ZieheTeileAn();

	UPROPERTY(Transient) FIguFigur Figur;
	UPROPERTY(Transient) TArray<TObjectPtr<USkeletalMeshComponent>> Teile;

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
	bool bKameraFest = false;
	bool bFestgehalten = false;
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
