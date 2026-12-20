// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#include "IguStromkreis.h"

namespace
{
	/** Ein kalter Glühfaden leitet rund zehnmal so gut wie ein heißer. */
	constexpr double KaltAnteil = 0.1;
	/** So schnell wird ein kleiner Faden warm, in s. Nach einer Sekunde ist er es ganz. */
	constexpr double FadenTraegheit = 0.12;

	constexpr int32 Nr(EIguKlemme Klemme) { return static_cast<int32>(Klemme); }
}

int32 FIguStromkreis::Belegt(EIguKlemme Klemme) const
{
	int32 Zahl = 0;
	for (const FIguDraht& Draht : Draehte)
	{
		Zahl += (Draht.Ende[0] == Klemme) + (Draht.Ende[1] == Klemme);
	}
	return Zahl;
}

bool FIguStromkreis::Stecke(int32 Draht, int32 Ende, EIguKlemme Klemme)
{
	if (!Draehte.IsValidIndex(Draht) || Ende < 0 || Ende > 1)
	{
		return false;
	}
	EIguKlemme& Jetzt = Draehte[Draht].Ende[Ende];
	if (Jetzt != Klemme && Klemme != EIguKlemme::Lose && Belegt(Klemme) >= 2)
	{
		return false;
	}
	Jetzt = Klemme;
	return true;
}

void FIguStromkreis::Verbinde(int32 (&Gruppe)[IguKlemmenZahl], int32 Ohne) const
{
	for (int32 I = 0; I < IguKlemmenZahl; ++I)
	{
		Gruppe[I] = I;
	}
	for (int32 D = 0; D < Draehte.Num(); ++D)
	{
		const FIguDraht& Draht = Draehte[D];
		if (D == Ohne || Draht.Ende[0] == EIguKlemme::Lose || Draht.Ende[1] == EIguKlemme::Lose)
		{
			continue;
		}
		const int32 Alt = Gruppe[Nr(Draht.Ende[0])];
		const int32 Neu = Gruppe[Nr(Draht.Ende[1])];
		for (int32& Eine : Gruppe)
		{
			Eine = Eine == Alt ? Neu : Eine;
		}
	}
}

bool FIguStromkreis::IstImKurzschluss(int32 Draht) const
{
	if (!bKurzschluss)
	{
		return false;
	}
	int32 Gruppe[IguKlemmenZahl];
	Verbinde(Gruppe, Draht);
	return Gruppe[Nr(EIguKlemme::Plus)] != Gruppe[Nr(EIguKlemme::Minus)];
}

void FIguStromkreis::Rechne(double Sekunden)
{
	int32 Gruppe[IguKlemmenZahl];
	Verbinde(Gruppe);
	const int32 Plus = Gruppe[Nr(EIguKlemme::Plus)];
	const int32 Minus = Gruppe[Nr(EIguKlemme::Minus)];
	const int32 A = Gruppe[Nr(EIguKlemme::LampeA)];
	const int32 B = Gruppe[Nr(EIguKlemme::LampeB)];
	bKurzschluss = Plus == Minus;

	// Minus liegt auf null Volt. Eine Lampenklemme, die an keinem Pol hängt, nimmt die Spannung der anderen an, denn durch den Faden fließt dann nichts.
	LampenSpannung = !bKurzschluss && ((A == Plus && B == Minus) || (A == Minus && B == Plus)) ? Spannung : 0.0;

	const double Ziel = LampenSpannung / Spannung;
	Faden = Ziel + (Faden - Ziel) * FMath::Exp(-FMath::Max(Sekunden, 0.0) / FadenTraegheit);
	Strom = LampenSpannung / (WiderstandWarm() * (KaltAnteil + (1.0 - KaltAnteil) * Faden));
}
