// IGU 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguLaufBild.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "IgoultraUniversum.h"
#include "IguKoerper.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TwoBoneIK.h"

namespace
{
	struct FClipOrt
	{
		const TCHAR* Pfad;
		bool bSchleife;
	};

	const FClipOrt Orte[IguClipZahl] = {
		{TEXT("/Game/Bewegung/IGU_Idle_Loop.IGU_Idle_Loop"), true},
		{TEXT("/Game/Bewegung/IGU_Walk_Loop.IGU_Walk_Loop"), true},
		{TEXT("/Game/Bewegung/IGU_Jog_Fwd_Loop.IGU_Jog_Fwd_Loop"), true},
		{TEXT("/Game/Bewegung/IGU_Sprint_Loop.IGU_Sprint_Loop"), true},
		{TEXT("/Game/Bewegung/IGU_Jump_Start.IGU_Jump_Start"), false},
		{TEXT("/Game/Bewegung/IGU_Jump_Loop.IGU_Jump_Loop"), true},
		{TEXT("/Game/Bewegung/IGU_Jump_Land.IGU_Jump_Land"), false},
	};

	/** Oberschenkel, Unterschenkel, Fuß, Zehen. Achtung: „L“ im Skelett ist aus Sicht der Figur ihre rechte Seite. */
	const FName Beine[2][4] = {
		{TEXT("oberschenkelL"), TEXT("unterschenkelL"), TEXT("fussL"), TEXT("zehenL")},
		{TEXT("oberschenkelR"), TEXT("unterschenkelR"), TEXT("fussR"), TEXT("zehenR")},
	};

	const FName Arme[2][4] = {
		{TEXT("schulterL"), TEXT("oberarmL"), TEXT("unterarmL"), TEXT("handL")},
		{TEXT("schulterR"), TEXT("oberarmR"), TEXT("unterarmR"), TEXT("handR")},
	};

	/** Daumen, Zeige-, Mittel-, Ring- und kleiner Finger, je Grund-, Mittel- und Endglied. */
	const FName Finger[2][5][3] = {
		{{TEXT("daumenGrundL"), TEXT("daumenMittelL"), TEXT("daumenEndL")}, {TEXT("zeigeGrundL"), TEXT("zeigeMittelL"), TEXT("zeigeEndL")}, {TEXT("mittelGrundL"), TEXT("mittelMittelL"), TEXT("mittelEndL")},
			{TEXT("ringGrundL"), TEXT("ringMittelL"), TEXT("ringEndL")}, {TEXT("kleinGrundL"), TEXT("kleinMittelL"), TEXT("kleinEndL")}},
		{{TEXT("daumenGrundR"), TEXT("daumenMittelR"), TEXT("daumenEndR")}, {TEXT("zeigeGrundR"), TEXT("zeigeMittelR"), TEXT("zeigeEndR")}, {TEXT("mittelGrundR"), TEXT("mittelMittelR"), TEXT("mittelEndR")},
			{TEXT("ringGrundR"), TEXT("ringMittelR"), TEXT("ringEndR")}, {TEXT("kleinGrundR"), TEXT("kleinMittelR"), TEXT("kleinEndR")}},
	};

	/** Von der Wurzel zum Kopf. */
	const FName Rumpf[5] = {TEXT("huefte"), TEXT("wirbel"), TEXT("brust"), TEXT("hals"), TEXT("kopf")};

	constexpr int32 Nr(EIguClip Clip) { return static_cast<int32>(Clip); }

	/** So viel Boden sucht jeder Fuß über und unter der Standebene. */
	constexpr double FussSuche = 45.0;
	constexpr double BeckenTiefer = 26.0;
	/** So schnell setzt er beim Stehenbleiben einen Fuß nach, in cm/s. */
	constexpr double NachsetzTempo = 340.0;
	/** So weit darf sich die hintere Ferse heben, in Grad. */
	constexpr double FerseHoch = 62.0;
	/** So weit streckt sich der Fuß gleich nach dem Abdruck, in Grad. */
	constexpr double FussStrecken = 30.0;

	/** Wie sich die Arme bewegen, in Grad. Vorn ist plus, gemessen gegen den Rumpf. Richtwerte aus dem Sprintsport. */
	struct FArmzug
	{
		double Mitte;
		double Weite;
		double Ellbogen;
		double EllbogenWeite;
		double Abspreizen;
		double Einwaerts;
		double HuefteDrehen;
		double HuefteKippen;
		/** Anteil der Brustdrehung aus der Tabelle. Sie geht mit dem vorderen Arm mit, also gegen die Hüfte. */
		double BrustAnteil;
		/** So weit schiebt sich das Schulterblatt mit dem Arm vor und zurück. */
		double Schulter;
	};
	constexpr FArmzug ArmLauf = {4.0, 32.0, 88.0, 10.0, 14.0, 14.0, 6.0, 3.0, 0.8, 4.0};
	// Vorbild sind Sprinter mit offener Hand: vorn die Hand auf Gesichtshöhe, hinten der Ellbogen hoch und fest, die Hand an der Hüfte.
	constexpr FArmzug ArmSprint = {8.0, 50.0, 97.0, 5.0, 9.0, 12.0, 11.0, 4.5, 1.0, 6.0};

	/** Wie die Hand je Clip aussieht, 0 bis 1. Im Clip ist sie eine Faust wie um einen Stab. */
	struct FHand
	{
		/** So weit geht sie von der Faust zur offenen Hand. */
		double Offen;
		/** So gerade und geschlossen liegen die Finger nebeneinander. */
		double Flach;
		/** So gerade ist das Handgelenk. */
		double Gelenk;
	};
	constexpr FHand Haende[IguClipZahl] = {
		{0.75, 0.0, 0.85}, // Stehen
		{0.75, 0.0, 0.85}, // Gehen
		{1.0, 0.7, 1.0}, // Laufen
		{1.0, 0.95, 1.0}, // Sprint
		{0.9, 0.3, 0.95}, // Absprung
		{0.9, 0.2, 0.9}, // Luft
		{0.85, 0.2, 0.9}, // Landen
	};

	/** Beim Gehen bleibt von der Brustdrehung aus der Tabelle dieser Anteil. */
	constexpr double BrustGehen = 0.35;
	/** Schneller dreht sich die Brust nie, in Grad je Sekunde. Im vollen Sprint braucht sie rund das Siebenfache ihrer Weite. */
	constexpr double BrustTempo = 200.0;
	constexpr double BrustTempoJeGrad = 8.5;
	/** So weit geht die Hüfte beim Gehen zu jeder Seite mit dem Bein mit, in Grad. */
	constexpr double HuefteGehen = 5.0;

	/** So weit vor dem Knöchel träfen sich die gestreckten Finger, in cm. */
	constexpr double FingerTreffen = 28.0;

	/** Lage eines Knochens in Ruhe, im Netz. Die Ruhepose kennt jeder Knochen nur gegenüber seinem Elternknochen. */
	FTransform RuheImNetz(const FBoneContainer& Knochen, FCompactPoseBoneIndex Stelle)
	{
		FTransform Ort = Knochen.GetRefPoseTransform(Stelle);
		for (FCompactPoseBoneIndex Eltern = Knochen.GetParentBoneIndex(Stelle); Eltern.IsValid(); Eltern = Knochen.GetParentBoneIndex(Eltern))
		{
			Ort = Ort * Knochen.GetRefPoseTransform(Eltern);
		}
		return Ort;
	}

	/** Stellung der Arme im Takt, -1 ganz hinten, 1 ganz vorn. Der Arm ist hinten, wenn das Bein derselben Seite vorn ist. */
	double ArmTakt(const FIguLaufLage& Lage, int32 Seite)
	{
		return 2.0 * UE_DOUBLE_PI * (Lage.StandAbstand[Seite] + 0.27);
	}

	/** Dreht ein Paar aus Richtung und Scharnierachse in ein anderes. */
	FQuat Drehe(const FVector& VonRichtung, const FVector& VonAchse, const FVector& NachRichtung, const FVector& NachAchse)
	{
		return FRotationMatrix::MakeFromXZ(NachRichtung, NachAchse).ToQuat() * FRotationMatrix::MakeFromXZ(VonRichtung, VonAchse).ToQuat().Inverse();
	}
	/** Höhe des Ballengelenks, wenn die Sohle am Boden liegt, in cm. */
	constexpr double BallenRuhe = 1.8;

	double Sanft(double Von, double Bis, double Wert)
	{
		return FMath::SmoothStep(Von, Bis, Wert);
	}
}

// ---------------------------------------------------------------- Spielablauf

