#!/bin/bash
# Abnahme des Spiels, nacheinander. Hält beim ersten Rot an. Berichte: Saved/Abnahme/
#   bash werkzeug/abnahme.sh alles   Tests bei 240, 60 und 30 Bildern je Sekunde, dann der Rest
#   bash werkzeug/abnahme.sh rest    nur Sabotagen, Paket, Start, Messung, Clip. Geht nur, wenn die Tests zu diesem Quellstand schon grün waren
# start und probe öffnen ein Fenster. Nicht fahren, während OBS offen ist oder jemand aufnimmt.
cd "$(dirname "$0")/.." || exit 1
export PYTHONIOENCODING=utf-8
A=Saved/Abnahme; mkdir -p "$A"
stand() { python -c "import sys; sys.path.insert(0,'werkzeug'); import igu; print(igu.quellstand())"; }
halt() { echo "ABNAHME HÄLT: $1"; exit 1; }
kurz() { grep -E "Expected|^ROT|^GRÜN|  ROT|UNGÜLTIG|SABOTAGEN|ABBRUCH|BAU ROT|PAKET|Tabelle" "$1" | grep -v "wie verlangt" | cut -c1-230; }

case "$1" in
  alles)
    rm -f "$A/tests_gruen.txt"
    for f in 240 60 30; do
      python werkzeug/igu.py test --fps $f > "$A/test_$f.txt"; E=$?
      echo "== TEST $f Bilder je Sekunde: Exit $E"; kurz "$A/test_$f.txt"
      [ $E = 0 ] || halt "Tests bei $f Bildern"
    done
    stand > "$A/tests_gruen.txt" ;;
  rest)
    [ "$(cat "$A/tests_gruen.txt" 2>/dev/null)" = "$(stand)" ] || halt "Zu diesem Quellstand gibt es keine grünen Tests. Erst: abnahme.sh alles" ;;
  *) sed -n 2,5p "$0"; exit 2 ;;
esac
python werkzeug/igu.py test --sabotage alle > "$A/sabotagen.txt"; E=$?
echo "== SABOTAGEN: Exit $E"; grep -E "UNGÜLTIG|SABOTAGEN|ABBRUCH" "$A/sabotagen.txt"
[ $E = 0 ] || halt "Sabotagen"
tasklist //FI "IMAGENAME eq obs64.exe" 2>/dev/null | grep -qi obs64 && halt "OBS ist offen. Paket und Messung erst danach: abnahme.sh rest"
python werkzeug/igu.py paket > "$A/paket.txt"; E=$?
echo "== PAKET: Exit $E"; kurz "$A/paket.txt"
[ $E = 0 ] || halt "Paket"
for s in start probe clip; do
  python werkzeug/igu.py $s > "$A/$s.txt"; echo "== $s: Exit $?"; cat "$A/$s.txt"
done
echo "ABNAHME FERTIG"
