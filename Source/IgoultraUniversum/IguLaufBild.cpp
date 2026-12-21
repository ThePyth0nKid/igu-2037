// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguLaufBild.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "AnimationRuntime.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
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
		/** Dahinter. Davor stehen Ordner und Kürzel der Figur. */
		const TCHAR* Name;
		bool bSchleife;
	};

	const FClipOrt Orte[IguClipZahl] = {
		{TEXT("A_Stehen"), true},
		{TEXT("A_Gehen"), true},
		{TEXT("A_Laufen"), true},
		{TEXT("A_Sprint"), true},
		{TEXT("Jump_Start"), false},
		{TEXT("Jump_Loop"), true},
		{TEXT("Jump_Land"), false},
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
	/** Weiter als so viele cm und Grad hält kein Fuß seinen Platz, dann rutscht er mit. Das gibt es nur bei einer Kehre im vollen Lauf. */
	constexpr double HaltWeite = 38.0;
	// Weiter als rund 20 Grad dreht sich kein Fuß gegen sein Schienbein. Bei 45 stand er in der Kehre sichtbar verdreht.
	constexpr double HaltGier = 22.0;
	/** So weit darf sich die hintere Ferse heben, in Grad. */
	constexpr double FerseHoch = 62.0;
	/** So schnell hebt und senkt sie sich beim Bremsen und Nachsetzen, in Grad je Sekunde. */
	constexpr double FersenTempo = 380.0;
	/** So weit streckt sich der Fuß gleich nach dem Abdruck, in Grad. */
	constexpr double FussStrecken = 30.0;

	/** So viel vom Auf und Ab der Aufnahme fällt beim Gehen weg. Beim Menschen sind es 3 bis 5 cm. */
	constexpr double GehWippenWeg = 0.3;
	/** Der Läufer der Aufnahme schlägt die Ferse höher, als man es bei 4,5 m/s tut. So viel davon bleibt. */
	constexpr double FersenhubLaufen = 0.86;
	/** Im Sprint darf es etwas mehr sein, das hebt auch das Knie. */
	constexpr double FersenhubSprint = 1.04;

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
	// Vorbild sind Sprinter mit offener Hand: vorn die Hand vor der eigenen Schulter und höchstens auf Kinnhöhe, hinten der Ellbogen hoch und fest, die Hand an der Hüfte.
	// Bis 20.12.2026 ging sie vorn auf Augenhöhe und 10 cm neben die Körpermitte, von vorn stand sie vor dem Gesicht.
	// Der Ellbogen ist vorn enger als hinten, darum ist seine Weite negativ.
	constexpr FArmzug ArmSprint = {4.0, 54.0, 97.0, -4.0, 9.0, -4.0, 11.0, 4.5, 1.0, 6.0};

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

	/** So weit vor dem Knöchel träfen sich die gestreckten Finger höchstens, in cm. Je breiter die Hand und je kürzer die Finger, desto früher. */
	constexpr double FingerTreffen = 28.0;
	/** So weit liegen die Fingerspitzen dann auseinander, in cm. So dick ist ein Finger. */
	constexpr double FingerDick = 1.45;
	/** Stärker darf das Handgelenk in Ruhe nicht knicken, in Grad. */
	constexpr double HandKnick = 8.0;

	/** So viel Luft bleibt zwischen Hand oder Ärmel und der Hülle des Rumpfes, in cm. */
	constexpr double KleidLuft = 1.5;
	/** Halbe Breite der Hand an den Knöcheln und halbe Dicke der Fingerspitze, in cm. */
	constexpr double HandBreit = 4.5;
	constexpr double FingerSpitze = 1.2;
	/** Über und unter der letzten Scheibe gilt sie noch so weit ganz und läuft dann so weit aus, in cm. */
	constexpr double HuelleGilt = 4.0;
	constexpr double HuelleAuslauf = 6.0;
	/** Weiter spreizt die Kleidung keinen Arm ab, und so schnell geht er zurück. Bogenmaß und Bogenmaß je Sekunde. */
	constexpr double KleidHoechstens = 0.61;
	constexpr double KleidZurueck = 1.5;
	/** Weiter als so viele Grad zur Seite beugt kein Knie, auch wenn die Aufnahme es zeigt. Der Sprinter der Aufnahme läuft mit 28 Grad O-Beinen. */
	constexpr double KnieSeitlich = 12.0;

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
	/** Höhe des Beckens beim Grundkörper, in cm. An ihm sind die Schrittlängen eingestellt. */
	constexpr double BeckenGrund = 94.9;

	double Sanft(double Von, double Bis, double Wert)
	{
		return FMath::SmoothStep(Von, Bis, Wert);
	}
}

// ---------------------------------------------------------------- Spielablauf

double UIguLaufBild::Doppelschritt(double Tempo)
{
	// Gehen: 116 Schritte je Minute bei 1,6 m/s, ruhig und schwer. Laufen und Sprint: Willer 2024, 4,5 m/s mit 1,54 m und 7 m/s mit 2,01 m je Schritt.
	static const FVector2D Punkte[] = {{0.0, 0.7}, {0.8, 1.05}, {1.6, 1.66}, {3.0, 2.3}, {4.5, 3.08}, {7.0, 4.02}, {9.0, 4.4}, {10.5, 4.7}};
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
	MissFigur();
	LadeClips();
}

void UIguLaufBild::MissFigur()
{
	const USkeletalMesh* Netz = GetSkelMeshComponent() ? GetSkelMeshComponent()->GetSkeletalMeshAsset() : nullptr;
	if (!Netz)
	{
		return;
	}
	// In Ruhe liegt die Sohle jeder Figur auf null.
	const FReferenceSkeleton& Knochen = Netz->GetRefSkeleton();
	const auto Hoehe = [&Knochen](const FName& Name)
	{
		const int32 Stelle = Knochen.FindBoneIndex(Name);
		return Stelle == INDEX_NONE ? 0.0 : FAnimationRuntime::GetComponentSpaceTransformRefPose(Knochen, Stelle).GetLocation().Z;
	};
	Lage.BallenRuhe = 0.5 * (Hoehe(Beine[0][3]) + Hoehe(Beine[1][3]));
	Lage.KnoechelRuhe = 0.5 * (Hoehe(Beine[0][2]) + Hoehe(Beine[1][2]));
	// Bei gleichem Tempo wächst der Schritt etwa mit der Beinlänge hoch 0,6 (Alexander 1976, gleiche Froude-Zahl).
	const double Becken = Hoehe(Rumpf[0]);
	Wuchs = FMath::Pow(FMath::Clamp(Becken / BeckenGrund, 0.7, 1.3), 0.6);
	UE_LOG(LogIgu, Display, TEXT("Körperbau: Becken %.2f, Ballen %.2f, Knöchel %.2f cm, Schritt mal %.3f"), Becken, Lage.BallenRuhe, Lage.KnoechelRuhe, Wuchs);
}