double UIguLaufBild::Doppelschritt(double Tempo)
{
	// Gehen: übliche Werte für 1,80 m. Laufen und Sprint: Willer 2024, 4,5 m/s mit 1,54 m und 7 m/s mit 2,01 m je Schritt.
	static const FVector2D Punkte[] = {{0.0, 0.7}, {0.8, 1.05}, {1.6, 1.55}, {3.0, 2.3}, {4.5, 3.08}, {7.0, 4.02}, {9.0, 4.4}, {10.5, 4.7}};
	for (int32 I = 1; I < UE_ARRAY_COUNT(Punkte); ++I)
	{
		if (Tempo <= Punkte[I].X)
		{
			return FMath::GetMappedRangeValueClamped(FVector2D(Punkte[I - 1].X, Punkte[I].X), FVector2D(Punkte[I - 1].Y, Punkte[I].Y), Tempo);
		}
	}
	return Punkte[UE_ARRAY_COUNT(Punkte) - 1].Y * Tempo / Punkte[UE_ARRAY_COUNT(Punkte) - 1].X;
}

void UIguLaufBild::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	LadeClips();
}

void UIguLaufBild::LadeClips()
{
	bVollstaendig = true;
	for (int32 I = 0; I < IguClipZahl; ++I)
	{
		Clips[I] = LoadObject<UAnimSequence>(nullptr, Orte[I].Pfad, nullptr, LOAD_NoWarn | LOAD_Quiet);
		bVollstaendig &= Clips[I] != nullptr;
	}

	FString Text;
	TArray<FString> Zeilen;
	FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / TEXT("Daten/Laufclips.csv")));
	Text.ParseIntoArrayLines(Zeilen);
	int32 Gefunden = 0;
	for (const FString& Zeile : Zeilen)
	{
		TArray<FString> Felder;
		Zeile.ParseIntoArray(Felder, TEXT(";"), false);
		const int32 Clip = Felder.Num() < 10 ? INDEX_NONE : Felder[1] == TEXT("Gehen") ? Nr(EIguClip::Gehen) : Felder[1] == TEXT("Laufen") ? Nr(EIguClip::Laufen) : Felder[1] == TEXT("Sprint") ? Nr(EIguClip::Sprint) : Felder[1] == TEXT("Stehen") ? Nr(EIguClip::Stehen) : INDEX_NONE;
		if (Clip != INDEX_NONE)
		{
			const auto Zahl = [&Felder](int32 Spalte) { return FCString::Atod(*Felder[Spalte].Replace(TEXT(","), TEXT("."))); };
			Masse[Clip].Tempo = Zahl(2);
			Masse[Clip].Rumpf = Zahl(7);
			for (int32 Seite = 0; Seite < 2; ++Seite)
			{
				Masse[Clip].Standmitte[Seite] = Zahl(3 + Seite);
				Masse[Clip].Ballen[Seite] = Zahl(5 + Seite);
				Masse[Clip].Seite[Seite] = Zahl(8 + Seite);
			}
			Gefunden += Masse[Clip].Tempo > 0.1;
		}
	}
	bVollstaendig &= Gefunden == 3;
	if (!bVollstaendig)
	{
		UE_LOG(LogIgu, Warning, TEXT("Laufbild unvollständig: Clips in /Game/Bewegung oder Daten/Laufclips.csv fehlen. Die Figur steht starr."));
	}
}

void UIguLaufBild::Gelandet(double Aufprall, double Tempo)
{
	if (Aufprall < 2.5)
	{
		// Nur eine Stufe.
		return;
	}
	// Aus 1,1 m Sprunghöhe sind es rund 6 m/s. Im Laufen federt er weniger, sonst bremst es das Gefühl.
	LandeZeit = 0.0;
	LandeStaerke = FMath::Clamp(Aufprall / 10.0, 0.1, 0.9) * FMath::Lerp(1.0, 0.45, Sanft(0.5, 3.0, Tempo));
}

