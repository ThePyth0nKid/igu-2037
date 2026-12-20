// Ultra 2037. Eigener Code, Apache-2.0, siehe LICENSE.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "IguAnzeige.generated.h"

/** Schreibt Untertitel und „Benutzen“ ins Bild. Auf der Teststrecke ist sie leer. */
UCLASS()
class IGOULTRAUNIVERSUM_API AIguAnzeige : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	/** Mittig um diesen Punkt, mit dunklem Grund. Lange Sätze bekommen eine zweite Zeile. */
	void Schreibe(const FString& Text, double X, double Y, double Groesse);
};