void UIguLaufBild::LadeClips()
{
	const AIguKoerper* Koerper = Cast<AIguKoerper>(TryGetPawnOwner());
	const FIguFigur Figur = Koerper ? Koerper->HoleFigur() : FIguFigur();
	bVollstaendig = true;
	for (int32 I = 0; I < IguClipZahl; ++I)
	{
		const FString Pfad = Figur.Clips + Orte[I].Name;
		Clips[I] = LoadObject<UAnimSequence>(nullptr, *(Pfad + TEXT(".") + FPaths::GetBaseFilename(Pfad)), nullptr, LOAD_NoWarn | LOAD_Quiet);
		bVollstaendig &= Clips[I] != nullptr;
	}

	FString Text;
	TArray<FString> Zeilen;
	FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / Figur.Masse));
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

	// Die Hülle des bekleideten Rumpfes. Fehlt die Datei, bleibt alles wie in der Aufnahme.
	Huelle.Reset();
	Aermel = 4.0;
	FString HuelleText;
	Zeilen.Reset();
	if (FFileHelper::LoadFileToString(HuelleText, *(FPaths::ProjectContentDir() / FString::Printf(TEXT("Daten/Huelle_%s.csv"), *Figur.Nummer.ToString()))))
	{
		HuelleText.ParseIntoArrayLines(Zeilen);
	}
	for (const FString& Zeile : Zeilen)
	{
		TArray<FString> Felder;
		Zeile.ParseIntoArray(Felder, TEXT(";"), false);
		if (Felder.Num() < 5 || Felder[0].IsEmpty() || !FChar::IsDigit(Felder[0][0]))
		{
			continue;
		}
		const auto Zahl = [&Felder](int32 Spalte) { return FCString::Atod(*Felder[Spalte].Replace(TEXT(","), TEXT("."))); };
		if (Felder[4] == TEXT("aermel"))
		{
			Aermel = Zahl(1);
			continue;
		}
		FIguScheibe& Scheibe = Huelle.AddDefaulted_GetRef();
		Scheibe.Hoehe = Zahl(0);
		Scheibe.Breite = Zahl(1);
		Scheibe.Vorn = Zahl(2);
		Scheibe.Hinten = Zahl(3);
		Scheibe.Knochen = Felder[4] == TEXT("brust") ? 2 : Felder[4] == TEXT("wirbel") ? 1 : 0;
	}
	Huelle.Sort([](const FIguScheibe& A, const FIguScheibe& B) { return A.Hoehe < B.Hoehe; });
	UE_LOG(LogIgu, Display, TEXT("Kleiderhülle %s: %d Scheiben, Ärmel %.1f cm"), *Figur.Nummer.ToString(), Huelle.Num(), Aermel);
	if (!bVollstaendig)
	{
		UE_LOG(LogIgu, Warning, TEXT("Laufbild unvollständig: Clips %s… oder %s fehlen. Die Figur steht starr."), *Figur.Clips, *Figur.Masse);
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
	const double Soll = bSchrittAnpassen ? Doppelschritt(Tempo) * Wuchs * Wert.Schrittlaenge : Eigen;
	Lage.Schrittmass = FMath::Clamp(Soll / Eigen, 0.4, 1.6);
	if (!bLuft)
	{
		// Die Schrittfrequenz ergibt sich aus Tempo und tatsächlicher Schrittlänge. Darum rutscht der stehende Fuß nicht.
		const double Weg = bSchrittAnpassen ? Tempo * Zeit : 3.0 * Zeit;
		Phase = FMath::Frac(Phase + Weg / (Eigen * Lage.Schrittmass));
	}
	if (InBewegung < 0.01 && bFuesseHalten)
	{
		// Wer steht, geht mit dem Spielbein los: Es löst sich sofort, das andere trägt.
		Phase = 0.29;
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
		// Beim Gehen steht der Fuß 62 % der Zeit (Perry und Burnfield, Gait Analysis), der Ballen aber erst, wenn er nach der Ferse aufsetzt.
		const double GehVor = bAufnahme ? 0.23 : 0.24;
		const double GehNach = bAufnahme ? 0.29 : 0.24;
		const double LaufVor = bAufnahme ? 0.14 : 0.10;
		const double LaufNach = bAufnahme ? 0.23 : 0.17;
		Lage.StandVor += Anteil * (Clip == EIguClip::Gehen ? GehVor : Clip == EIguClip::Laufen ? LaufVor : bAufnahme ? 0.10 : 0.07);
		Lage.StandNach += Anteil * (Clip == EIguClip::Gehen ? GehNach : Clip == EIguClip::Laufen ? LaufNach : bAufnahme ? 0.145 : 0.13);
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
	// Ein gezeichneter Clip hüpft, darum nimmt die Tabelle dort 0,3 davon. Eine Aufnahme wippt richtig, da heißt 0,3: so wie aufgenommen.
	Lage.Wippen = FMath::Lerp(1.0, bAufnahme ? Wert.Wippen / 0.3 : Wert.Wippen, Boden[Nr(EIguClip::Laufen)] + Boden[Nr(EIguClip::Sprint)]);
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
	const double SollRumpf[] = {bAufnahme ? Masse[Nr(EIguClip::Stehen)].Rumpf : 1.0, bAufnahme ? Masse[Nr(EIguClip::Gehen)].Rumpf : 3.0, 0.6 * Wert.Vorlehnen, Wert.Vorlehnen};
	Lage.Aufrichten = 0.f;
	Lage.BlickHalten = 0.f;
	Lage.RumpfMittel = 0.f;
	for (const EIguClip Clip : {EIguClip::Stehen, EIguClip::Gehen, EIguClip::Laufen, EIguClip::Sprint})
	{
		Lage.Aufrichten += Lage.Gewicht[Nr(Clip)] * (Masse[Nr(Clip)].Rumpf - SollRumpf[Nr(Clip)]);
		// Wer steht, darf sich umschauen. In Bewegung bleibt der Blick vorn.
		Lage.BlickHalten += Lage.Gewicht[Nr(Clip)] * (Clip == EIguClip::Stehen && bAufnahme ? 0.f : 0.85f);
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
	Lage.Aufnahme = bAufnahme ? 1.f : 0.f;
	Lage.ArmeFuehren = bArmeFuehren ? 1.f : 0.f;
	Lage.Fersenhub = Fersenhub;
	Lage.HaendeFuehren = bHaendeFuehren ? 1.f : 0.f;
	Lage.BrustRuhig = bBrustRuhig ? 1.f : 0.f;
	Lage.KleidFrei = bKleidFrei ? 1.f : 0.f;
	Lage.KnieAusClip = bKnieAusClip ? 1.f : 0.f;
	Lage.FussGierDazu = FussGierDazu;
	Lage.KreuzDazu = KreuzDazu;
	Lage.EinwaertsDazu = EinwaertsDazu;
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
	Lage.bFuesseHalten = bFuesseHalten;
	Lage.NetzOrt = GetSkelMeshComponent()->GetComponentTransform();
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
	if (Huelle.Num() != Bild.Huelle.Num() || Aermel != Bild.Aermel)
	{
		Huelle = Bild.Huelle;
		Aermel = Bild.Aermel;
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
	HalteAbstand(Ausgabe);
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
	const double Nicken = (Lage.Gewicht[Nr(EIguClip::Laufen)] + Lage.Gewicht[Nr(EIguClip::Sprint)]) * 0.8 * (1.0 - Lage.Aufnahme) * (Ist - Lage.RumpfMittel);
	const double Ganz = (Lage.Aufrichten + Nicken) / 0.78;
	double Grad[5] = {0.3 * Ganz - Lage.KreuzDazu, 0.65 * Ganz, Ganz, 0.0, 0.0};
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
	const double Gezeichnet = 1.0 - Lage.Aufnahme;
	const double Drehen = -Gezeichnet * (Lauf * ArmLauf.HuefteDrehen + Sprint * ArmSprint.HuefteDrehen) * FMath::Cos(Stelle + 0.5 * UE_DOUBLE_PI);
	const double Kippen = Gezeichnet * (Lauf * ArmLauf.HuefteKippen + Sprint * ArmSprint.HuefteKippen) * FMath::Cos(Stelle);
	const double Seitlich = FMath::RadiansToDegrees(FMath::Atan2(-BlickVorn.X, BlickVorn.Y)) * Lage.BlickHalten;
	const double Gieren[5] = {Drehen, 0.4 * Drehen, 0.0, -0.5 * Seitlich, -Seitlich};
	const double Rollen[5] = {Kippen, 0.3 * Kippen, 0.0, 0.0, 0.0};

	// Im Clip dreht sich der ganze Brustkorb bei jedem Schritt mit. Ein Sprinter hält ihn fast gerade, er geht nur leicht mit dem vorderen Arm, gegen die Hüfte.
	// Schon ein halb gedrückter Stick bringt viel Drehung aus dem Laufclip mit. Darum greift das früh und auch beim Gehen.
	const double Gehen = Lage.Gewicht[Nr(EIguClip::Gehen)];
	// Auch im Sprung bleibt sie vorn, sonst schlägt sie beim Wechsel der Clips herum.
	const double Luft = Lage.Gewicht[Nr(EIguClip::Absprung)] + Lage.Gewicht[Nr(EIguClip::Luft)] + Lage.Gewicht[Nr(EIguClip::Landen)];
	const double Gang = Gehen + Lauf + Sprint + Luft;
	// In der Aufnahme des Sprints dreht die Brust mit der Hüfte statt dagegen. Dort führt sie der Code und lässt einen Rest stehen, sonst wirkt der Rücken wie ein Brett.
	const double Ruhig = Sanft(0.0, 0.5, Gang) * Lage.BrustRuhig * FMath::Lerp(1.0, 0.9 * Sprint / FMath::Max(Gang, 0.01), static_cast<double>(Lage.Aufnahme));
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
			const FQuat Dazu = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Quer, Soll), 0.9 * Gehen * Lage.BrustRuhig * Gezeichnet);
			Neu = Dazu * Neu;
			HuefteQuer = Dazu.RotateVector(Quer);
			// Der Sprinter der Aufnahme dreht die Hüfte spät, fast zusammen mit der Brust. Im Takt der Beine zieht sie den Schritt nach vorn.
			const double SprintGier = FMath::DegreesToRadians(-ArmSprint.HuefteDrehen * FMath::Cos(Stelle + 0.5 * UE_DOUBLE_PI));
			const FVector SprintSoll = FVector(FMath::Cos(SprintGier), FMath::Sin(SprintGier), HuefteQuer.Z).GetSafeNormal();
			const FQuat ImTakt = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(HuefteQuer, SprintSoll), 0.75 * Sprint * Lage.Aufnahme * Lage.BrustRuhig);
			Neu = ImTakt * Neu;
			HuefteQuer = ImTakt.RotateVector(HuefteQuer);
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
			// Die Aufnahme dreht im Sprint von sich aus rund 24 Grad. Die Tabelle macht daraus mehr oder weniger.
			const double Gier = FMath::Atan2(Jetzt.Y, Jetzt.X) * FMath::Lerp(1.0, Lage.BrustDrehen / 24.0, Lage.Aufnahme * Sanft(0.0, 0.5, Gang) * (1.0 - Sprint));
			const double Weit = FMath::DegreesToRadians(FMath::Max(BrustTempo, BrustTempoJeGrad * Lage.BrustDrehen)) * Lage.Bildzeit;
			const double Darf = bBrustBekannt ? FMath::Clamp(Gier, LetzteBrust - Weit, LetzteBrust + Weit) : Gier;
			Neu = FQuat(FVector::ZAxisVector, Darf - FMath::Atan2(Jetzt.Y, Jetzt.X)) * Neu;
			LetzteBrust = Darf;
			bBrustBekannt = true;
		}
		Ausgabe.Pose[Kette[I]].SetRotation((Eltern.Inverse() * Neu).GetNormalized());
		Eltern = Neu;
	}
}