void UIguLaufBild::NativeUpdateAnimation(float Zeit)
{
	Super::NativeUpdateAnimation(Zeit);
	const AIguKoerper* Koerper = Cast<AIguKoerper>(TryGetPawnOwner());
	if (!Koerper || !bVollstaendig || Zeit <= 0.f)
	{
		return;
	}
	const FIguBewegung& Wert = Koerper->Werte();
	const UCharacterMovementComponent* Gang = Koerper->GetCharacterMovement();
	// Treppe runter verliert er auf jeder Stufe kurz den Boden. Das ist kein Sprung. Ein echter Sprung geht nach oben und zählt sofort.
	FallZeit = Gang->IsFalling() ? FallZeit + Zeit : 0.0;
	const bool bLuft = Gang->IsFalling() && (FallZeit > 0.18 || Koerper->GetVelocity().Z > 50.0);
	const double Tempo = Koerper->GetVelocity().Size2D() / 100.0;

	// Wie viel von welchem Clip: Stehen, Gehen, Laufen, Sprint gehen fließend ineinander über.
	const double SollBewegung = Sanft(0.05, 0.6, Tempo);
	// Aus dem Sprint steht er in einer halben Sekunde. Hinge das direkt am Tempo, sprängen die Beine in zwei Bildern in die Standpose.
	InBewegung = FMath::FInterpConstantTo(InBewegung, SollBewegung, Zeit, SollBewegung > InBewegung ? 9.0 : 1.75);
	if (!bWeichAnhalten)
	{
		InBewegung = SollBewegung;
	}
	// Sobald niemand mehr drückt und er fast steht. Wer langsam geht, drückt ja noch.
	Lage.bSetztNach = bWeichAnhalten && !bLuft && Tempo < 1.5 && Gang->GetCurrentAcceleration().IsNearlyZero();
	const double Los = Sanft(0.0, 1.0, InBewegung);
	GangTempo = FMath::FInterpConstantTo(GangTempo, Tempo, Zeit, Tempo > GangTempo ? 16.0 : 6.5);
	if (!bWeichAnhalten)
	{
		GangTempo = Tempo;
	}
	const double ZumLaufen = Sanft(FMath::Lerp(Wert.GehenTempo, Wert.LaufenTempo, 0.15), FMath::Lerp(Wert.GehenTempo, Wert.LaufenTempo, 0.6), GangTempo);
	const double ZumSprint = Sanft(FMath::Lerp(Wert.LaufenTempo, Wert.SprintTempo, 0.2), FMath::Lerp(Wert.LaufenTempo, Wert.SprintTempo, 0.85), GangTempo);
	double Boden[IguClipZahl] = {};
	Boden[Nr(EIguClip::Stehen)] = 1.0 - Los;
	Boden[Nr(EIguClip::Gehen)] = Los * (1.0 - ZumLaufen);
	Boden[Nr(EIguClip::Laufen)] = Los * ZumLaufen * (1.0 - ZumSprint);
	Boden[Nr(EIguClip::Sprint)] = Los * ZumLaufen * ZumSprint;

	// Doppelschritt, den die Mischung von sich aus macht, gegen den, den ein Mensch bei diesem Tempo macht.
	double Eigen = 0.0;
	double Gesamt = 0.0;
	for (const EIguClip Clip : {EIguClip::Gehen, EIguClip::Laufen, EIguClip::Sprint})
	{
		Eigen += Boden[Nr(Clip)] * Masse[Nr(Clip)].Tempo * Clips[Nr(Clip)]->GetPlayLength();
		Gesamt += Boden[Nr(Clip)];
	}
	Eigen = Gesamt > 0.01 ? Eigen / Gesamt : 1.3;
	const double Soll = bSchrittAnpassen ? Doppelschritt(Tempo) * Wert.Schrittlaenge : Eigen;
	Lage.Schrittmass = FMath::Clamp(Soll / Eigen, 0.4, 1.6);
	if (!bLuft)
	{
		// Die Schrittfrequenz ergibt sich aus Tempo und tatsächlicher Schrittlänge. Darum rutscht der stehende Fuß nicht.
		const double Weg = bSchrittAnpassen ? Tempo * Zeit : 3.0 * Zeit;
		Phase = FMath::Frac(Phase + Weg / (Eigen * Lage.Schrittmass));
	}
	for (const EIguClip Clip : {EIguClip::Gehen, EIguClip::Laufen, EIguClip::Sprint})
	{
		Lage.Zeit[Nr(Clip)] = FMath::Frac(Phase + Masse[Nr(Clip)].Standmitte[0]) * Clips[Nr(Clip)]->GetPlayLength();
	}
	// Wie weit ist jeder Fuß von der Mitte seines Standes weg, und wo liegt dort sein Ballen? Gemischt wie die Clips.
	Lage.DoppelschrittCm = Eigen * Lage.Schrittmass * 100.0;
	Lage.StandVor = 0.f;
	Lage.StandNach = 0.f;
	double Versatz = 0.0;
	double Ballen[2] = {};
	double Quer[2] = {};
	for (const EIguClip Clip : {EIguClip::Gehen, EIguClip::Laufen, EIguClip::Sprint})
	{
		const double Anteil = Gesamt > 0.01 ? Boden[Nr(Clip)] / Gesamt : Clip == EIguClip::Gehen ? 1.0 : 0.0;
		const FClipMass& Mass = Masse[Nr(Clip)];
		Versatz += Anteil * FMath::Frac(Mass.Standmitte[1] - Mass.Standmitte[0]);
		// Im Sprint landet der Fuß näher unter dem Körper und schiebt länger nach hinten. Weit vorn aufsetzen bremst.
		const double Zurueck = Clip == EIguClip::Sprint ? 4.0 : 0.0;
		Ballen[0] += Anteil * (Mass.Ballen[0] - Zurueck);
		Ballen[1] += Anteil * (Mass.Ballen[1] - Zurueck);
		Quer[0] += Anteil * Mass.Seite[0];
		Quer[1] += Anteil * Mass.Seite[1];
		// Beim Laufen steht ein Mensch rund 0,2 s und damit einen Meter Weg lang, im Sprint 0,11 s.
		Lage.StandVor += Anteil * (Clip == EIguClip::Gehen ? 0.24 : Clip == EIguClip::Laufen ? 0.10 : 0.07);
		Lage.StandNach += Anteil * (Clip == EIguClip::Gehen ? 0.24 : Clip == EIguClip::Laufen ? 0.17 : 0.13);
	}
	for (int32 Seite = 0; Seite < 2; ++Seite)
	{
		Lage.BallenMitte[Seite] = Ballen[Seite];
		Lage.BallenSeite[Seite] = Quer[Seite];
		// Auf -0,5 bis 0,5 bringen.
		Lage.StandAbstand[Seite] = FMath::Frac(Phase - Seite * Versatz + 0.5) - 0.5;
	}
	if (!bSchrittAnpassen)
	{
		Lage.StandVor = 0.f;
		Lage.StandNach = 0.f;
	}
	Lage.Wippen = FMath::Lerp(1.0, Wert.Wippen, Boden[Nr(EIguClip::Laufen)] + Boden[Nr(EIguClip::Sprint)]);
	StehZeit += Zeit;
	Lage.Zeit[Nr(EIguClip::Stehen)] = FMath::Fmod(StehZeit, Clips[Nr(EIguClip::Stehen)]->GetPlayLength());

	// Springen: Der Absprung beginnt im Clip nach dem Ausholen, denn die Figur hebt sofort ab.
	LuftZeit = bLuft ? LuftZeit + Zeit : 0.0;
	Lage.Bodenhaftung = FMath::FInterpTo(Lage.Bodenhaftung, bLuft ? 0.f : 1.f, Zeit, bLuft ? 14.f : 22.f);
	const double InLuft = 1.0 - Lage.Bodenhaftung;
	const double AbsprungLaenge = Clips[Nr(EIguClip::Absprung)]->GetPlayLength();
	const double ZurLuft = Sanft(0.10, 0.35, LuftZeit);
	Lage.Zeit[Nr(EIguClip::Absprung)] = FMath::Min(AbsprungLaenge * 0.45 + LuftZeit * 1.5, AbsprungLaenge - 0.01);
	Lage.Zeit[Nr(EIguClip::Luft)] = FMath::Fmod(StehZeit, Clips[Nr(EIguClip::Luft)]->GetPlayLength());

	LandeZeit += Zeit;
	const double Landen = LandeStaerke * (1.0 - Sanft(0.08, 0.45, LandeZeit)) * Lage.Bodenhaftung;
	Lage.Zeit[Nr(EIguClip::Landen)] = FMath::Min(LandeZeit * 1.6, Clips[Nr(EIguClip::Landen)]->GetPlayLength() - 0.01);

	for (int32 I = 0; I < IguClipZahl; ++I)
	{
		Lage.Gewicht[I] = Boden[I] * (1.0 - InLuft) * (1.0 - Landen);
	}
	// Aus vollem Lauf behält er im Sprung etwas vom Laufschritt, sonst erstarrt er.
	const double Rest = 0.35 * Sanft(3.0, 6.0, Tempo);
	for (int32 I = 0; I < IguClipZahl; ++I)
	{
		Lage.Gewicht[I] += Boden[I] * InLuft * Rest;
	}
	Lage.Gewicht[Nr(EIguClip::Absprung)] = InLuft * (1.0 - Rest) * (1.0 - ZurLuft);
	Lage.Gewicht[Nr(EIguClip::Luft)] = InLuft * (1.0 - Rest) * ZurLuft;
	Lage.Gewicht[Nr(EIguClip::Landen)] = Landen * (1.0 - InLuft);

	// Haltung: Die Clips sind gezeichnet und rennen mit 40 Grad Vorlage. Ein Mensch steht und geht fast aufrecht.
	const double SollRumpf[] = {1.0, 3.0, 0.6 * Wert.Vorlehnen, Wert.Vorlehnen};
	Lage.Aufrichten = 0.f;
	Lage.BlickHalten = 0.f;
	Lage.RumpfMittel = 0.f;
	for (const EIguClip Clip : {EIguClip::Stehen, EIguClip::Gehen, EIguClip::Laufen, EIguClip::Sprint})
	{
		Lage.Aufrichten += Lage.Gewicht[Nr(Clip)] * (Masse[Nr(Clip)].Rumpf - SollRumpf[Nr(Clip)]);
		Lage.BlickHalten += Lage.Gewicht[Nr(Clip)] * 0.85f;
		Lage.RumpfMittel += Lage.Gewicht[Nr(Clip)] * Masse[Nr(Clip)].Rumpf;
	}

	// Neigung des ganzen Körpers: nach vorn beim Anfahren, zurück beim Bremsen, seitlich in der Kurve.
	const double Gier = Koerper->GetActorRotation().Yaw;
	const double Drehung = bErstesBild ? 0.0 : FRotator::NormalizeAxis(Gier - LetzteGier) / Zeit;
	LetzteGier = Gier;
	bErstesBild = false;
	const FVector Vorn = Koerper->GetActorForwardVector();
	const double Schub = FMath::Clamp((Gang->GetCurrentAcceleration() | Vorn) / FMath::Max(Gang->GetMaxAcceleration(), 1.0), -1.0, 1.0);
	const double Anteil = FMath::Clamp(Tempo / FMath::Max(Wert.SprintTempo, 0.1), 0.0, 1.0);
	Zug = FMath::FInterpTo(Zug, FMath::Clamp((Tempo - LetztesTempo) / Zeit, 0.0, 12.0), Zeit, 10.0);
	LetztesTempo = Tempo;
	const bool bBremst = Schub < 0.1 && Tempo > 1.0 && !bLuft;
	Lage.Vollgas = Koerper->VollgasAnteil();
	Lage.ArmeFuehren = bArmeFuehren ? 1.f : 0.f;
	Lage.HaendeFuehren = bHaendeFuehren ? 1.f : 0.f;
	Lage.BrustRuhig = bBrustRuhig ? 1.f : 0.f;
	Lage.BrustDrehen = Wert.BrustDrehen;
	// Beim Antritt wirft er sich nach vorn, solange er noch deutlich beschleunigt.
	const double Antritt = Gang->MaxWalkSpeed > Wert.LaufenTempo * 105.0 ? 1.7 : 0.5;
	const double SollVor = bBremst ? -0.35 * Wert.Vorlehnen * Anteil : Antritt * Wert.Vorlehnen * FMath::Min(1.0, Zug / 8.0);
	const double SollKurve = FMath::Clamp(Drehung / 180.0, -1.0, 1.0) * Anteil * Wert.Kurvenlage;
	Lage.Vorlehnen = FMath::FInterpTo(Lage.Vorlehnen, SollVor * Lage.Bodenhaftung, Zeit, 7.f);
	Lage.Kurvenlage = FMath::FInterpTo(Lage.Kurvenlage, SollKurve * Lage.Bodenhaftung, Zeit, 6.f);

	GlaetteStufen(Zeit, bLuft);
	FuehleBoden(Zeit);
	Lage.Bildzeit = Zeit;
	GetProxyOnGameThread<FIguLaufProxy>().Uebernimm(*this);
}

