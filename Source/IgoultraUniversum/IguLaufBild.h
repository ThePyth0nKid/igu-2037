// IGU 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "CoreMinimal.h"
#include "IguLaufBild.generated.h"

class UAnimSequence;

/** Die Clips, aus denen sich jede Bewegung mischt. */
enum class EIguClip : uint8
{
	Stehen,
	Gehen,
	Laufen,
	Sprint,
	Absprung,
	Luft,
	Landen,
	Zahl
};

constexpr int32 IguClipZahl = static_cast<int32>(EIguClip::Zahl);

/** Alles, was ein Bild braucht. Wird im Spiel gerechnet und dann an die Posenrechnung übergeben. */
struct FIguLaufLage
{
	float Gewicht[IguClipZahl] = {1.f};
	float Zeit[IguClipZahl] = {};
	/** So viel länger oder kürzer als im Clip wird der Schritt. */
	float Schrittmass = 1.f;
	/** Anteil des Auf und Ab aus dem Clip, der bleibt. */
	float Wippen = 1.f;
	/** 0 beim normalen Sprint, 1 bei 10 m/s. Macht alle Ausschläge größer. */
	float Vollgas = 0.f;
	/** 1, wenn die Arme selbst geführt werden statt aus dem Clip. */
	float ArmeFuehren = 0.f;
	/** 1, wenn Finger und Handgelenke selbst geführt werden statt aus dem Clip. */
	float HaendeFuehren = 0.f;
	/** 1, wenn der Brustkorb ruhig bleibt, statt sich wie im Clip zu drehen. */
	float BrustRuhig = 0.f;
	/** So weit dreht sich die Brust im Sprint hin und her, in Grad. */
	float BrustDrehen = 0.f;
	/** So viel Grad richtet sich der Oberkörper gegenüber dem Clip auf. */
	float Aufrichten = 0.f;
	/** Neigung des Rumpfs im Clip, im Mittel über den Schritt, in Grad. */
	float RumpfMittel = 0.f;
	/** Wie fest der Blick geradeaus bleibt, 0 bis 1. */
	float BlickHalten = 0.f;
	/** Neigung des ganzen Körpers um die Füße, in Grad: nach vorn und in die Kurve. */
	float Vorlehnen = 0.f;
	float Kurvenlage = 0.f;
	/** Abstand jedes Fußes von der Mitte seines Standes, als Anteil des Doppelschritts, minus heißt davor. */
	float StandAbstand[2] = {0.5f, 0.5f};
	/** So lange steht der Fuß vor und nach dieser Mitte, gleiche Einheit. 0 heißt: Er folgt dem Clip. */
	float StandVor = 0.1f;
	float StandNach = 0.1f;
	/** Lage des Ballens mitten im Stand, im Clip, in cm. */
	float BallenMitte[2] = {};
	float BallenSeite[2] = {};
	/** Weg des Körpers je Doppelschritt, in cm. */
	float DoppelschrittCm = 100.f;
	/** Boden unter jedem Fuß gegenüber der Standebene, in cm, und seine Neigung. Links, rechts. */
	float FussHoehe[2] = {};
	FQuat FussNeigung[2] = {FQuat::Identity, FQuat::Identity};
	/** 1 am Boden, 0 in der Luft. */
	float Bodenhaftung = 1.f;
	/** So viel höher oder tiefer als die Kapsel ist der Körper, in cm. Auf der Treppe springt die Kapsel, der Körper nicht. */
	float Ausgleich = 0.f;
	/** Er bleibt gerade stehen. Dann hat jeder Fuß ein Höchsttempo. */
	bool bSetztNach = false;
	/** Dauer dieses Bildes in s. */
	float Bildzeit = 0.f;
};

class UIguLaufBild;

/** Rechnet die Pose: Clips mischen, Körper neigen, Füße setzen. Läuft abseits des Spielablaufs und liest nur die Lage. */
struct FIguLaufProxy : public FAnimInstanceProxy
{
	FIguLaufProxy() = default;
	explicit FIguLaufProxy(UAnimInstance* Bild) : FAnimInstanceProxy(Bild) {}

	/** Übernimmt die fertige Lage dieses Bildes. PreUpdate wäre zu früh, es läuft vor NativeUpdateAnimation. */
	void Uebernimm(const UIguLaufBild& Bild);
	virtual bool Evaluate(FPoseContext& Ausgabe) override;

private:
	bool MischeClips(FPoseContext& Ausgabe) const;
	void RichteAuf(FPoseContext& Ausgabe);
	void FuehreArme(FPoseContext& Ausgabe) const;
	void FuehreHaende(FPoseContext& Ausgabe) const;
	/** Original ist die Pose vor dem Aufrichten. Aus ihr kommen die Ziele der Füße. */
	void SetzeKoerper(FPoseContext& Ausgabe, const FCompactPose& Original);

