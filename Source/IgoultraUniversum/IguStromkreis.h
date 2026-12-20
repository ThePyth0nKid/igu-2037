// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"

/** Wo ein Drahtende stecken kann. Lose heißt: nirgends. */
enum class EIguKlemme : uint8
{
	Plus,
	Minus,
	LampeA,
	LampeB,
	Lose
};

constexpr int32 IguKlemmenZahl = 4;

struct FIguDraht
{
	EIguKlemme Ende[2] = {EIguKlemme::Lose, EIguKlemme::Lose};
};

/**
 * Batterie, Glühlämpchen und Drähte, gerechnet und nicht nur geschaltet. Kennt keine Grafik.
 * Batterie und Drähte haben keinen Widerstand. Ein Kurzschluss wird erkannt und nicht ausgerechnet.
 */
struct IGOULTRAUNIVERSUM_API FIguStromkreis
{
	/** Aufdruck auf Batterie und Lämpchen: 4,5 V und 0,9 W. */
	double Spannung = 4.5;
	double LampeWatt = 0.9;
	TArray<FIguDraht> Draehte;

	/** Wie warm der Glühfaden ist, 0 kalt bis 1 bei voller Spannung. */
	double Faden = 0.0;
	/** Strom durch das Lämpchen in Ampere. */
	double Strom = 0.0;
	bool bKurzschluss = false;

	/** Steckt ein Ende um. An einer Klemme haben zwei Enden Platz, beim dritten gibt es false, und nichts ändert sich. */
	bool Stecke(int32 Draht, int32 Ende, EIguKlemme Klemme);
	int32 Belegt(EIguKlemme Klemme) const;

	/** Rechnet Spannung und Strom neu und lässt den Faden so viele Sekunden warm oder kalt werden. */
	void Rechne(double Sekunden);

	/** Liegt das Lämpchen zwischen Plus und Minus? Gilt sofort, auch wenn der Faden noch kalt ist. */
	bool IstGeschlossen() const { return LampenSpannung > 0.0; }

	/** Fließt durch diesen Draht der Kurzschluss? */
	bool IstImKurzschluss(int32 Draht) const;

	/** Widerstand des warmen Fadens, aus dem Aufdruck: Spannung mal Spannung durch Leistung. */
	double WiderstandWarm() const { return Spannung * Spannung / LampeWatt; }

private:
	/** Welche Klemmen hängen zusammen, wenn man diesen Draht weglässt? Gleiche Zahl heißt: verbunden. */
	void Verbinde(int32 (&Gruppe)[IguKlemmenZahl], int32 Ohne = INDEX_NONE) const;
	double LampenSpannung = 0.0;
};
