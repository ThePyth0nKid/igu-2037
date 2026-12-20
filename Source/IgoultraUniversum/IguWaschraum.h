// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "IguStromkreis.h"
#include "IguWaschraum.generated.h"

class AIguKoerper;
class UCameraComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Der Waschraum, erste graue Fassung: ein dunkler Raum, ein offener Kasten mit Batterie und Lämpchen, ein Draht zu wenig.
 * Steht abseits der Teststrecke. Alles im Raum ist in Metern gemessen, alles im Kasten in Zentimetern von seiner Mitte aus: X nach rechts, Y nach oben.
 */
UCLASS(Config = Game)
class IGOULTRAUNIVERSUM_API AIguWaschraum : public AActor
{
	GENERATED_BODY()

public:
	AIguWaschraum();

	/** Aufdruck auf dem Lämpchen in Watt. Ein anderer Wert ist die Sabotage für die Strommessung. */
	UPROPERTY(Config)
	double LampeWatt = 0.9;

	/** So nah muss ein Ende an die Klemme, damit es einrastet, in cm. */
	UPROPERTY(Config)
	double Einrasten = 3.0;

	/** Aus: Nach einem Kurzschluss springt kein Draht ab. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bDrahtSpringtAb = true;

	/** Aus: Niemand hilft nach 20, 40 und 60 Sekunden. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bHilfen = true;

	/** Mitte des Raums in Metern. Zwischen den Linien des Platzes, weit weg von der Strecke. */
	static const FVector Mitte;
	/** Hier kommt man an, wenn man die Taste drückt: im Flur vor der Tür, Füße am Boden, in Metern. */
	static FVector Ankunft();

	/** Wo die Klemmen im Kasten sitzen, in cm. */
	static FVector2D KlemmenOrt(EIguKlemme Klemme);

	// So spielt man, und so spielt auch der Autopilot: dieselben Aufrufe, die Maus und Tasten auslösen.
	/** Benutzen-Taste: geht an den Kasten heran oder wieder weg. */
	void Benutze(AIguKoerper& Koerper);
	/** Greift den Draht, der diesem Punkt am nächsten ist. Genommen wird das nähere Ende. */
	bool Greife(const FVector2D& Punkt);
	void Fuehre(const FVector2D& Punkt);
	void LasseLos();

	bool IstNah() const { return bNah; }
	bool IstImRaum(const AIguKoerper& Koerper) const;
	bool KannBenutzen(const AIguKoerper& Koerper) const;
	const FIguStromkreis& HoleKreis() const { return Kreis; }
	FVector2D EndeOrt(int32 Draht, int32 Ende) const { return Enden[Draht][Ende]; }

	/** Was gerade unten im Bild steht, leer heißt nichts. */
	FString Untertitel() const;
	/** Die Anzeige „Benutzen“ am Kasten: in der Nähe immer, als Hilfe nach 40 Sekunden im ganzen Raum. */
	bool ZeigeBenutzen() const;
	FVector KastenOrt() const;
	/** 0 keine Hilfe, 1 Hinweis, 2 Klemmen schimmern oder Anzeige, 3 jemand packt mit an. */
	int32 HoleHilfe() const { return Hilfe; }
	/** Kommt der Text aus der eigenen Datei? Sie liegt nicht im offenen Repo, dann stehen neutrale Hinweise da. */
	bool HatEigeneTexte() const { return bEigeneTexte; }

	/** Alles wieder wie am Anfang: dunkel, ein Draht lose. */
	void StelleZurueck();

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float Zeit) override;

private:
	static constexpr int32 DrahtZahl = 2;
	static constexpr int32 Glieder = 14;

	void BaueRaum();
	void BaueKasten();
	void BaueSpiegel();
	/** Was im Spiegel zu sehen ist, gehört zur Geschichte und liegt nicht im offenen Repo. Ohne die Datei bleibt das Glas leer. */
	void LadeSpiegelbild(const FVector& Glas);
	UStaticMeshComponent* Teil(UStaticMesh* Form, const FVector& Ort, const FVector& Masse, UMaterialInterface* Stoff, bool bFest, const FRotator& Drehung = FRotator::ZeroRotator);
	UMaterialInstanceDynamic* Farbton(const FLinearColor& Farbe, bool bLeuchtet = false);

	/** Von Zentimetern im Kasten in die Welt. Tiefe zeigt aus dem Kasten heraus. */
	FVector InWelt(const FVector2D& Punkt, double Tiefe) const;
	/** Wohin der Mauszeiger im Kasten zeigt. */
	bool MausImKasten(FVector2D& Punkt) const;
	void DrahtPunkte(int32 Draht, FVector2D (&Punkte)[Glieder + 1]) const;

	void Helfe(float Zeit, AIguKoerper* Koerper);
	/** Der kürzeste Weg zum Licht: welche Enden noch wohin müssen. */
	bool FindeLoesung(FIguDraht (&Ziel)[DrahtZahl]) const;
	void Sage(int32 Satz, double Dauer);
	void LadeTexte();
	void Zeichne();

	FIguStromkreis Kreis;
	FVector2D Enden[DrahtZahl][2];
	int32 HandDraht = INDEX_NONE;
	int32 HandEnde = 0;
	int32 LetzterDraht = INDEX_NONE;
	int32 LetztesEnde = 0;
	double KurzZeit = 0.0;
	double LichtZeit = 0.0;
	bool bLichtGesagt = false;
	bool bNah = false;
	bool bErstesMal = true;
	bool bMausWar = false;

	/** Läuft im dunklen Raum, aber nicht am Kasten. */
	double SuchZeit = 0.0;
	/** So lange zieht die letzte Hilfe den Blick noch zum Kasten. */
	double ZiehRest = 0.0;
	/** Läuft nur am Kasten und beginnt bei jedem Stecken neu. */
	double StockZeit = 0.0;
	int32 Hilfe = 0;
	double Klopfen = 0.0;
	bool bMitangepackt = false;

	TArray<FString> Texte;
	bool bEigeneTexte = false;
	int32 Satz = INDEX_NONE;
	double SatzRest = 0.0;

	UPROPERTY() TObjectPtr<UStaticMesh> Wuerfel;
	UPROPERTY() TObjectPtr<UStaticMesh> Zylinder;
	UPROPERTY() TObjectPtr<UStaticMesh> Kugel;
	UPROPERTY() TObjectPtr<UMaterialInterface> Matt;
	UPROPERTY() TObjectPtr<UMaterialInterface> Leuchtend;
	UPROPERTY() TObjectPtr<UCameraComponent> NahKamera;
	UPROPERTY() TObjectPtr<UPointLightComponent> LampenLicht;
	UPROPERTY() TObjectPtr<UPointLightComponent> DrahtLicht;
	/** Leuchtet nur den Kasten aus, auf einem eigenen Lichtkanal. Das Lämpchen selbst säße so nah davor, dass alles weiß würde. */
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> KastenLicht;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Begleiter;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Hand;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> FadenStoff;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SpitzenStoff;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> KlemmenStoff;
	/** Dieselben Teile, wenn sie leuchten sollen: als Hilfe und bei einem Kurzschluss. */
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> KlemmenGlut;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> KlemmenTeile;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> DrahtStoff;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> DrahtGlut;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> DrahtTeile;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> DrahtSpitzen;
};
