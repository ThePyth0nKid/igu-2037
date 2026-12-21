// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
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

/** Eine Scheibe der Hülle des bekleideten Rumpfes, in Ruhe, in cm. Steht in Content/Daten/Huelle_<Nummer>.csv, gemessen mit werkzeug/kleiderhuelle.py. */
struct FIguScheibe
{
	double Hoehe = 0.0;
	/** Halbe Breite, und wie weit der Rumpf nach vorn und hinten reicht. */
	double Breite = 0.0;
	double Vorn = 0.0;
	double Hinten = 0.0;
	/** Woran die Scheibe hängt: 0 Hüfte, 1 Wirbel, 2 Brust. */
	int32 Knochen = 0;
};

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
	/** 1, wenn die Laufclips echte Aufnahmen sind. Dann bleibt ihre Bewegung, und gerechnet wird nur Tempo, Fußkontakt und Kurvenlage. */
	float Aufnahme = 1.f;
	/** So hoch kommt die Ferse im Schwung, gemessen am Clip. */
	float Fersenhub = 1.f;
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
	/** Wer steht, bleibt stehen: Der Fuß hält seinen Platz in der Welt, auch wenn der Schritt beim Bremsen kürzer wird. */
	bool bFuesseHalten = true;
	/** Wo das Netz in der Welt steht. */
	FTransform NetzOrt = FTransform::Identity;
	/** Höhe von Ballen und Knöchel, wenn die Sohle am Boden liegt, in cm. Aus der Ruhehaltung der Figur. */
	float BallenRuhe = 3.f;
	float KnoechelRuhe = 8.9f;
	/** Dauer dieses Bildes in s. */
	float Bildzeit = 0.f;
	/** 1, wenn Hände und Unterarme außerhalb der Kleiderhülle bleiben. */
	float KleidFrei = 1.f;
	/** 1, wenn das Knie dorthin beugt, wohin es in der Aufnahme beugt, und Ober- und Unterschenkel sich danach drehen. */
	float KnieAusClip = 1.f;
	/** Nur für Sabotagen, sonst 0: Fuß weiter auswärts, Becken weiter vorgekippt, Hand im Sprint weiter zur Mitte. Grad. */
	float FussGierDazu = 0.f;
	float KreuzDazu = 0.f;
	float EinwaertsDazu = 0.f;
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
	/** Spreizt den Oberarm so weit ab, dass Hand und Unterarm nicht in Jacke oder Hose stecken. */
	void HalteAbstand(FPoseContext& Ausgabe);
	/** Original ist die Pose vor dem Aufrichten. Aus ihr kommen die Ziele der Füße. */
	void SetzeKoerper(FPoseContext& Ausgabe, const FCompactPose& Original);

	/** Wohin ein Fuß soll, im Netz. */
	struct FFussziel
	{
		FVector Ballen = FVector::ZeroVector;
		FVector Fuss = FVector::ZeroVector;
		FQuat Drehung = FQuat::Identity;
		FQuat Zehen = FQuat::Identity;
	};
	/** Ein Fuß in der Welt. Versatz ist der Weg von dort, wo ihn der Schritt haben will, zu dort, wo er steht. In cm und Grad. */
	struct FHalt
	{
		FVector Ort = FVector::ZeroVector;
		FVector Versatz = FVector::ZeroVector;
		double Gier = 0.0;
		double GierVersatz = 0.0;
		/** Um so viel ist der Fuß gegenüber dem Ziel gekippt, weil er aus einer anderen Bewegung kommt. Klingt ab. */
		FQuat Rest = FQuat::Identity;
		bool bFest = false;
		bool bBekannt = false;
		/** Er hält an: Das Ziel ist der Standplatz, nicht der nächste Schritt. */
		bool bAnhalten = false;
		/** 0 bis 1, während er nachgesetzt wird. Sonst -1. */
		double Schritt = -1.0;
		double Dauer = 0.3;
		FVector VersatzVorher = FVector::ZeroVector;
		FQuat RestVorher = FQuat::Identity;
		/** Wo der Ballen im vorigen Bild wirklich war, in der Welt, und wie der Fuß im Netz lag. */
		FVector Ist = FVector::ZeroVector;
		FQuat IstDrehung = FQuat::Identity;
	};
	/** Hält einen stehenden Fuß an seinem Platz. Beim Anhalten setzt er die Füße auf die Standplätze, einen nach dem anderen. Gibt zurück, wie hoch der Fuß dabei gehoben ist, 0 bis 1. */
	double HalteFuss(int32 Seite, bool bImStand, double Beinlaenge, FFussziel& Ziel);
	/** Wo die Füße in der Standpose sind. */
	bool HoleStandplaetze(const FBoneContainer& Knochen, FFussziel (&Ziele)[2]) const;

	FHalt Halt[2];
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
	/** Wo die Knöchel dann wirklich waren, also mit gehobener Ferse. */
	FVector LetzterKnoechel[2] = {FVector::ZeroVector, FVector::ZeroVector};
	/** So weit war die Ferse im vorigen Bild zusätzlich gehoben, in Grad. */
	double LetzteFerse[2] = {};
	/** 1 beim Anhalten, klingt danach ab. Solange folgen Becken und Ferse weich. */
	double AnhaltenRest = 0.0;
	/** Hülle des bekleideten Rumpfes und Radius des Ärmels am Unterarm, in cm. Leer heißt: Die Figur hat keine. */
	TArray<FIguScheibe> Huelle;
	double Aermel = 4.0;
	/** So weit ist jeder Oberarm gerade für die Kleidung abgespreizt, im Bogenmaß. Geht weich zurück. */
	double KleidWinkel[2] = {};
	/** Wo die Achse des Knies im Oberschenkel und im Unterschenkel liegt, je Seite. Aus der Aufnahme gelernt, sobald das Knie deutlich beugt. */
	FVector KnieAchse[2][2] = {{FVector::ZeroVector, FVector::ZeroVector}, {FVector::ZeroVector, FVector::ZeroVector}};
	bool bKnieBekannt[2] = {};
	/** 1, wenn der Fuß frei am Unterschenkel hängt, 0, wenn der Boden ihn führt. Wechselt weich. */
	double Haengt[2] = {};
	double Loest[2] = {1.0, 1.0};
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

	/** Aus: Die alten Korrekturen für gezeichnete Clips greifen und verbiegen die Aufnahme. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bAufnahme = true;

	/** So hoch kommt die Ferse im Schwung. 1 ist richtig, weniger schlurft er. Nur für die Sabotage. */
	UPROPERTY(Config)
	float Fersenhub = 1.f;

	/** Aus: Der Brustkorb dreht sich bei jedem Schritt wie im Clip. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bBrustRuhig = true;

	/** Aus: Beim Anhalten springen die Beine in die Standpose. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bWeichAnhalten = true;

	/** Aus: Körper und Kamera springen auf jeder Stufe mit der Kapsel. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bStufenGlaetten = true;

	/** Aus: Beim Bremsen und Stehenbleiben rutschen die Füße in die Standpose. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bFuesseHalten = true;

	/** Aus: Die Füße suchen auf Rampe und Treppe keinen Boden. */
	UPROPERTY(Config)
	bool bFuesseAufBoden = true;

	/** Aus: Hände und Unterarme fahren durch Jacke und Hose, wie in der Aufnahme eines schmalen Läufers. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bKleidFrei = true;

	/** Aus: Das Knie beugt stur geradeaus, auch wenn Oberschenkel und Fuß in der Aufnahme schräg stehen. Nur für die Sabotage. */
	UPROPERTY(Config)
	bool bKnieAusClip = true;

	/** Nur für Sabotagen, sonst 0: Fuß um so viel Grad weiter auswärts, Becken weiter vorgekippt, Hand im Sprint weiter zur Mitte. */
	UPROPERTY(Config)
	float FussGierDazu = 0.f;
	UPROPERTY(Config)
	float KreuzDazu = 0.f;
	UPROPERTY(Config)
	float EinwaertsDazu = 0.f;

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
	/** Was vom Körperbau abhängt: Sohlenhöhe und Schrittlänge. */
	void MissFigur();
	void FuehleBoden(float Zeit);
	void GlaetteStufen(float Zeit, bool bLuft);

	/** Schrittlänge gegenüber dem Grundkörper. Kürzere Beine machen kürzere Schritte, aber nicht im gleichen Maß. */
	double Wuchs = 1.0;
	UPROPERTY(Transient) TObjectPtr<UAnimSequence> Clips[IguClipZahl];
	FClipMass Masse[IguClipZahl];
	TArray<FIguScheibe> Huelle;
	double Aermel = 4.0;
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