void UIguLaufBild::GlaetteStufen(float Zeit, bool bLuft)
{
	AIguKoerper* Koerper = CastChecked<AIguKoerper>(TryGetPawnOwner());
	const double Hoehe = Koerper->FussHoehe();
	if (bLuft || !bStufenGlaetten || FMath::Abs(Hoehe - GlattHoehe) > 60.0)
	{
		Lage.Ausgleich = bLuft ? FMath::FInterpTo(Lage.Ausgleich, 0.f, Zeit, 10.f) : 0.f;
		GlattTempo = 0.0;
	}
	else
	{
		// Erste Stufe: folgt Ort und Steigung. Auf einer gleichmäßigen Treppe oder Rampe bleibt so kein Rückstand.
		const double Schritt = FMath::Min(7.0 * Zeit, 0.5);
		const double Erwartet = GlattHoehe + GlattTempo * Zeit;
		const double Fehlt = Hoehe - Erwartet;
		GlattTempo += Fehlt * Schritt * Schritt / Zeit;
		GlattHoehe = Erwartet + Fehlt * (1.0 - FMath::Square(1.0 - Schritt));
		// Zweite Stufe: nimmt den Schlag jeder Stufe weg. Was sie dabei zurückfiele, gibt die Steigung vorweg.
		constexpr double Weich = 15.0;
		WeichHoehe += (GlattHoehe + GlattTempo / Weich - WeichHoehe) * (1.0 - FMath::Exp(-Weich * Zeit));
		Lage.Ausgleich = FMath::Clamp(WeichHoehe - Hoehe, -26.0, 26.0);
		WeichHoehe = Hoehe + Lage.Ausgleich;
	}
	if (bLuft || !bStufenGlaetten || GlattTempo == 0.0)
	{
		GlattHoehe = Hoehe + Lage.Ausgleich;
		WeichHoehe = GlattHoehe;
	}
	// Im Sprint geht jeder Auftritt ein wenig durch die Kamera. Beim Gehen und Laufen bleibt sie still.
	const double Wucht = Lage.Gewicht[Nr(EIguClip::Sprint)] * (0.6 + 0.6 * Lage.Vollgas);
	Koerper->SetzeKameraAusgleich(Lage.Ausgleich + 2.8 * Wucht * FMath::Cos(4.0 * UE_DOUBLE_PI * Phase), 0.6 * Wucht * FMath::Sin(2.0 * UE_DOUBLE_PI * Phase) + 0.25 * Lage.Kurvenlage);
}

void UIguLaufBild::FuehleBoden(float Zeit)
{
	const USkeletalMeshComponent* Netz = GetSkelMeshComponent();
	const UWorld* Welt = GetWorld();
	const FTransform Ort = Netz->GetComponentTransform();
	FCollisionQueryParams Ohne(SCENE_QUERY_STAT(IguFuss), false, TryGetPawnOwner());
	for (int32 Seite = 0; Seite < 2; ++Seite)
	{
		double Hoehe = Ort.GetLocation().Z;
		FQuat Neigung = FQuat::Identity;
		const FVector Fuss = Netz->GetSocketLocation(Beine[Seite][3]);
		const FVector Mitte(Fuss.X, Fuss.Y, Ort.GetLocation().Z);
		FHitResult Treffer;
		if (bFuesseAufBoden && Lage.Bodenhaftung > 0.5f && Welt->LineTraceSingleByChannel(Treffer, Mitte + FVector(0.0, 0.0, FussSuche), Mitte - FVector(0.0, 0.0, FussSuche), ECC_Visibility, Ohne))
		{
			Hoehe = Treffer.ImpactPoint.Z;
			Neigung = FQuat::FindBetweenNormals(FVector::UpVector, Ort.InverseTransformVectorNoScale(Treffer.ImpactNormal));
		}
		// Schnell genug für eine Treppe, langsam genug, dass eine Kante nicht ruckt.
		const bool bNeu = !bBodenBekannt || Lage.Bodenhaftung < 0.5f || FMath::Abs(FussBoden[Seite] - Ort.GetLocation().Z) > 2.0 * FussSuche;
		// Der stehende Fuß behält seine Stufe, sonst springt er, wenn der Ballen beim Abrollen über eine Kante gerät.
		const bool bSteht = Lage.Gewicht[Nr(EIguClip::Stehen)] < 0.5f && Lage.StandAbstand[Seite] > -0.6f * Lage.StandVor && Lage.StandAbstand[Seite] < Lage.StandNach;
		FussBoden[Seite] = bNeu ? Hoehe : bSteht ? FussBoden[Seite] : FMath::FInterpTo(FussBoden[Seite], Hoehe, Zeit, 22.0);
		Lage.FussHoehe[Seite] = FussBoden[Seite] - Ort.GetLocation().Z;
		Lage.FussNeigung[Seite] = FMath::QInterpTo(Lage.FussNeigung[Seite], Neigung, Zeit, 14.f);
	}
	bBodenBekannt = true;
}

FAnimInstanceProxy* UIguLaufBild::CreateAnimInstanceProxy()
{
	return new FIguLaufProxy(this);
}

void UIguLaufBild::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy)
{
	delete Proxy;
}

// ---------------------------------------------------------------- Posenrechnung

void FIguLaufProxy::Uebernimm(const UIguLaufBild& Bild)
{
	Lage = Bild.Lage;
	for (int32 I = 0; I < IguClipZahl; ++I)
	{
		Clips[I] = Bild.bVollstaendig ? Bild.Clips[I].Get() : nullptr;
	}
}

bool FIguLaufProxy::Evaluate(FPoseContext& Ausgabe)
{
	if (!MischeClips(Ausgabe))
	{
		Ausgabe.ResetToRefPose();
		return true;
	}
	FCompactPose Original;
	Original.CopyBonesFrom(Ausgabe.Pose);
	RichteAuf(Ausgabe);
	FuehreArme(Ausgabe);
	FuehreHaende(Ausgabe);
	SetzeKoerper(Ausgabe, Original);
	return true;
}

bool FIguLaufProxy::MischeClips(FPoseContext& Ausgabe) const
{
	TArray<FCompactPose, TInlineAllocator<IguClipZahl>> Posen;
	TArray<FBlendedCurve, TInlineAllocator<IguClipZahl>> Kurven;
	TArray<UE::Anim::FStackAttributeContainer, TInlineAllocator<IguClipZahl>> Merkmale;
	TArray<float, TInlineAllocator<IguClipZahl>> Gewichte;
	float Summe = 0.f;
	for (int32 I = 0; I < IguClipZahl; ++I)
	{
		if (!Clips[I] || Lage.Gewicht[I] < 0.001f)
		{
			continue;
		}
		FCompactPose& Pose = Posen.AddDefaulted_GetRef();
		FBlendedCurve& Kurve = Kurven.AddDefaulted_GetRef();
		UE::Anim::FStackAttributeContainer& Merkmal = Merkmale.AddDefaulted_GetRef();
		Pose.SetBoneContainer(&Ausgabe.Pose.GetBoneContainer());
		Kurve.InitFrom(Ausgabe.Curve);
		FAnimationPoseData Ziel(Pose, Kurve, Merkmal);
		Clips[I]->GetAnimationPose(Ziel, FAnimExtractContext(Lage.Zeit[I], false, {}, Orte[I].bSchleife));
		Gewichte.Add(Lage.Gewicht[I]);
		Summe += Lage.Gewicht[I];
	}
	if (Posen.IsEmpty() || Summe <= 0.f)
	{
		return false;
	}
	for (float& Gewicht : Gewichte)
	{
		Gewicht /= Summe;
	}
	FAnimationPoseData Ziel(Ausgabe);
	if (Posen.Num() == 1)
	{
		Ziel.GetPose().CopyBonesFrom(Posen[0]);
		return true;
	}
	FAnimationRuntime::BlendPosesTogether(MakeArrayView(Posen), MakeArrayView(Kurven), MakeArrayView(Merkmale), MakeArrayView(Gewichte), Ziel);
	return true;
}