	FIguLaufLage Lage;
	const UAnimSequence* Clips[IguClipZahl] = {};
	/** So weit ist das Becken gerade abgesenkt, in cm. Auf Stufen folgt es weich. */
	double Abgesenkt = 0.0;
	/** 1 auf Stufen und Schrägen, 0 in der Ebene. Klingt langsam ab, damit der Wechsel nicht ruckt. */
	double Uneben = 0.0;
	/** So weit war die Brust im vorigen Bild gedreht, im Netz, im Bogenmaß. Sie dreht nie schlagartig. */
	double LetzteBrust = 0.0;
	bool bBrustBekannt = false;
	/** Wohin die Füße im vorigen Bild sollten, im Netz, in cm. */
	FVector LetzterFuss[2] = {FVector::ZeroVector, FVector::ZeroVector};
};

/**
 * Bewegt die Figur. Kein Blueprint, damit alles lesbar im Repo steht.
 * Das Tempo gibt die Figur vor. Schrittlänge und Schrittfrequenz folgen den Messwerten echter Läufer, darum rutscht der Fuß nicht.
 */
UCLASS(Transient, NotBlueprintable, Config = Game)
class IGOULTRAUNIVERSUM_API UIguLaufBild : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Aus: Der Fuß folgt dem Clip statt dem Tempo und rutscht. Nur, um zu zeigen, dass der Test es merkt. */
	UPROPERTY(Config)
	bool bSchrittAnpassen = true;

	/** Aus: Die Arme kommen aus dem Clip, abgespreizt wie beim Hampelmann. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bArmeFuehren = true;

	/** Aus: Die Hände kommen aus dem Clip, geschlossen wie um einen Stab. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bHaendeFuehren = true;

	/** Aus: Der Brustkorb dreht sich bei jedem Schritt wie im Clip. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bBrustRuhig = true;

	/** Aus: Beim Anhalten springen die Beine in die Standpose. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bWeichAnhalten = true;

	/** Aus: Körper und Kamera springen auf jeder Stufe mit der Kapsel. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bStufenGlaetten = true;

	/** Aus: Die Füße suchen auf Rampe und Treppe keinen Boden. */
	UPROPERTY(Config)
	bool bFuesseAufBoden = true;

	/** Länge eines Doppelschritts in m bei einem Tempo in m/s. */
	static double Doppelschritt(double Tempo);

	/** Alle Clips und Messwerte da? */
	bool IstVollstaendig() const { return bVollstaendig; }

	const FIguLaufLage& HoleLage() const { return Lage; }

	/** Kommt vom Körper: Er ist gelandet, mit diesem Tempo nach unten und nach vorn, in m/s. */
	void Gelandet(double Aufprall, double Tempo);

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float Zeit) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
	virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) override;

private:
	friend struct FIguLaufProxy;

	/** Was über einen Laufclip gemessen ist. Steht in Content/Daten/Laufclips.csv. */
	struct FClipMass
	{
		/** Bei diesem Tempo rutscht der Fuß im Clip nicht, in m/s. */
		double Tempo = 1.0;
		/** Anteil der Schleife, an dem jeder Fuß mitten im Stand ist. Reihenfolge wie Beine: L, R. */
		double Standmitte[2] = {0.0, 0.5};
		/** Lage des Ballens in diesem Moment, in cm vor dem Nullpunkt. */
		double Ballen[2] = {};
		double Seite[2] = {};
		/** Neigung von der Hüfte zum Kopf nach vorn, im Mittel, in Grad. */
		double Rumpf = 0.0;
	};

	void LadeClips();
	void FuehleBoden(float Zeit);
	void GlaetteStufen(float Zeit, bool bLuft);

	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Clips[IguClipZahl];
	FClipMass Masse[IguClipZahl];
	FIguLaufLage Lage;
	bool bVollstaendig = false;

	/** Stelle im Doppelschritt, 0 bis 1. Bei 0 steht der Fuß L mitten im Stand. */
	double Phase = 0.0;
	double LuftZeit = 0.0;
	/** So lange hat er schon keinen Boden unter sich, auch bei einem Tritt ins Leere. */
	double FallZeit = 0.0;
	double StehZeit = 0.0;
	double LandeZeit = 100.0;
	double LandeStaerke = 0.0;
	double LetzteGier = 0.0;
	/** Wirkliche Beschleunigung nach vorn, geglättet, in m/s². */
	double Zug = 0.0;
	double LetztesTempo = 0.0;
	bool bErstesBild = true;

	/** 1 in Bewegung, 0 im Stand. Folgt dem Tempo mit Verzögerung, damit die Beine beim Anhalten nicht springen. */
	double InBewegung = 0.0;
	/** Tempo, nach dem sich die Gangart richtet. Läuft dem echten beim Bremsen etwas nach. */
	double GangTempo = 0.0;
	/** Geglättete Höhe und Steiggeschwindigkeit des Körpers, in cm. */
	double GlattHoehe = 0.0;
	double GlattTempo = 0.0;
	/** Zweite Stufe: nimmt den Rest des Schlags jeder Stufe weg. */
	double WeichHoehe = 0.0;
	/** Höhe des Bodens unter jedem Fuß in der Welt. In der Welt, weil die Kapsel auf Stufen springt. */
	double FussBoden[2] = {};
	bool bBodenBekannt = false;
};