void FIguLaufProxy::FuehreArme(FPoseContext& Ausgabe) const
{
	// Beim Gehen und Laufen schwingen die Arme der Aufnahme von selbst richtig. Der Sprinter rudert bis 60 Grad zur Seite, darum führt sie dort der Code.
	const double Lauf = Lage.Gewicht[Nr(EIguClip::Laufen)] * (1.0 - Lage.Aufnahme);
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
		// Vollgas zieht weiter nach hinten durch, nicht höher nach vorn: Sonst steht die Hand vor dem Gesicht.
		const double Oben = FMath::DegreesToRadians(Misch(&FArmzug::Mitte) + (Schwung < 0.0 ? Mehr : 1.0) * Misch(&FArmzug::Weite) * Schwung);
		// Auf dem Weg nach hinten streckt sich der Arm an der Hüfte etwas. Sonst stünden beim Durchschwingen beide Unterarme nach vorn.
		const double Runter = FMath::Max(0.0, -FMath::Sin(Takt));
		const double Beugen = FMath::DegreesToRadians(Misch(&FArmzug::Ellbogen) + Misch(&FArmzug::EllbogenWeite) * Nach - 30.0 * Runter);
		const double Weg = FMath::DegreesToRadians(Misch(&FArmzug::Abspreizen) - 4.0 * Schwung);
		// Vorn geht die Faust zur Körpermitte, hinten an der Hüfte vorbei, nie hinter den Rücken.
		const double Ein = FMath::DegreesToRadians((Misch(&FArmzug::Einwaerts) + Lage.EinwaertsDazu) * (0.25 + 1.05 * Schwung));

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
		double Breit = 0.0;
		for (int32 F = 1; F < 4; ++F)
		{
			const FCompactPoseBoneIndex Einer = Finde(Finger[Seite][F][0]);
			const FCompactPoseBoneIndex Nachbar = Finde(Finger[Seite][F + 1][0]);
			// Quer zur Hand gemessen. Wie weit ein Knöchel weiter vorn sitzt, zählt nicht.
			Breit = Einer.IsValid() && Nachbar.IsValid() ? FMath::Max(Breit, FVector::VectorPlaneProject(RuheImNetz(Knochen, Einer).GetLocation() - RuheImNetz(Knochen, Nachbar).GetLocation(), Laengs).Size()) : Breit;
		}
		const FCompactPoseBoneIndex Spitze = Finde(Finger[Seite][2][2]);
		const double Lang = Spitze.IsValid() ? 1.25 * FVector::Dist(RuheImNetz(Knochen, Spitze).GetLocation(), KnoechelOrt) : FingerTreffen;
		const double Treffen = Breit > FingerDick * 1.05 ? FMath::Clamp(Lang / (1.0 - FingerDick / Breit), 1.2 * Lang, FingerTreffen) : FingerTreffen;
		const FVector Treffpunkt = KnoechelOrt + Laengs * Treffen;
		// In Ruhe ist das Handgelenk leicht gebeugt. Für die flache Hand liegt die Mittelhand in einer Linie mit dem Unterarm.
		const FTransform RuheUnterarm = RuheImNetz(Knochen, Knochen.GetParentBoneIndex(HandStelle));
		const FVector Unterarm = (RuheHand.GetLocation() - RuheUnterarm.GetLocation()).GetSafeNormal();
		const double Knick = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Laengs | Unterarm, -1.0, 1.0)));
		const double Gerade = FMath::Max(Flach, Knick > HandKnick ? 1.0 - HandKnick / Knick : 0.0);
		const FQuat HandGerade = FQuat::FindBetweenNormals(Laengs, FMath::Lerp(Laengs, Unterarm, Gerade).GetSafeNormal()) * RuheHand.GetRotation();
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