void FIguLaufProxy::RichteAuf(FPoseContext& Ausgabe)
{
	const FBoneContainer& Knochen = Ausgabe.Pose.GetBoneContainer();
	FCompactPoseBoneIndex Kette[5] = {FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0), FCompactPoseBoneIndex(0)};
	FQuat Vorher[5];
	FQuat RuheGlied[5];
	FQuat Ruhe = FQuat::Identity;
	double Ist = 0.0;
	{
		FCSPose<FCompactPose> Pose;
		Pose.InitPose(Ausgabe.Pose);
		for (int32 I = 0; I < 5; ++I)
		{
			const int32 Stelle = Knochen.GetPoseBoneIndexForBoneName(Rumpf[I]);
			if (Stelle == INDEX_NONE)
			{
				return;
			}
			Kette[I] = Knochen.MakeCompactPoseIndex(FMeshPoseBoneIndex(Stelle));
			Vorher[I] = Pose.GetComponentSpaceTransform(Kette[I]).GetRotation();
			Ruhe = Ruhe * Knochen.GetRefPoseTransform(Kette[I]).GetRotation();
			RuheGlied[I] = Ruhe;
		}
		const FVector Hoch = Pose.GetComponentSpaceTransform(Kette[4]).GetLocation() - Pose.GetComponentSpaceTransform(Kette[0]).GetLocation();
		Ist = FMath::RadiansToDegrees(FMath::Atan2(Hoch.Y, Hoch.Z));
	}

	// Nach oben hin immer mehr. Weil die unteren Glieder weniger mitgehen, braucht es oben etwas mehr als das Ziel.
	// Im Clip nickt der Rumpf bei jedem Schritt. Ein Läufer hält die Vorlage, darum gleicht er im Lauf auch die Abweichung vom Mittel aus.
	const double Nicken = (Lage.Gewicht[Nr(EIguClip::Laufen)] + Lage.Gewicht[Nr(EIguClip::Sprint)]) * 0.8 * (Ist - Lage.RumpfMittel);
	const double Ganz = (Lage.Aufrichten + Nicken) / 0.78;
	double Grad[5] = {0.3 * Ganz, 0.65 * Ganz, Ganz, 0.0, 0.0};
	// Der Blick bleibt geradeaus, ein Hauch nach unten. Wohin der Kopf im Clip schaut, sagt der Vergleich mit der Ruhe.
	const FVector BlickVorn = (Vorher[4] * Ruhe.Inverse()).RotateVector(FVector::YAxisVector);
	const double Hoch = FMath::RadiansToDegrees(FMath::Atan2(BlickVorn.Z, BlickVorn.Y));
	Grad[4] = FMath::Lerp(Grad[2], FMath::Clamp(-4.0 - Hoch, -70.0, 70.0), static_cast<double>(Lage.BlickHalten));
	Grad[3] = (Grad[2] + Grad[4]) * 0.5;

	// Im Clip steht die Hüfte starr. Beim Menschen geht sie mit dem vorderen Bein nach vorn und sinkt auf der Seite des Schwungbeins.
	const double Lauf = Lage.Gewicht[Nr(EIguClip::Laufen)];
	const double Sprint = Lage.Gewicht[Nr(EIguClip::Sprint)];
	const double Stelle = 2.0 * UE_DOUBLE_PI * Lage.StandAbstand[0];
	// „L“ liegt bei minus X.
	const double Drehen = -(Lauf * ArmLauf.HuefteDrehen + Sprint * ArmSprint.HuefteDrehen) * FMath::Cos(Stelle + 0.5 * UE_DOUBLE_PI);
	const double Kippen = (Lauf * ArmLauf.HuefteKippen + Sprint * ArmSprint.HuefteKippen) * FMath::Cos(Stelle);
	const double Seitlich = FMath::RadiansToDegrees(FMath::Atan2(-BlickVorn.X, BlickVorn.Y)) * Lage.BlickHalten;
	const double Gieren[5] = {Drehen, 0.4 * Drehen, 0.0, -0.5 * Seitlich, -Seitlich};
	const double Rollen[5] = {Kippen, 0.3 * Kippen, 0.0, 0.0, 0.0};

	// Im Clip dreht sich der ganze Brustkorb bei jedem Schritt mit. Ein Sprinter hält ihn fast gerade, er geht nur leicht mit dem vorderen Arm, gegen die Hüfte.
	// Schon ein halb gedrückter Stick bringt viel Drehung aus dem Laufclip mit. Darum greift das früh und auch beim Gehen.
	const double Gehen = Lage.Gewicht[Nr(EIguClip::Gehen)];
	// Auch im Sprung bleibt sie vorn, sonst schlägt sie beim Wechsel der Clips herum.
	const double Luft = Lage.Gewicht[Nr(EIguClip::Absprung)] + Lage.Gewicht[Nr(EIguClip::Luft)] + Lage.Gewicht[Nr(EIguClip::Landen)];
	const double Gang = Gehen + Lauf + Sprint + Luft;
	const double Ruhig = Sanft(0.0, 0.5, Gang) * Lage.BrustRuhig;
	const double BrustWeite = 0.5 * Lage.BrustDrehen * (Gehen * BrustGehen + Lauf * ArmLauf.BrustAnteil + Sprint * ArmSprint.BrustAnteil) / FMath::Max(Gang, 0.01);
	const double BrustGier = FMath::DegreesToRadians(BrustWeite * FMath::Cos(ArmTakt(Lage, 0)));
	const FVector BrustQuer(FMath::Cos(BrustGier), FMath::Sin(BrustGier), 0.0);
	FVector HuefteQuer = FVector::XAxisVector;

	FQuat Eltern = FQuat::Identity;
	for (int32 I = 0; I < 5; ++I)
	{
		FQuat Neu = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(Grad[I])) * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Gieren[I]))
			* FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Rollen[I])) * Vorher[I];
		// Quer ist die Linie von links nach rechts durch dieses Glied. Der Bauch liegt zwischen Hüfte und Brust, der Hals zwischen Brust und Blick.
		const FVector Quer = (Neu * RuheGlied[I].Inverse()).RotateVector(FVector::XAxisVector);
		if (I == 0)
		{
			// Im Gehclip dreht die Hüfte verkehrt herum, zusammen mit der Brust. Beim Menschen geht sie mit dem vorderen Bein vor.
			const double HuefteGier = FMath::DegreesToRadians(-HuefteGehen * FMath::Cos(Stelle + 0.5 * UE_DOUBLE_PI));
			const FVector Soll = FVector(FMath::Cos(HuefteGier), FMath::Sin(HuefteGier), Quer.Z).GetSafeNormal();
			const FQuat Dazu = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Quer, Soll), 0.9 * Gehen * Lage.BrustRuhig);
			Neu = Dazu * Neu;
			HuefteQuer = Dazu.RotateVector(Quer);
		}
		else if (I < 4 && Ruhig > 0.0)
		{
			const FVector Soll = I == 1 ? (0.3 * HuefteQuer + 0.7 * BrustQuer).GetSafeNormal() : I == 2 ? BrustQuer : (BrustQuer + FVector::XAxisVector).GetSafeNormal();
			Neu = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Quer, Soll), Ruhig) * Neu;
		}
		if (I == 2 && Lage.BrustRuhig > 0.f)
		{
			// Beim Antritt wechselt die Standpose in zwei, drei Bildern zum Lauf. Die Brust kommt weich nach.
			const FVector Jetzt = (Neu * RuheGlied[I].Inverse()).RotateVector(FVector::XAxisVector);
			const double Gier = FMath::Atan2(Jetzt.Y, Jetzt.X);
			const double Weit = FMath::DegreesToRadians(FMath::Max(BrustTempo, BrustTempoJeGrad * Lage.BrustDrehen)) * Lage.Bildzeit;
			const double Darf = bBrustBekannt ? FMath::Clamp(Gier, LetzteBrust - Weit, LetzteBrust + Weit) : Gier;
			Neu = FQuat(FVector::ZAxisVector, Darf - Gier) * Neu;
			LetzteBrust = Darf;
			bBrustBekannt = true;
		}
		Ausgabe.Pose[Kette[I]].SetRotation((Eltern.Inverse() * Neu).GetNormalized());
		Eltern = Neu;
	}
}

void FIguLaufProxy::FuehreArme(FPoseContext& Ausgabe) const
{
	const double Lauf = Lage.Gewicht[Nr(EIguClip::Laufen)];
	const double Sprint = Lage.Gewicht[Nr(EIguClip::Sprint)];
	const double Stark = (Lauf + Sprint) * Lage.ArmeFuehren;
	if (Stark < 0.01)
	{
		return;
	}
	const auto Misch = [Lauf, Sprint](double FArmzug::* Wert) { return (Lauf * ArmLauf.*Wert + Sprint * ArmSprint.*Wert) / (Lauf + Sprint); };
	const double Mehr = 1.0 + 0.18 * Lage.Vollgas;

	const FBoneContainer& Knochen = Ausgabe.Pose.GetBoneContainer();
	const auto InRuhe = [&Knochen](FCompactPoseBoneIndex Stelle) { return RuheImNetz(Knochen, Stelle); };

	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Ausgabe.Pose);
	const int32 BrustStelle = Knochen.GetPoseBoneIndexForBoneName(Rumpf[2]);
	if (BrustStelle == INDEX_NONE)
	{
		return;
	}
	const FCompactPoseBoneIndex Brust = Knochen.MakeCompactPoseIndex(FMeshPoseBoneIndex(BrustStelle));
	// Die Arme hängen am Rumpf: Was er sich neigt und dreht, machen sie mit.
	const FQuat RumpfDrehung = Pose.GetComponentSpaceTransform(Brust).GetRotation() * InRuhe(Brust).GetRotation().Inverse();

	for (int32 Seite = 0; Seite < 2; ++Seite)
	{
		TArray<FCompactPoseBoneIndex, TInlineAllocator<4>> Teil;
		for (const FName& Name : Arme[Seite])
		{
			const int32 Stelle = Knochen.GetPoseBoneIndexForBoneName(Name);
			if (Stelle == INDEX_NONE)
			{
				return;
			}
			Teil.Add(Knochen.MakeCompactPoseIndex(FMeshPoseBoneIndex(Stelle)));
		}

		const double Takt = ArmTakt(Lage, Seite);
		const double Schwung = -FMath::Cos(Takt);
		// Der Ellbogen öffnet sich erst, wenn der Arm nach unten durchzieht, und schließt vorn. Darum läuft er etwas nach.
		const double Nach = -FMath::Cos(Takt - 0.35);
		const double Oben = FMath::DegreesToRadians(Misch(&FArmzug::Mitte) + Mehr * Misch(&FArmzug::Weite) * Schwung);
		// Auf dem Weg nach hinten streckt sich der Arm an der Hüfte etwas. Sonst stünden beim Durchschwingen beide Unterarme nach vorn.
		const double Runter = FMath::Max(0.0, -FMath::Sin(Takt));
		const double Beugen = FMath::DegreesToRadians(Misch(&FArmzug::Ellbogen) + Misch(&FArmzug::EllbogenWeite) * Nach - 30.0 * Runter);
		const double Weg = FMath::DegreesToRadians(Misch(&FArmzug::Abspreizen) - 4.0 * Schwung);
		// Vorn geht die Faust zur Körpermitte, hinten an der Hüfte vorbei, nie hinter den Rücken.
		const double Ein = FMath::DegreesToRadians(Misch(&FArmzug::Einwaerts) * (0.25 + 1.05 * Schwung));

		const FTransform RuheOben = InRuhe(Teil[1]);
		const FTransform RuheUnten = InRuhe(Teil[2]);
		const FVector RuheHand = InRuhe(Teil[3]).GetLocation();
		const double Aussen = RuheOben.GetLocation().X > 0.0 ? 1.0 : -1.0;
		const FVector Oberarm = RumpfDrehung.RotateVector(FVector(Aussen * FMath::Sin(Weg), FMath::Sin(Oben) * FMath::Cos(Weg), -FMath::Cos(Oben) * FMath::Cos(Weg)));
		const FVector Unterarm = RumpfDrehung.RotateVector(FVector(-Aussen * FMath::Sin(Ein), FMath::Sin(Oben + Beugen) * FMath::Cos(Ein), -FMath::Cos(Oben + Beugen) * FMath::Cos(Ein)));
		const FVector Achse = (Oberarm ^ Unterarm).GetSafeNormal();

		// In Ruhe ist der Ellbogen leicht nach vorn gebeugt. Daraus ergibt sich, wo am Knochen das Scharnier sitzt.
		const FVector RuheOberarm = (RuheUnten.GetLocation() - RuheOben.GetLocation()).GetSafeNormal();
		const FVector RuheUnterarm = (RuheHand - RuheUnten.GetLocation()).GetSafeNormal();
		const FVector RuheAchse = (RuheOberarm ^ RuheUnterarm).GetSafeNormal();
		if (Achse.IsNearlyZero() || RuheAchse.IsNearlyZero())
		{
			return;
		}
		const FQuat ObenSoll = Drehe(RuheOberarm, RuheAchse, Oberarm, Achse) * RuheOben.GetRotation();
		const FQuat UntenSoll = Drehe(RuheUnterarm, RuheAchse, Unterarm, Achse) * RuheUnten.GetRotation();

		// Auch das Schlüsselbein zieht im Clip hoch wie beim Flattern. Näher an die Ruhe.
		const FQuat SchulterAlt = Ausgabe.Pose[Teil[0]].GetRotation();
		const FQuat SchulterLokal = FQuat::Slerp(SchulterAlt, Knochen.GetRefPoseTransform(Teil[0]).GetRotation(), 0.9 * Stark);
		const FQuat SchulterEltern = Pose.GetComponentSpaceTransform(Teil[0]).GetRotation() * SchulterAlt.Inverse();
		// Die Brust bleibt ruhig, die Kraft kommt aus der Schulter: Sie schiebt mit dem Arm nach vorn und zieht mit ihm zurück.
		const FQuat Schub(FVector::ZAxisVector, FMath::DegreesToRadians(Aussen * Misch(&FArmzug::Schulter) * Schwung * Stark));
		const FQuat SchulterNeu = RumpfDrehung * Schub * RumpfDrehung.Inverse() * SchulterEltern * SchulterLokal;
		const FQuat ObenNeu = FQuat::Slerp(SchulterNeu * Ausgabe.Pose[Teil[1]].GetRotation(), ObenSoll, Stark);
		const FQuat UntenNeu = FQuat::Slerp(ObenNeu * Ausgabe.Pose[Teil[2]].GetRotation(), UntenSoll, Stark);
		Ausgabe.Pose[Teil[0]].SetRotation((SchulterEltern.Inverse() * SchulterNeu).GetNormalized());
		Ausgabe.Pose[Teil[1]].SetRotation((SchulterNeu.Inverse() * ObenNeu).GetNormalized());
		Ausgabe.Pose[Teil[2]].SetRotation((ObenNeu.Inverse() * UntenNeu).GetNormalized());
	}
}

void FIguLaufProxy::FuehreHaende(FPoseContext& Ausgabe) const
{
	FHand Hand = {0.0, 0.0, 0.0};
	double Summe = 0.0;
	for (int32 I = 0; I < IguClipZahl; ++I)
	{
		Hand.Offen += Lage.Gewicht[I] * Haende[I].Offen;
		Hand.Flach += Lage.Gewicht[I] * Haende[I].Flach;
		Hand.Gelenk += Lage.Gewicht[I] * Haende[I].Gelenk;
		Summe += Lage.Gewicht[I];
	}
	if (Lage.HaendeFuehren <= 0.f || Summe <= 0.0)
	{
		return;
	}
	const double Offen = Hand.Offen / Summe;
	const double Flach = Hand.Flach / Summe;

	const FBoneContainer& Knochen = Ausgabe.Pose.GetBoneContainer();
	const auto Finde = [&Knochen](const FName& Name)
	{
		const int32 Stelle = Knochen.GetPoseBoneIndexForBoneName(Name);
		return Stelle == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Knochen.MakeCompactPoseIndex(FMeshPoseBoneIndex(Stelle));
	};
	for (int32 Seite = 0; Seite < 2; ++Seite)
	{
		const FCompactPoseBoneIndex HandStelle = Finde(Arme[Seite][3]);
		const FCompactPoseBoneIndex Knoechel = Finde(Finger[Seite][2][0]);
		if (!HandStelle.IsValid())
		{
			continue;
		}
		if (!Knoechel.IsValid())
		{
			// In groben Detailstufen fehlen die Finger. Das Handgelenk bleibt trotzdem gerade.
			Ausgabe.Pose[HandStelle].SetRotation(FQuat::Slerp(Ausgabe.Pose[HandStelle].GetRotation(), Knochen.GetRefPoseTransform(HandStelle).GetRotation(), Hand.Gelenk / Summe).GetNormalized());
			continue;
		}
		// In Ruhe ist die Hand offen, die Finger leicht gekrümmt und gespreizt. Flach heißt: gerade und geschlossen wie eine Klinge.
		const FTransform RuheHand = RuheImNetz(Knochen, HandStelle);
		const FVector KnoechelOrt = RuheImNetz(Knochen, Knoechel).GetLocation();
		const FVector Laengs = (KnoechelOrt - RuheHand.GetLocation()).GetSafeNormal();
		// Die Knöchel stehen weiter auseinander, als die Finger dick sind. Darum laufen die Finger leicht aufeinander zu.
		const FVector Treffpunkt = KnoechelOrt + Laengs * FingerTreffen;
		// In Ruhe ist das Handgelenk leicht gebeugt. Für die flache Hand liegt die Mittelhand in einer Linie mit dem Unterarm.
		const FTransform RuheUnterarm = RuheImNetz(Knochen, Knochen.GetParentBoneIndex(HandStelle));
		const FVector Unterarm = (RuheHand.GetLocation() - RuheUnterarm.GetLocation()).GetSafeNormal();
		const FQuat HandGerade = FQuat::FindBetweenNormals(Laengs, FMath::Lerp(Laengs, Unterarm, Flach).GetSafeNormal()) * RuheHand.GetRotation();
		const FQuat HandLokal = RuheUnterarm.GetRotation().Inverse() * HandGerade;
		Ausgabe.Pose[HandStelle].SetRotation(FQuat::Slerp(Ausgabe.Pose[HandStelle].GetRotation(), HandLokal, Hand.Gelenk / Summe).GetNormalized());

		for (int32 F = 0; F < 5; ++F)
		{
			// Der Daumen liegt nur locker an.
			const double Anlegen = F == 0 ? 0.5 * Flach : Flach;
			const FCompactPoseBoneIndex Wurzel = Finde(Finger[Seite][F][0]);
			const FVector Ziel = F == 0 || !Wurzel.IsValid() ? Laengs : (Treffpunkt - RuheImNetz(Knochen, Wurzel).GetLocation()).GetSafeNormal();
			FQuat Eltern = RuheHand.GetRotation();
			for (int32 Glied = 0; Glied < 3; ++Glied)
			{
				const FCompactPoseBoneIndex Stelle = Finde(Finger[Seite][F][Glied]);
				if (!Stelle.IsValid())
				{
					break;
				}
				FQuat Lokal = Knochen.GetRefPoseTransform(Stelle).GetRotation();
				const FCompactPoseBoneIndex Naechstes = Glied < 2 ? Finde(Finger[Seite][F][Glied + 1]) : FCompactPoseBoneIndex(INDEX_NONE);
				if (Naechstes.IsValid())
				{
					const FTransform Ort = RuheImNetz(Knochen, Stelle);
					const FVector Richtung = (RuheImNetz(Knochen, Naechstes).GetLocation() - Ort.GetLocation()).GetSafeNormal();
					const FQuat Neu = FQuat::FindBetweenNormals(Richtung, FMath::Lerp(Richtung, Ziel, Anlegen).GetSafeNormal()) * Ort.GetRotation();
					Lokal = Eltern.Inverse() * Neu;
					Eltern = Neu;
				}
				Ausgabe.Pose[Stelle].SetRotation(FQuat::Slerp(Ausgabe.Pose[Stelle].GetRotation(), Lokal, Offen).GetNormalized());
			}
		}
	}
}