void FIguLaufProxy::HalteAbstand(FPoseContext& Ausgabe)
{
	// Die Arme kommen beim Gehen und Laufen aus der Aufnahme eines schmalen Läufers ohne Jacke. An einer Figur mit Jacke fuhren die Hände
	// beim Laufen bis 8 cm tief durch den Saum (gemessen am 20.12.2026). Darum hier, nach Armen und Händen, für jede Gangart.
	if (Huelle.IsEmpty() || Lage.KleidFrei <= 0.f)
	{
		KleidWinkel[0] = KleidWinkel[1] = 0.0;
		return;
	}
	const FBoneContainer& Knochen = Ausgabe.Pose.GetBoneContainer();
	const auto Finde = [&Knochen](const FName& Name)
	{
		const int32 Stelle = Knochen.GetPoseBoneIndexForBoneName(Name);
		return Stelle == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Knochen.MakeCompactPoseIndex(FMeshPoseBoneIndex(Stelle));
	};
	FCSPose<FCompactPose> Pose;
	Pose.InitPose(Ausgabe.Pose);
	// Jede Scheibe hängt an Hüfte, Wirbel oder Brust. Ein Punkt wird dorthin zurückgerechnet, wo er in der Ruhehaltung dieses Knochens läge.
	FTransform ZurRuhe[3];
	for (int32 B = 0; B < 3; ++B)
	{
		const FCompactPoseBoneIndex Stelle = Finde(Rumpf[B]);
		if (!Stelle.IsValid())
		{
			return;
		}
		ZurRuhe[B] = Pose.GetComponentSpaceTransform(Stelle).Inverse() * RuheImNetz(Knochen, Stelle);
	}
	// So viele cm fehlen einem Punkt nach außen. Die Scheibe ist eine Ellipse, um den Radius des Punktes und die Luft größer.
	const auto Fehlt = [this, &ZurRuhe](const FVector& Punkt, double Radius, double Aussen)
	{
		double Schlimmster = 0.0;
		for (int32 B = 0; B < 3; ++B)
		{
			const FVector P = ZurRuhe[B].TransformPosition(Punkt);
			const FIguScheibe* Unter = nullptr;
			const FIguScheibe* Ueber = nullptr;
			for (const FIguScheibe& Scheibe : Huelle)
			{
				if (Scheibe.Knochen != B)
				{
					continue;
				}
				if (Scheibe.Hoehe <= P.Z)
				{
					Unter = &Scheibe;
				}
				else if (!Ueber)
				{
					Ueber = &Scheibe;
				}
			}
			if (!Unter && !Ueber)
			{
				continue;
			}
			FIguScheibe Hier = Unter ? *Unter : *Ueber;
			double Gilt = 1.0;
			if (Unter && Ueber)
			{
				const double Anteil = (P.Z - Unter->Hoehe) / FMath::Max(Ueber->Hoehe - Unter->Hoehe, 0.1);
				Hier.Breite = FMath::Lerp(Unter->Breite, Ueber->Breite, Anteil);
				Hier.Vorn = FMath::Lerp(Unter->Vorn, Ueber->Vorn, Anteil);
				Hier.Hinten = FMath::Lerp(Unter->Hinten, Ueber->Hinten, Anteil);
			}
			else
			{
				Gilt = 1.0 - FMath::Clamp((FMath::Abs(P.Z - Hier.Hoehe) - HuelleGilt) / HuelleAuslauf, 0.0, 1.0);
			}
			const double Tief = 0.5 * (Hier.Vorn - Hier.Hinten) + Radius + KleidLuft;
			const double Y = (P.Y - 0.5 * (Hier.Vorn + Hier.Hinten)) / Tief;
			if (FMath::Abs(Y) >= 1.0)
			{
				continue;
			}
			Schlimmster = FMath::Max(Schlimmster, Gilt * ((Hier.Breite + Radius + KleidLuft) * FMath::Sqrt(1.0 - Y * Y) - Aussen * P.X));
		}
		return Schlimmster;
	};

	const FCompactPoseBoneIndex Brust = Finde(Rumpf[2]);
	const FQuat RumpfDrehung = Pose.GetComponentSpaceTransform(Brust).GetRotation() * RuheImNetz(Knochen, Brust).GetRotation().Inverse();
	const FVector Vorn = RumpfDrehung.RotateVector(FVector::YAxisVector);
	for (int32 Seite = 0; Seite < 2; ++Seite)
	{
		const FCompactPoseBoneIndex Oberarm = Finde(Arme[Seite][1]);
		const FCompactPoseBoneIndex Unterarm = Finde(Arme[Seite][2]);
		const FCompactPoseBoneIndex Hand = Finde(Arme[Seite][3]);
		if (!Oberarm.IsValid() || !Unterarm.IsValid() || !Hand.IsValid())
		{
			return;
		}
		const double Aussen = RuheImNetz(Knochen, Oberarm).GetLocation().X > 0.0 ? 1.0 : -1.0;
		const FVector Quer = RumpfDrehung.RotateVector(FVector::XAxisVector) * Aussen;
		const FTransform Oben = Pose.GetComponentSpaceTransform(Oberarm);
		const FVector Schulter = Oben.GetLocation();
		const FVector Ellbogen = Pose.GetComponentSpaceTransform(Unterarm).GetLocation();
		const FVector Gelenk = Pose.GetComponentSpaceTransform(Hand).GetLocation();
		TArray<TPair<FVector, double>, TInlineAllocator<4>> Punkte;
		Punkte.Emplace(0.5 * (Ellbogen + Gelenk), Aermel);
		// Die Manschette ist enger als der Ärmel am Unterarm, an beiden Figuren gemessen rund vier Fünftel.
		Punkte.Emplace(Gelenk, 0.8 * Aermel);
		const FCompactPoseBoneIndex Knoechel = Finde(Finger[Seite][2][0]);
		const FCompactPoseBoneIndex Spitze = Finde(Finger[Seite][2][2]);
		if (Knoechel.IsValid())
		{
			Punkte.Emplace(Pose.GetComponentSpaceTransform(Knoechel).GetLocation(), HandBreit);
		}
		if (Spitze.IsValid())
		{
			Punkte.Emplace(Pose.GetComponentSpaceTransform(Spitze).GetLocation(), FingerSpitze);
		}
		// Der hängende Arm geht nach außen, wenn er sich um die Achse nach vorn dreht, auf der Seite „R“ (plus x) gegen den Uhrzeigersinn.
		const double Richtung = -Aussen;
		double Winkel = 0.0;
		for (int32 Runde = 0; Runde < 3; ++Runde)
		{
			double Mehr = 0.0;
			for (const TPair<FVector, double>& Punkt : Punkte)
			{
				const FVector Arm = FQuat(Vorn, Richtung * Winkel).RotateVector(Punkt.Key - Schulter);
				const double Zuwenig = Fehlt(Schulter + Arm, Punkt.Value, Aussen);
				if (Zuwenig > 0.0)
				{
					// So viele cm geht der Punkt je Bogenmaß nach außen.
					const double Hebel = ((Vorn ^ Arm) * Richtung) | Quer;
					Mehr = FMath::Max(Mehr, Zuwenig / FMath::Max(Hebel, 12.0));
				}
			}
			Winkel = FMath::Min(Winkel + Mehr, KleidHoechstens);
		}
		KleidWinkel[Seite] = FMath::Max(Winkel, KleidWinkel[Seite] - KleidZurueck * Lage.Bildzeit);
		if (KleidWinkel[Seite] > 1e-4)
		{
			const FQuat Eltern = Pose.GetComponentSpaceTransform(Knochen.GetParentBoneIndex(Oberarm)).GetRotation();
			const FQuat Neu = FQuat(Vorn, Richtung * KleidWinkel[Seite]) * Oben.GetRotation();
			Ausgabe.Pose[Oberarm].SetRotation((Eltern.Inverse() * Neu).GetNormalized());
		}
	}
}

bool FIguLaufProxy::HoleStandplaetze(const FBoneContainer& Knochen, FFussziel (&Ziele)[2]) const
{
	FCompactPose Pose;
	FBlendedCurve Kurve;
	UE::Anim::FStackAttributeContainer Merkmale;
	Pose.SetBoneContainer(&Knochen);
	Kurve.InitFrom(Knochen);
	FAnimationPoseData Daten(Pose, Kurve, Merkmale);
	Clips[Nr(EIguClip::Stehen)]->GetAnimationPose(Daten, FAnimExtractContext(Lage.Zeit[Nr(EIguClip::Stehen)], false, {}, true));
	FCSPose<FCompactPose> ImNetz;
	ImNetz.InitPose(Pose);
	for (int32 Seite = 0; Seite < 2; ++Seite)
	{
		const int32 FussNr = Knochen.GetPoseBoneIndexForBoneName(Beine[Seite][2]);
		const int32 ZehenNr = Knochen.GetPoseBoneIndexForBoneName(Beine[Seite][3]);
		if (FussNr == INDEX_NONE || ZehenNr == INDEX_NONE)
		{
			return false;
		}
		const FTransform Fuss = ImNetz.GetComponentSpaceTransform(Knochen.MakeCompactPoseIndex(FMeshPoseBoneIndex(FussNr)));
		const FTransform Zehen = ImNetz.GetComponentSpaceTransform(Knochen.MakeCompactPoseIndex(FMeshPoseBoneIndex(ZehenNr)));
		const FQuat Schraege = FQuat::Slerp(FQuat::Identity, Lage.FussNeigung[Seite], Lage.Bodenhaftung);
		Ziele[Seite].Ballen = FVector(Zehen.GetLocation().X, Zehen.GetLocation().Y, Lage.BallenRuhe + Lage.FussHoehe[Seite] * Lage.Bodenhaftung);
		Ziele[Seite].Fuss = Ziele[Seite].Ballen + Schraege.RotateVector(Fuss.GetLocation() - Zehen.GetLocation());
		Ziele[Seite].Drehung = Schraege * Fuss.GetRotation();
		Ziele[Seite].Zehen = Schraege * Zehen.GetRotation();
	}
	return true;
}

double FIguLaufProxy::HalteFuss(int32 Seite, bool bImStand, double Beinlaenge, FFussziel& Ziel)
{
	FHalt& Ich = Halt[Seite];
	const FHalt& Anderer = Halt[1 - Seite];
	const FVector Frei = Lage.NetzOrt.TransformPosition(Ziel.Ballen);
	const double Gier = Lage.NetzOrt.Rotator().Yaw;
	const double Zeit = Lage.Bildzeit;
	if (!Lage.bFuesseHalten || !Ich.bBekannt || Lage.Bodenhaftung < 0.5f || FVector::Dist2D(Frei, Ich.Ist) > 130.0)
	{
		// In der Luft, nach einem Sprung zum Start oder im ersten Bild gibt es nichts zu halten.
		Ich = FHalt();
		Ich.bBekannt = true;
		Ich.Ort = Ich.Ist = Frei;
		Ich.Gier = Gier;
		return 0.0;
	}

	const bool bWechsel = Ich.bAnhalten != Lage.bSetztNach;
	Ich.bAnhalten = Lage.bSetztNach;
	if (bWechsel)
	{
		// Ab jetzt gilt ein anderes Ziel. Los geht es dort, wo der Fuß gerade wirklich ist.
		Ich.Versatz = Ich.Ist - Frei;
		Ich.GierVersatz = 0.0;
		Ich.Rest = (Ich.IstDrehung * Ziel.Drehung.Inverse()).GetNormalized();
		Ich.Schritt = -1.0;
		Ich.Ort = Ich.Ist;
		Ich.Gier = Gier;
	}
	const auto Setze = [&Ich]
	{
		Ich.Schritt = 0.0;
		Ich.bFest = false;
		Ich.Dauer = FMath::Clamp(Ich.Versatz.Size2D() / 170.0, 0.22, 0.38);
		Ich.VersatzVorher = Ich.Versatz;
		Ich.RestVorher = Ich.Rest;
	};

	double Gehoben = 0.0;
	if (Ich.bAnhalten)
	{
		if (bWechsel)
		{
			// Was unten ist und noch unter die Hüfte reicht, trägt. Alles andere ist schon unterwegs und setzt sich auf seinen Platz.
			const FVector VonDerHuefte = Lage.NetzOrt.InverseTransformPosition(Ich.Ist);
			Ich.bFest = Ich.Versatz.Z < 1.8 && FMath::Abs(VonDerHuefte.Y) < 0.42 * Beinlaenge;
			if (!Ich.bFest)
			{
				Setze();
			}
		}
		if (Ich.Schritt >= 0.0)
		{
			Ich.Schritt = FMath::Min(1.0, Ich.Schritt + Zeit / Ich.Dauer);
			const double Weg = 1.0 - FMath::SmoothStep(0.0, 1.0, Ich.Schritt);
			Ich.Versatz = Ich.VersatzVorher * Weg;
			Ich.Rest = FQuat::Slerp(FQuat::Identity, Ich.RestVorher, Weg);
			Gehoben = FMath::Sin(UE_DOUBLE_PI * Ich.Schritt);
			if (Ich.Schritt >= 1.0)
			{
				Ich.Schritt = -1.0;
				Ich.bFest = true;
				Gehoben = 0.0;
			}
		}
		else
		{
			const double Tiefe = FMath::FInterpConstantTo(Ich.Versatz.Z, 0.0, Zeit, 90.0);
			Ich.Versatz = FVector(Ich.Ort.X - Frei.X, Ich.Ort.Y - Frei.Y, Tiefe);
			// Die Sohle legt sich flach, die Richtung des Fußes bleibt.
			FQuat Kippen;
			FQuat Richtung;
			Ich.Rest.ToSwingTwist(FVector::ZAxisVector, Kippen, Richtung);
			Ich.Rest = FQuat::Slerp(FQuat::Identity, Kippen, FMath::Exp(-14.0 * Zeit)) * Richtung;
			const double Weit = Ich.Versatz.Size2D();
			const double WeitAnderer = Anderer.Versatz.Size2D();
			const double Schief = FMath::RadiansToDegrees(Richtung.GetAngle());
			if (Anderer.bFest && Anderer.Schritt < 0.0 && Anderer.bAnhalten && (Weit > 2.5 || Schief > 12.0) && (Weit >= WeitAnderer || WeitAnderer <= 2.5))
			{
				Setze();
			}
		}
	}
	else if (bImStand)
	{
		if (Ich.bFest)
		{
			Ich.Versatz = FVector(Ich.Ort.X - Frei.X, Ich.Ort.Y - Frei.Y, 0.0).GetClampedToMaxSize(HaltWeite) + FVector(0.0, 0.0, Ich.Versatz.Z * FMath::Exp(-14.0 * Zeit));
			Ich.GierVersatz = FMath::Clamp(FRotator::NormalizeAxis(Ich.Gier - Gier), -HaltGier, HaltGier);
		}
		Ich.bFest = true;
		Ich.Rest = FQuat::Slerp(FQuat::Identity, Ich.Rest, FMath::Exp(-14.0 * Zeit));
	}
	else
	{
		// Im Schwung holt er den Rückstand auf.
		Ich.bFest = false;
		const double Weg = FMath::Exp(-11.0 * Zeit);
		Ich.Versatz *= Weg;
		Ich.GierVersatz *= Weg;
		Ich.Rest = FQuat::Slerp(FQuat::Identity, Ich.Rest, Weg);
	}
	Ich.Ort = Frei + Ich.Versatz;
	Ich.Gier = FRotator::NormalizeAxis(Gier + Ich.GierVersatz);

	const double Hub = Gehoben * FMath::Clamp(2.0 + 0.13 * Ich.VersatzVorher.Size2D(), 2.5, 8.0);
	const FQuat Drehung = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Ich.GierVersatz)) * Ich.Rest;
	// Beim Nachsetzen löst sich zuerst die Ferse.
	const FQuat Kippen(FVector::XAxisVector, FMath::DegreesToRadians(-20.0 * Gehoben * (1.0 - FMath::Max(0.0, Ich.Schritt))));
	const FVector VomBallen = (Drehung * Kippen).RotateVector(Ziel.Fuss - Ziel.Ballen);
	Ziel.Ballen += Lage.NetzOrt.InverseTransformVector(Ich.Versatz) + FVector(0.0, 0.0, Hub);
	Ziel.Fuss = Ziel.Ballen + VomBallen;
	Ziel.Drehung = Drehung * Kippen * Ziel.Drehung;
	Ziel.Zehen = Drehung * Ziel.Zehen;
	return Gehoben;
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
	/** Wie weit jeder Fuß weg ist von dort, wo ihn der Schritt haben will. Dann hebt sich auch im Stehen die Ferse. */
	double Weg[2] = {};
	/** Wie das Bein in der Aufnahme liegt: Hüftgelenk, Knie, Knöchel, und wie Ober- und Unterschenkel und Fuß gedreht sind. */
	FVector ClipHuefte[2];
	FVector ClipKnie[2];
	FVector ClipFuss[2];
	FQuat ClipOben[2];
	FQuat ClipUnten[2];
	FQuat ClipFussDrehung[2];
	/** 1 im Schwung, 0 solange der Fuß am Boden gebraucht wird. */
	double Schwingt[2] = {};
	FFussziel Standplatz[2];
	const bool bAnhalten = Lage.bFuesseHalten && Lage.bSetztNach && HoleStandplaetze(Knochen, Standplatz);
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
			ClipHuefte[Seite] = Huefte;
			ClipKnie[Seite] = Knie;
			ClipFuss[Seite] = Fuss[Seite];
			ClipOben[Seite] = Vorher.GetComponentSpaceTransform(Teil(Seite, 0)).GetRotation();
			ClipUnten[Seite] = Vorher.GetComponentSpaceTransform(Teil(Seite, 1)).GetRotation();
			ClipFussDrehung[Seite] = FussOrt.GetRotation();
			// Am Boden zeigt der Fuß so weit auswärts wie in der Ruhehaltung der Figur. In den Aufnahmen zeigt er beim Gehen und Laufen 8 bis 20 Grad
			// nach innen und im Sprint 27 nach außen, je nachdem, wie das Skelett der Aufnahme auf den Menschen gelegt wurde. Im Schwung hängt er am Unterschenkel.
			// Das Fenster ist weiter als der Stand: Solange der Ballen noch am Boden ist, darf sich der Fuß nicht drehen.
			const double BeimGehen = Lage.Gewicht[Nr(EIguClip::Gehen)];
			const double ImSprint = Lage.Gewicht[Nr(EIguClip::Sprint)];
			const double AmBoden = FMath::SmoothStep(-Lage.StandVor * FMath::Lerp(2.6, 3.2, BeimGehen), -Lage.StandVor * FMath::Lerp(1.3, 2.2, BeimGehen), static_cast<double>(Lage.StandAbstand[Seite]))
				* (1.0 - FMath::SmoothStep(Lage.StandNach + FMath::Lerp(0.02, 0.07, BeimGehen), Lage.StandNach + FMath::Lerp(0.08, 0.13, BeimGehen), static_cast<double>(Lage.StandAbstand[Seite])));
			Schwingt[Seite] = (1.0 - AmBoden) * ImSprint;
			const FVector ClipZeh = ZehenOrt.GetLocation() - Fuss[Seite];
			const FVector RuheZeh = RuheImNetz(Knochen, Teil(Seite, 3)).GetLocation() - RuheImNetz(Knochen, Teil(Seite, 2)).GetLocation();
			const double Schief = FMath::FindDeltaAngleRadians(FMath::Atan2(RuheZeh.X, RuheZeh.Y), FMath::Atan2(ClipZeh.X, ClipZeh.Y));
			// Nur im Sprint. Beim Gehen und Laufen sah es im blinden Vergleich vom 20.12.2026 schlechter aus als die Aufnahme (10 Stimmen zu 1), dort bleibt der Fuß, wie er aufgenommen ist.
			const FQuat Gerade(FVector::ZAxisVector, Schief * Lage.KnieAusClip * ImSprint * AmBoden);
			const FVector ZumBallen = Gerade.RotateVector(ClipZeh);
			// Er dreht sich um den Ballen, nicht um den Knöchel: Der Ballen bleibt, wo die Aufnahme ihn hat, sonst rutscht er.
			Fuss[Seite] += ClipZeh - ZumBallen;
			// So lang darf das Bein höchstens werden. 0,985 hieße, das Knie bleibt immer 20 Grad gebeugt, und er schleicht. Beim Gehen streckt ein Mensch es fast ganz.
			Laenge[Seite] = (FVector::Dist(Huefte, Knie) + FVector::Dist(Knie, ClipFuss[Seite])) * FMath::Lerp(0.998, FMath::Lerp(0.985, FMath::Lerp(0.991, 0.9965, static_cast<double>(Lage.Gewicht[Nr(EIguClip::Gehen)])), static_cast<double>(Lage.Aufnahme)), static_cast<double>(Geht));

			const double Mass = FMath::Lerp(1.f, Lage.Schrittmass, Geht);
			// Der kürzere Schritt gilt nur am Boden. Im Schwung behält das Bein seine Weite, sonst fehlen Kniehub und Ferse am Gesäß.
			const double ImStand = FMath::SmoothStep(-Lage.StandVor * 2.6, -Lage.StandVor * 1.3, static_cast<double>(Lage.StandAbstand[Seite]))
				* (1.0 - FMath::SmoothStep(Lage.StandNach + 0.02, Lage.StandNach + 0.16, static_cast<double>(Lage.StandAbstand[Seite])));
			const double Frei = (0.9 * Lage.Gewicht[Nr(EIguClip::Sprint)] + 0.5 * Lage.Gewicht[Nr(EIguClip::Laufen)]) * (1.0 - ImStand);
			Fuss[Seite].Y *= FMath::Lerp(Mass, FMath::Max(Mass, 1.0), Frei);
			const double Hub = Lage.Fersenhub * (1.0 + Lage.Aufnahme * (Lage.Gewicht[Nr(EIguClip::Laufen)] * (FersenhubLaufen - 1.0) + Lage.Gewicht[Nr(EIguClip::Sprint)] * (FersenhubSprint - 1.0)));
			Fuss[Seite].Z = Lage.KnoechelRuhe + (Fuss[Seite].Z - Lage.KnoechelRuhe) * FMath::Lerp(1.0, Hub, (1.0 - ImStand) * Geht);
			// Im Schwung bleiben die Zehen beim Menschen rund 1,3 cm über dem Boden (Winter 1992). Darunter sieht es aus, als schleife er.
			Fuss[Seite].Z += FMath::Max(0.0, Lage.BallenRuhe + 1.4 - ZehenOrt.GetLocation().Z) * (1.0 - ImStand) * Geht * Lage.Aufnahme;

			// Am Boden wandert der Ballen unter dem Körper genau so schnell nach hinten, wie der Körper nach vorn kommt.
			if (Lage.StandVor > 0.f)
			{
				const double Stelle = Lage.StandAbstand[Seite];
				const double Vor = Lage.StandVor;
				const double Nach = Lage.StandNach;
				const double NichtGehen = 1.f - Lage.Gewicht[Nr(EIguClip::Gehen)];
				// Im Sprint setzt ein Fuß im Clip nie ganz auf. Im Stand gehört der Ballen auf den Boden.
				const double Unten = FMath::SmoothStep(-Vor * 1.25, -Vor * 0.6, Stelle) * (1.0 - FMath::SmoothStep(Nach * 0.95, Nach + 0.05, Stelle));
				const double Senken = (Lage.BallenRuhe - ZehenOrt.GetLocation().Z) * Unten * Geht * FMath::Max(NichtGehen, static_cast<double>(Lage.Aufnahme));
				Fuss[Seite].Z += Senken;

				const double Fenster = FMath::SmoothStep(-Vor * 1.7, -Vor, Stelle) * (1.0 - FMath::SmoothStep(Nach, Nach + FMath::Lerp(Lage.Aufnahme > 0.5f ? 0.07 : 0.16, 0.09, NichtGehen), Stelle));
				// Auch kurz davor und danach: Wer tief ist, muss schon im Tempo des Bodens sein, sonst wischt der Fuß beim Aufsetzen.
				// Es zählt die Höhe nach dem Senken. Beim Gehen schwingt der Fuß tief durch, da gilt das nicht.
				const double Hoehe = ZehenOrt.GetLocation().Z + Senken - Lage.BallenRuhe;
				const double Tief = (1.0 - FMath::SmoothStep(4.0, 9.0, Hoehe)) * FMath::SmoothStep(-Vor * 2.6, -Vor * 1.8, Stelle) * (1.0 - FMath::SmoothStep(Nach + 0.04, Nach + 0.10, Stelle)) * FMath::Lerp(1.0, NichtGehen, static_cast<double>(Lage.Aufnahme));
				const double Fest = FMath::Max(Fenster, Tief) * Geht;
				// Der Abstand vom Gelenk zum Ballen muss hier fest sein. Im Clip ändert er sich beim Abrollen, und der Ballen würde mitrutschen.
				const double Flach = ZumBallen.Size() * 0.87;
				const double Soll = Lage.BallenMitte[Seite] * Mass + Flach * (1.0 - Mass) - Lage.DoppelschrittCm * Lage.StandAbstand[Seite];
				Fuss[Seite].Y = FMath::Lerp(Fuss[Seite].Y, Soll - ZumBallen.Y, Fest);
				Fuss[Seite].X = FMath::Lerp(Fuss[Seite].X, Lage.BallenSeite[Seite] - ZumBallen.X, Fest);
				// Beim Abdruck streckt sich das Bein nach hinten und die Ferse steigt. Das Becken sackt dafür nicht ab.
				const double Last = Unten * FMath::Lerp(1.0, 1.0 - FMath::SmoothStep(0.04, 0.10, Stelle), NichtGehen);
				Traegt[Seite] = FMath::Lerp(1.0, Last, static_cast<double>(Geht));
				Strecken[Seite] = FussStrecken * (1.0 - Lage.Aufnahme) * NichtGehen * Geht * FMath::SmoothStep(Nach - 0.02, Nach + 0.05, Stelle) * (1.0 - FMath::SmoothStep(Nach + 0.10, Nach + 0.22, Stelle));
			}

			const FQuat Schraege = FQuat::Slerp(FQuat::Identity, Lage.FussNeigung[Seite], Haftung);
			// Der Ballen gehört auf den Boden, das Gelenk richtet sich danach. Quer zum Hang säße der Fuß sonst zu tief oder zu hoch.
			Ballen[Seite] = Fuss[Seite] + ZumBallen + FVector(0.0, 0.0, Lage.FussHoehe[Seite] * Haftung);
			Fuss[Seite] = Ballen[Seite] - Schraege.RotateVector(ZumBallen);
			// Beim Stehenbleiben mischen sich Laufschritt und Standpose. Je nach Moment lägen die Füße weit auseinander, darum hier ein Höchsttempo.
			if (Lage.bSetztNach && !Lage.bFuesseHalten)
			{
				const FVector Gebremst = LetzterFuss[Seite] + (Fuss[Seite] - LetzterFuss[Seite]).GetClampedToMaxSize(NachsetzTempo * Lage.Bildzeit);
				Ballen[Seite] += Gebremst - Fuss[Seite];
				Fuss[Seite] = Gebremst;
			}
			LetzterFuss[Seite] = Fuss[Seite];
			// „L“ liegt bei minus x. Auswärts dreht dort der Fuß im Uhrzeigersinn von oben.
			const FQuat Auswaerts(FVector::ZAxisVector, FMath::DegreesToRadians(Lage.FussGierDazu * (Fuss[Seite].X < 0.0 ? 1.0 : -1.0)));
			FussDrehung[Seite] = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Strecken[Seite])) * Schraege * Auswaerts * Gerade * FussOrt.GetRotation();
			ZehenDrehung[Seite] = Schraege * Auswaerts * Gerade * ZehenOrt.GetRotation();

			FFussziel Ziel = {Ballen[Seite], Fuss[Seite], FussDrehung[Seite], ZehenDrehung[Seite]};
			if (bAnhalten)
			{
				Ziel = Standplatz[Seite];
			}
			const bool bImStand = Geht > 0.5f ? Lage.StandAbstand[Seite] > -Lage.StandVor && Lage.StandAbstand[Seite] < Lage.StandNach : Lage.StandAbstand[Seite] < Lage.StandNach - 0.02;
			const double Gehoben = HalteFuss(Seite, bImStand, Laenge[Seite], Ziel);
			Ballen[Seite] = Ziel.Ballen;
			Fuss[Seite] = Ziel.Fuss;
			FussDrehung[Seite] = Ziel.Drehung;
			ZehenDrehung[Seite] = Ziel.Zehen;
			Weg[Seite] = Halt[Seite].Versatz.Size2D();
			Traegt[Seite] = bAnhalten ? (Halt[Seite].bFest ? 1.0 : 0.25) : Traegt[Seite] * (1.0 - Gehoben);
		}
	}

	// 2. Das Becken. Es ist die Wurzel und nimmt den ganzen Körper mit. Der Clip hüpft zu stark, darum bleibt es näher an der Ruhehöhe.
	// Danach neigt sich alles um die Füße.
	const FQuat Neigung = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Lage.Vorlehnen)) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-Lage.Kurvenlage));
	FTransform Mitte = Ausgabe.Pose[Becken];
	FVector BeckenOrt = Mitte.GetLocation();
	BeckenOrt.Z = BeckenRuhe + (BeckenOrt.Z - BeckenRuhe) * FMath::Lerp(1.f, Lage.Wippen, Haftung) + 2.0 * Lage.Gewicht[Nr(EIguClip::Sprint)] * Haftung;
	// Beim Gehen ist unser Schritt etwas länger als in der Aufnahme, darum sinkt das Becken beim Aufsetzen tiefer. Dafür steigt es über dem Standbein weniger hoch.
	const double GehTief = BeckenRuhe - 6.7;
	BeckenOrt.Z -= GehWippenWeg * Lage.Aufnahme * Lage.Gewicht[Nr(EIguClip::Gehen)] * Haftung * FMath::Max(0.0, BeckenOrt.Z - GehTief);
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
			const double Loesen = FMath::Max(FMath::GetMappedRangeValueClamped(FVector2D(0.5, 0.8), FVector2D(0.0, 1.0), static_cast<double>(Geht)), FMath::SmoothStep(3.0, 14.0, Weg[Seite]));
			double Ferse = 0.0;
			if (Loesen > 0.0 && Fuss[Seite].Y < Huefte.Y && FVector::Dist(Huefte, Fuss[Seite]) > Laenge[Seite])
			{
				double Zuwenig = 0.0;
				double Genug = FerseHoch;
				for (int32 Runde = 0; Runde < 8; ++Runde)
				{
					const double Probe = (Zuwenig + Genug) * 0.5;
					const FVector Ort = Ballen[Seite] + FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-Probe)).RotateVector(VomBallen);
					(FVector::Dist(Huefte, Ort) > Laenge[Seite] ? Zuwenig : Genug) = Probe;
				}
				Ferse = Genug * Loesen;
			}
			if (Lage.bFuesseHalten && (bAnhalten || AnhaltenRest > 0.0))
			{
				Ferse = FMath::FInterpConstantTo(LetzteFerse[Seite], Ferse, static_cast<double>(Lage.Bildzeit), FersenTempo);
			}
			LetzteFerse[Seite] = Ferse;
			if (Ferse > 0.01)
			{
				const FQuat Heben(FVector::XAxisVector, FMath::DegreesToRadians(-Ferse));
				Fuss[Seite] = Ballen[Seite] + Heben.RotateVector(VomBallen);
				FussDrehung[Seite] = Heben * FussDrehung[Seite];
			}
			// Senkt sich beim Stehenbleiben auch noch die Ferse, käme deren Weg zum Höchsttempo dazu. Darum gilt es hier noch einmal für den Knöchel.
			// Hält der Fuß seinen Platz, übernimmt das der Winkel der Ferse. Beides zusammen zöge den Ballen in den Boden.
			if (Lage.bSetztNach && !Lage.bFuesseHalten)
			{
				Fuss[Seite] = LetzterKnoechel[Seite] + (Fuss[Seite] - LetzterKnoechel[Seite]).GetClampedToMaxSize(NachsetzTempo * Lage.Bildzeit);
			}
			LetzterKnoechel[Seite] = Fuss[Seite];
			const FVector ZurHuefte = Huefte - Fuss[Seite];
			const double Flach = ZurHuefte.SizeSquared2D();
			const double Reicht = FMath::Square(Laenge[Seite]);
			Tiefer = FMath::Max(Tiefer, Traegt[Seite] * (Reicht > Flach ? ZurHuefte.Z - FMath::Sqrt(Reicht - Flach) : BeckenTiefer));
		}
	}
	// In der Ebene gilt das sofort, sonst rutscht der Fuß. Auf Stufen springt der nötige Wert von Tritt zu Tritt, da folgt das Becken weich.
	Tiefer = FMath::Clamp(Tiefer, 0.0, BeckenTiefer);
	const double Jetzt = FMath::Clamp((FMath::Abs(Lage.FussHoehe[0]) + FMath::Abs(Lage.FussHoehe[1]) + FMath::Abs(Lage.Ausgleich)) / 10.0, 0.0, 1.0);
	Uneben = FMath::Max(Jetzt, Uneben - 1.2 * Lage.Bildzeit);
	// Beim Anhalten wechselt das tragende Bein, auch da gibt das Becken weich nach.
	AnhaltenRest = bAnhalten ? 1.0 : FMath::Max(0.0, AnhaltenRest - 4.0 * Lage.Bildzeit);
	Abgesenkt = FMath::Lerp(Tiefer, FMath::FInterpTo(Abgesenkt, Tiefer, static_cast<double>(Lage.Bildzeit), FMath::Lerp(14.0, 6.0, Uneben)), FMath::Max(Uneben, AnhaltenRest));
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
		// Wohin das Knie beugt, sagt die Aufnahme: dorthin, wo es dort neben der Linie von der Hüfte zum Knöchel liegt.
		// Bis 20.12.2026 beugte es stur geradeaus. Kniescheibe und Hosennaht zeigten weiter, wohin die Aufnahme sie hatte, im Sprint bis 26 Grad daneben.
		const FVector ClipBein = (ClipFuss[Seite] - ClipHuefte[Seite]).GetSafeNormal();
		const FVector Neben = FVector::VectorPlaneProject(ClipKnie[Seite] - ClipHuefte[Seite], ClipBein);
		FVector Beugt = FMath::Lerp(FVector::YAxisVector, Neben.GetSafeNormal(), Lage.KnieAusClip * FMath::SmoothStep(1.5, 5.0, Neben.Size())).GetSafeNormal();
		// Zur Seite nur so weit, wie ein Knie eben beugt.
		const double Seitlich = FMath::Sin(FMath::DegreesToRadians(KnieSeitlich));
		Beugt.X = FMath::Clamp(Beugt.X, -Seitlich, Seitlich);
		const FVector Knierichtung = KnieOrt.GetLocation() + Beugt.GetSafeNormal() * 40.0;
		FVector Hin = FMath::Lerp(FussOrt.GetLocation(), Fuss[Seite], Haftung);
		// Nie ganz durchstrecken: Was dann noch fehlt, löst sich der Fuß eben vom Boden.
		const FVector Strecke = Hin - HuefteOrt.GetLocation();
		if (Strecke.Size() > Laenge[Seite])
		{
			Hin = HuefteOrt.GetLocation() + Strecke.GetSafeNormal() * Laenge[Seite];
		}
		AnimationCore::SolveTwoBoneIK(HuefteOrt, KnieOrt, FussOrt, Knierichtung, Hin, false, 1.0, 1.0);
		// Das Knie ist ein Scharnier. Seine Achse liegt im Oberschenkel und im Unterschenkel immer an derselben Stelle.
		// Wo, zeigt die Aufnahme, sobald das Knie deutlich beugt. Danach drehen sich beide Glieder so um sich selbst, dass die Achse quer zur Beugung liegt.
		const FVector ObenVorher = (ClipKnie[Seite] - ClipHuefte[Seite]).GetSafeNormal();
		const FVector UntenVorher = (ClipFuss[Seite] - ClipKnie[Seite]).GetSafeNormal();
		const FVector AchseVorher = ObenVorher ^ UntenVorher;
		if (AchseVorher.Size() > 0.28)
		{
			const FVector Gelernt[2] = {ClipOben[Seite].UnrotateVector(AchseVorher.GetSafeNormal()), ClipUnten[Seite].UnrotateVector(AchseVorher.GetSafeNormal())};
			for (int32 Glied = 0; Glied < 2; ++Glied)
			{
				// Langsam, über mehrere Schritte: Das Knie eines aufgenommenen Menschen ist kein reines Scharnier, die Achse wandert dort um einige Grad. Gebraucht wird ihre Mitte.
				KnieAchse[Seite][Glied] = bKnieBekannt[Seite] ? FMath::Lerp(KnieAchse[Seite][Glied], Gelernt[Glied], 1.0 - FMath::Exp(-2.0 * Lage.Bildzeit)).GetSafeNormal() : Gelernt[Glied];
			}
			bKnieBekannt[Seite] = true;
		}
		const FVector ObenJetzt = (KnieOrt.GetLocation() - HuefteOrt.GetLocation()).GetSafeNormal();
		const FVector UntenJetzt = (FussOrt.GetLocation() - KnieOrt.GetLocation()).GetSafeNormal();
		if (Lage.KnieAusClip > 0.f && bKnieBekannt[Seite])
		{
			// Bei fast gestrecktem Bein sagt die Beugung nichts. Dann gilt die Ebene, in der das Knie beugen würde.
			const FVector Gebeugt = ObenJetzt ^ UntenJetzt;
			const FVector Gestreckt = (Beugt.GetSafeNormal() ^ (FussOrt.GetLocation() - HuefteOrt.GetLocation()).GetSafeNormal()).GetSafeNormal();
			const FVector Achse = FMath::Lerp(Gestreckt, Gebeugt.GetSafeNormal(), FMath::SmoothStep(0.05, 0.2, Gebeugt.Size())).GetSafeNormal();
			const auto Richte = [&Achse](FTransform& Glied, const FVector& Laengs, const FVector& ImGlied)
			{
				const FVector Ist = FVector::VectorPlaneProject(Glied.GetRotation().RotateVector(ImGlied), Laengs).GetSafeNormal();
				const FVector Soll = FVector::VectorPlaneProject(Achse, Laengs).GetSafeNormal();
				if (!Ist.IsNearlyZero() && !Soll.IsNearlyZero())
				{
					Glied.SetRotation((FQuat::FindBetweenNormals(Ist, Soll) * Glied.GetRotation()).GetNormalized());
				}
			};
			Richte(HuefteOrt, ObenJetzt, KnieAchse[Seite][0]);
			Richte(KnieOrt, UntenJetzt, KnieAchse[Seite][1]);
		}
		// Im Schwung hängt der Fuß am Unterschenkel: Er beugt und streckt sich wie in der Aufnahme, verdreht sich aber nicht gegen das Schienbein.
		// Am Boden und beim Stehenbleiben liegt er, wie der Boden es will.
		// Beim Stehenbleiben wechselt das von einem Bild aufs nächste, darum weich.
		Loest[Seite] = FMath::FInterpConstantTo(Loest[Seite], Lage.bSetztNach ? 0.0 : 1.0, static_cast<double>(Lage.Bildzeit), 8.0);
		Haengt[Seite] = Lage.KnieAusClip * Schwingt[Seite] * Loest[Seite];
		const FTransform RuheUnten = RuheImNetz(Knochen, Teil(Seite, 1));
		const FTransform RuheFuss = RuheImNetz(Knochen, Teil(Seite, 2));
		const FQuat RuheGelenk = RuheUnten.GetRotation().Inverse() * RuheFuss.GetRotation();
		const FVector Schienbein = RuheUnten.GetRotation().UnrotateVector((RuheFuss.GetLocation() - RuheUnten.GetLocation()).GetSafeNormal());
		FQuat Schwenk;
		FQuat Verdreht;
		(ClipUnten[Seite].Inverse() * ClipFussDrehung[Seite] * RuheGelenk.Inverse()).ToSwingTwist(Schienbein, Schwenk, Verdreht);
		const FQuat AmSchienbein = KnieOrt.GetRotation() * Schwenk * RuheGelenk;
		FussOrt.SetRotation(FQuat::Slerp(FussOrt.GetRotation(), FQuat::Slerp(FussDrehung[Seite], AmSchienbein, Haengt[Seite]), Haftung));
		FTransform ZehenOrt = Ausgabe.Pose[Teil(Seite, 3)] * FussOrt;
		ZehenOrt.SetRotation(FQuat::Slerp(ZehenOrt.GetRotation(), ZehenDrehung[Seite], Haftung * (1.0 - Haengt[Seite])));
		Fertig.Add(FBoneTransform(Teil(Seite, 0), HuefteOrt));
		Fertig.Add(FBoneTransform(Teil(Seite, 1), KnieOrt));
		Fertig.Add(FBoneTransform(Teil(Seite, 2), FussOrt));
		Fertig.Add(FBoneTransform(Teil(Seite, 3), ZehenOrt));
		Halt[Seite].Ist = Lage.NetzOrt.TransformPosition(ZehenOrt.GetLocation());
		Halt[Seite].IstDrehung = FussOrt.GetRotation();
	}
	Fertig.Sort(FCompareBoneTransformIndex());
	Neu.SafeSetCSBoneTransforms(Fertig);
	FCSPose<FCompactPose>::ConvertComponentPosesToLocalPoses(MoveTemp(Neu), Ausgabe.Pose);
}