void FIguLaufProxy::SetzeKoerper(FPoseContext& Ausgabe, const FCompactPose& Original)
{
	const FBoneContainer& Knochen = Ausgabe.Pose.GetBoneContainer();
	const auto Finde = [&Knochen](const FName Name)
	{
		const int32 Stelle = Knochen.GetPoseBoneIndexForBoneName(Name);
		return Stelle == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Knochen.MakeCompactPoseIndex(FMeshPoseBoneIndex(Stelle));
	};
	TArray<FCompactPoseBoneIndex, TInlineAllocator<8>> Bein;
	for (int32 Seite = 0; Seite < 2; ++Seite)
	{
		for (const FName& Name : Beine[Seite])
		{
			Bein.Add(Finde(Name));
			if (!Bein.Last().IsValid())
			{
				return;
			}
		}
	}
	const auto Teil = [&Bein](int32 Seite, int32 Nummer) { return Bein[Seite * 4 + Nummer]; };
	const FCompactPoseBoneIndex Becken(0);
	const double BeckenRuhe = Knochen.GetRefPoseTransform(Becken).GetLocation().Z;
	const float Haftung = Lage.Bodenhaftung;
	const float Geht = Haftung * (1.f - Lage.Gewicht[Nr(EIguClip::Stehen)]);

	// 1. Wohin die Füße sollen. Im Netz zeigt +Y nach vorn, der Nullpunkt liegt zwischen den Füßen am Boden.
	FVector Fuss[2];
	FVector Ballen[2];
	FQuat FussDrehung[2];
	FQuat ZehenDrehung[2];
	double Laenge[2];
	/** 1, solange der Fuß steht oder er ganz stillsteht. Nur dann darf das Becken für ihn nachgeben. */
	double Traegt[2] = {1.0, 1.0};
	double Strecken[2] = {};
	{
		FCSPose<FCompactPose> Vorher;
		Vorher.InitPose(Original);
		for (int32 Seite = 0; Seite < 2; ++Seite)
		{
			const FVector Huefte = Vorher.GetComponentSpaceTransform(Teil(Seite, 0)).GetLocation();
			const FVector Knie = Vorher.GetComponentSpaceTransform(Teil(Seite, 1)).GetLocation();
			const FTransform FussOrt = Vorher.GetComponentSpaceTransform(Teil(Seite, 2));
			const FTransform ZehenOrt = Vorher.GetComponentSpaceTransform(Teil(Seite, 3));
			Fuss[Seite] = FussOrt.GetLocation();
			const FVector ZumBallen = ZehenOrt.GetLocation() - Fuss[Seite];
			Laenge[Seite] = (FVector::Dist(Huefte, Knie) + FVector::Dist(Knie, Fuss[Seite])) * FMath::Lerp(0.998, 0.985, static_cast<double>(Geht));

			const double Mass = FMath::Lerp(1.f, Lage.Schrittmass, Geht);
			// Der kürzere Schritt gilt nur am Boden. Im Schwung behält das Bein seine Weite, sonst fehlen Kniehub und Ferse am Gesäß.
			const double ImStand = FMath::SmoothStep(-Lage.StandVor * 2.6, -Lage.StandVor * 1.3, static_cast<double>(Lage.StandAbstand[Seite]))
				* (1.0 - FMath::SmoothStep(Lage.StandNach + 0.02, Lage.StandNach + 0.16, static_cast<double>(Lage.StandAbstand[Seite])));
			const double Frei = (0.9 * Lage.Gewicht[Nr(EIguClip::Sprint)] + 0.5 * Lage.Gewicht[Nr(EIguClip::Laufen)]) * (1.0 - ImStand);
			Fuss[Seite].Y *= FMath::Lerp(Mass, FMath::Max(Mass, 1.0), Frei);

			// Am Boden wandert der Ballen unter dem Körper genau so schnell nach hinten, wie der Körper nach vorn kommt.
			if (Lage.StandVor > 0.f)
			{
				const double Stelle = Lage.StandAbstand[Seite];
				const double Vor = Lage.StandVor;
				const double Nach = Lage.StandNach;
				const double NichtGehen = 1.f - Lage.Gewicht[Nr(EIguClip::Gehen)];
				// Im Sprint setzt ein Fuß im Clip nie ganz auf. Im Stand gehört der Ballen auf den Boden.
				const double Unten = FMath::SmoothStep(-Vor * 1.25, -Vor * 0.6, Stelle) * (1.0 - FMath::SmoothStep(Nach * 0.95, Nach + 0.05, Stelle));
				const double Senken = (BallenRuhe - ZehenOrt.GetLocation().Z) * Unten * Geht * NichtGehen;
				Fuss[Seite].Z += Senken;

				const double Fenster = FMath::SmoothStep(-Vor * 1.7, -Vor, Stelle) * (1.0 - FMath::SmoothStep(Nach, Nach + (NichtGehen > 0.5 ? 0.09 : 0.16), Stelle));
				// Auch kurz davor und danach: Wer tief ist, muss schon im Tempo des Bodens sein, sonst wischt der Fuß beim Aufsetzen.
				// Es zählt die Höhe nach dem Senken. Beim Gehen schwingt der Fuß tief durch, da gilt das nicht.
				const double Hoehe = ZehenOrt.GetLocation().Z + Senken - BallenRuhe;
				const double Tief = (1.0 - FMath::SmoothStep(4.0, 9.0, Hoehe)) * FMath::SmoothStep(-Vor * 2.6, -Vor * 1.8, Stelle) * (1.0 - FMath::SmoothStep(Nach + 0.04, Nach + 0.10, Stelle));
				const double Fest = FMath::Max(Fenster, Tief) * Geht;
				// Der Abstand vom Gelenk zum Ballen muss hier fest sein. Im Clip ändert er sich beim Abrollen, und der Ballen würde mitrutschen.
				const double Flach = ZumBallen.Size() * 0.87;
				const double Soll = Lage.BallenMitte[Seite] * Mass + Flach * (1.0 - Mass) - Lage.DoppelschrittCm * Lage.StandAbstand[Seite];
				Fuss[Seite].Y = FMath::Lerp(Fuss[Seite].Y, Soll - ZumBallen.Y, Fest);
				Fuss[Seite].X = FMath::Lerp(Fuss[Seite].X, Lage.BallenSeite[Seite] - ZumBallen.X, Fest);
				// Beim Abdruck streckt sich das Bein nach hinten und die Ferse steigt. Das Becken sackt dafür nicht ab.
				const double Last = Unten * FMath::Lerp(1.0, 1.0 - FMath::SmoothStep(0.04, 0.10, Stelle), NichtGehen);
				Traegt[Seite] = FMath::Lerp(1.0, Last, static_cast<double>(Geht));
				Strecken[Seite] = FussStrecken * NichtGehen * Geht * FMath::SmoothStep(Nach - 0.02, Nach + 0.05, Stelle) * (1.0 - FMath::SmoothStep(Nach + 0.10, Nach + 0.22, Stelle));
			}

			const FQuat Schraege = FQuat::Slerp(FQuat::Identity, Lage.FussNeigung[Seite], Haftung);
			// Der Ballen gehört auf den Boden, das Gelenk richtet sich danach. Quer zum Hang säße der Fuß sonst zu tief oder zu hoch.
			Ballen[Seite] = Fuss[Seite] + ZumBallen + FVector(0.0, 0.0, Lage.FussHoehe[Seite] * Haftung);
			Fuss[Seite] = Ballen[Seite] - Schraege.RotateVector(ZumBallen);
			// Beim Stehenbleiben mischen sich Laufschritt und Standpose. Je nach Moment lägen die Füße weit auseinander, darum hier ein Höchsttempo.
			if (Lage.bSetztNach)
			{
				const FVector Gebremst = LetzterFuss[Seite] + (Fuss[Seite] - LetzterFuss[Seite]).GetClampedToMaxSize(NachsetzTempo * Lage.Bildzeit);
				Ballen[Seite] += Gebremst - Fuss[Seite];
				Fuss[Seite] = Gebremst;
			}
			LetzterFuss[Seite] = Fuss[Seite];
			FussDrehung[Seite] = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Strecken[Seite])) * Schraege * FussOrt.GetRotation();
			ZehenDrehung[Seite] = Schraege * ZehenOrt.GetRotation();
		}
	}

	// 2. Das Becken. Es ist die Wurzel und nimmt den ganzen Körper mit. Der Clip hüpft zu stark, darum bleibt es näher an der Ruhehöhe.
	// Danach neigt sich alles um die Füße.
	const FQuat Neigung = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Lage.Vorlehnen)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-Lage.Kurvenlage));
	FTransform Mitte = Ausgabe.Pose[Becken];
	FVector BeckenOrt = Mitte.GetLocation();
	BeckenOrt.Z = BeckenRuhe + (BeckenOrt.Z - BeckenRuhe) * FMath::Lerp(1.f, Lage.Wippen, Haftung) + 2.0 * Lage.Gewicht[Nr(EIguClip::Sprint)] * Haftung;
	Mitte.SetLocation(Neigung.RotateVector(BeckenOrt) + FVector(0.0, 0.0, Lage.Ausgleich));
	Mitte.SetRotation(Neigung * Mitte.GetRotation());
	Ausgabe.Pose[Becken] = Mitte;

	// 3. Reicht ein Bein nicht: Hinten hebt sich die Ferse über den Ballen. Was dann noch fehlt, gibt das Becken nach.
	double Tiefer = 0.0;
	{
		FCSPose<FCompactPose> Geneigt;
		Geneigt.InitPose(Ausgabe.Pose);
		for (int32 Seite = 0; Seite < 2; ++Seite)
		{
			const FVector Huefte = Geneigt.GetComponentSpaceTransform(Teil(Seite, 0)).GetLocation();
			const FVector VomBallen = Fuss[Seite] - Ballen[Seite];
			if (Geht > 0.5f && Fuss[Seite].Y < Huefte.Y && FVector::Dist(Huefte, Fuss[Seite]) > Laenge[Seite])
			{
				double Zuwenig = 0.0;
				double Genug = FerseHoch;
				for (int32 Runde = 0; Runde < 8; ++Runde)
				{
					const double Probe = (Zuwenig + Genug) * 0.5;
					const FVector Ort = Ballen[Seite] + FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Probe)).RotateVector(VomBallen);
					(FVector::Dist(Huefte, Ort) > Laenge[Seite] ? Zuwenig : Genug) = Probe;
				}
				const FQuat Heben(FVector::XAxisVector, FMath::DegreesToRadians(-Genug * FMath::GetMappedRangeValueClamped(FVector2D(0.5, 0.8), FVector2D(0.0, 1.0), Geht)));
				Fuss[Seite] = Ballen[Seite] + Heben.RotateVector(VomBallen);
				FussDrehung[Seite] = Heben * FussDrehung[Seite];
			}
			const FVector Weg = Huefte - Fuss[Seite];
			const double Flach = Weg.SizeSquared2D();
			const double Reicht = FMath::Square(Laenge[Seite]);
			Tiefer = FMath::Max(Tiefer, Traegt[Seite] * (Reicht > Flach ? Weg.Z - FMath::Sqrt(Reicht - Flach) : BeckenTiefer));
		}
	}
	// In der Ebene gilt das sofort, sonst rutscht der Fuß. Auf Stufen springt der nötige Wert von Tritt zu Tritt, da folgt das Becken weich.
	Tiefer = FMath::Clamp(Tiefer, 0.0, BeckenTiefer);
	const double Jetzt = FMath::Clamp((FMath::Abs(Lage.FussHoehe[0]) + FMath::Abs(Lage.FussHoehe[1]) + FMath::Abs(Lage.Ausgleich)) / 10.0, 0.0, 1.0);
	Uneben = FMath::Max(Jetzt, Uneben - 1.2 * Lage.Bildzeit);
	Abgesenkt = FMath::Lerp(Tiefer, FMath::FInterpTo(Abgesenkt, Tiefer, static_cast<double>(Lage.Bildzeit), 6.0), Uneben);
	Ausgabe.Pose[Becken].AddToTranslation(FVector(0.0, 0.0, -Abgesenkt * Haftung));

	// 4. Beine so beugen, dass die Füße am Ziel sind. Die Zehen bleiben flach, auch wenn die Ferse steigt.
	FCSPose<FCompactPose> Neu;
	Neu.InitPose(Ausgabe.Pose);
	TArray<FBoneTransform, TInlineAllocator<8>> Fertig;
	for (int32 Seite = 0; Seite < 2; ++Seite)
	{
		FTransform HuefteOrt = Neu.GetComponentSpaceTransform(Teil(Seite, 0));
		FTransform KnieOrt = Neu.GetComponentSpaceTransform(Teil(Seite, 1));
		FTransform FussOrt = Neu.GetComponentSpaceTransform(Teil(Seite, 2));
		const FVector Knierichtung = KnieOrt.GetLocation() + FVector(0.0, 40.0, 0.0);
		FVector Hin = FMath::Lerp(FussOrt.GetLocation(), Fuss[Seite], Haftung);
		// Nie ganz durchstrecken: Was dann noch fehlt, löst sich der Fuß eben vom Boden.
		const FVector Strecke = Hin - HuefteOrt.GetLocation();
		if (Strecke.Size() > Laenge[Seite])
		{
			Hin = HuefteOrt.GetLocation() + Strecke.GetSafeNormal() * Laenge[Seite];
		}
		AnimationCore::SolveTwoBoneIK(HuefteOrt, KnieOrt, FussOrt, Knierichtung, Hin, false, 1.0, 1.0);
		FussOrt.SetRotation(FQuat::Slerp(FussOrt.GetRotation(), FussDrehung[Seite], Haftung));
		FTransform ZehenOrt = Ausgabe.Pose[Teil(Seite, 3)] * FussOrt;
		ZehenOrt.SetRotation(FQuat::Slerp(ZehenOrt.GetRotation(), ZehenDrehung[Seite], Haftung));
		Fertig.Add(FBoneTransform(Teil(Seite, 0), HuefteOrt));
		Fertig.Add(FBoneTransform(Teil(Seite, 1), KnieOrt));
		Fertig.Add(FBoneTransform(Teil(Seite, 2), FussOrt));
		Fertig.Add(FBoneTransform(Teil(Seite, 3), ZehenOrt));
	}
	Fertig.Sort(FCompareBoneTransformIndex());
	Neu.SafeSetCSBoneTransforms(Fertig);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Neu), Ausgabe.Pose);
}
