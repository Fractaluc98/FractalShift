# FractalShift – Entwicklungsstand

## v0.3.0 (15.12.2026)
Fehlerbehebung nach dem Cubase-Test (Clean/Tape teils ohne Effekt oder fast stumm, Kickroll „geht nicht“, Step erkennt Schnipsel schlecht). Vorher mit einem Testlauf aller Presets nachgewiesen, danach erneut geprüft.

**Tape/Clean: Kaskade kam aus dem Takt (Source/ShiftEngine.h)**
- Fehler: Nach einem Preset- oder Reglerwechsel während der Wiedergabe startete die Kaskade auf der nächsten Grid-Linie, auch zwischen zwei Schlägen. Kurze Kaskaden (z. B. Hitech Stutter, 8 × 1/32 = 1 Schlag) nahmen dann immer nur den leisen Ausklang auf und verschluckten die Kicks (gemessen: Kick-Pegel 0,08 × Eingang).
- Lösung: Nach einer Änderung oder einem Transport-Sprung wartet die nächste Kaskade auf den nächsten Schlag (bzw. ganzen Grid-Wert, wenn das Grid länger als ein Schlag ist). Jetzt 0,98 × Eingang. Vom Takt 1 aus gestartet klingt alles wie vorher.
- Endet eine Kaskade genau auf der Grid-Linie, kommt der Live-Eingang mit 0,5 ms statt 2 ms Überblendung zurück: die Kick direkt nach einem Roll behält ihren vollen Anschlag.

**ROLL: Presets rollten nur alle 8 bzw. 16 Takte**
- Kick-Roll-Presets jetzt im letzten Takt von je 4 Takten (Takt 4, 8, 12 …), „Hitech Roll 4 Bars“ in Takt 5–8 von je 8.
- Die Anzeige sagt jetzt, wann der nächste Roll kommt („Next roll: bar 8“), „ROLLING“ während des Rolls und bei Trigger Hold „Press HOLD“.

**HOLD**: Steht Trigger auf Hold und nichts wird gehalten, pulsiert der HOLD-Knopf mit „PRESS TO PLAY“ (Presets Fill Before Drop, Hold Octave Roll, Kick Roll Hold).

**STEP: neue Schnipsel-Erkennung (Source/OnsetDetector.h)**
- Vorher nur Lautstärke: Tonwechsel ohne Pegelabfall wurden nicht erkannt (1 Ton pro Takt: 1 statt 8), bei hoher Empfindlichkeit viele Fehlauslöser (150 statt 8).
- Jetzt Spektralfluss in Vierteltonbändern (FFT, ~43 ms Fenster) mit Vibrato-Unterdrückung, adaptiver Schwelle, Ausklang-Sperre und Suche nach dem echten Anschlag. Messung bei 60 %: Kick 32/32, 1/16-Plucks 128/128, Ton pro Takt (Saw/Sinus) 8/8, Vibrato und Rauschen 1 (keine Fehlauslöser). Akkordwechsel 4/8: dafür die neue Option unten.
- Neuer Parameter „Snippets“ (angehängt, alte Projekte unverändert): Auto oder fest Every 1/4, 1/2, Bar, 2 Bars, an der Song-Position ausgerichtet. Sensitivity wird bei fester Einstellung ausgegraut.
- 2 neue Presets am Ende der Liste: „Step Every Bar“, „Step Half Bar Minor“ (insgesamt 47).

**Tests:** alle bestanden (Linux lokal), neu: [14] Preset-Wechsel während der Wiedergabe (alte Version fällt durch, neue besteht), [15] Roll in Takt 4 und 8, [16] Tonwechsel ohne Pegelabfall 8/8, Vibrato/Rauschen kein Fehlauslöser, feste Schnipsel 0 1 2 3.


## v0.2.0 (15.12.2026)
Neu (Wünsche nach dem ersten Cubase-Test):

**STEP-Modus** (Mode = Step, Source/StepEngine.h)
- Erkennt jeden neuen Schnipsel (Onset-Erkennung, Regler Sensitivity) und pitcht ihn um einen Schritt weiter als den vorigen: Schnipsel 1 = Original, Schnipsel k = k × Pitch. Scale Lock und Range gelten auch hier.
- Zähler startet neu: nach der Loop Length (1–64 Takte, an der Song-Position ausgerichtet), nach „Reset After“ N Schnipseln, bei Transport-Start/Loop-Sprung, per RESET-Knopf oder MIDI-Note.
- Pitch-Shift mit Signalsmith Stretch (MIT-Lizenz, in ThirdParty/): hohe Qualität, Timing bleibt. Jeder Schnipsel bekommt einen frisch gestarteten Shifter genau ab dem Anschlag, dadurch saubere Attacks und kein Tonsprung im Ausklang des vorigen Schnipsels.
- Latenz 80 ms, wird dem Host gemeldet (Cubase/Ableton gleichen sie aus). Nur im Step-Modus, Tape/Clean/Roll bleiben latenzfrei.

**ROLL-Modus** (Mode = Roll) für Kickrolls
- Nimmt den ersten Schlag auf und wiederholt ihn immer schneller: Steps (klassisch 1/4 > 1/8 > 1/16 > 1/32) oder Smooth (fließend schneller).
- Roll Length 1/2–4 Takte, From/To, Roll Pitch ±24 Halbtöne über den Roll (Scale Lock rastet jeden Schlag ein), Build (Lautstärke wächst), Filter Drift (Sweep), Ping-Pong.
- Trigger Always: Roll am Ende jeder „Every“-Periode (Takte), endet exakt auf der Loop-Grenze. Hold: solange HOLD oder MIDI-Note gehalten. Chance: zufällig.

**Weitere**
- 36 neue Presets (insgesamt 54): Step, Roll, Rise, Fall, Rhythm, Scale.
- Eingang wird gegen NaN/Inf geschützt.
- Parameter nur angehängt (alte Projekte laden unverändert).

**Tests:** alle bestanden (Linux lokal), u. a. Step: Halbton pro Schnipsel exakt, Loop 1 Takt = 0 1 2 3 0 1 2 3, Reset nach N, 8/8 Kicks über Pad erkannt (bei 30/60/90 % Sensitivity), Mix 0 = latenzgenau trocken; Roll: Schlagpositionen exakt, ein Roll pro Loop, Takt davor unverändert, keine Klicks; alle 54 Presets ohne Klicks/NaN.


## v0.1.0 (14.12.2026)
Erste vollständige Version, alle besprochenen Funktionen (Kern + Extras).

**Engine (Source/ShiftEngine.h)**
- Zyklus startet immer auf einer Grid-Grenze; Chunk 0 = Live-Eingang (wird aufgenommen), Chunk k = Slice um k × Pitch verschoben.
- Tape: Resampling mit 4-Punkt-Lagrange. Gegen Aliasing wird der Slice beim Aufnehmen als Mip-Kette (Halbband-FIR, 9 Stufen) gespeichert; schnelle Chunks lesen die passende Stufe.
- Clean: zwei Hann-Grains, Grain-Größe schrumpft bei hoher Transposition, kein Sprung innerhalb eines Grains.
- Klickschutz: Kosinus-Fades pro Chunk (0,5 ms rein, Fade Out einstellbar), abgebrochene Zyklen laufen als 2-ms-Tail aus, Aufnahme immer in den anderen von zwei Slots.
- Lange Kaskaden laufen über Grid-Grenzen weiter; Änderungen an Grid/Pitch/Chunks/Mode/Scale/Range starten an der nächsten Grenze neu. Maximal 4 Takte pro Kaskade.
- Host-Sync über PPQ, Sprünge im Transport (Loop, Locate) werden erkannt; ohne laufenden Transport läuft eine interne Uhr mit Host-Tempo (sonst 120 BPM).
- Latenz 0, Mono und Stereo.

**Plugin**
- 17 Parameter mit festen IDs (nur anhängen, nie umbenennen). Hold wird nie in Presets oder im Projekt gespeichert.
- 18 Werks-Presets (Rise, Fall, Scale, Rhythm, Hold), User-Presets in Dokumente/Fractaluc/FractalShift/Presets (*.fspreset).
- Presets setzen jeden Parameter einzeln mit Host-Benachrichtigung (bekannter Fehler aus FractalGrain vermieden).
- Undo/Redo, A/B-Vergleich, INIT.

**Oberfläche**
- Treppen-Anzeige live, einheitliche Bedienung (Shift fein, Doppelklick/Cmd-Strg-Klick Standard, Rechtsklick-Menü, Mausrad überall), Wert nur beim Ziehen (Fade Out immer), Info-Leiste mit Erklärung, Pegelanzeige, frei skalierbar (70–200 %). Oberfläche auf Englisch.

**Tests (tests/Tests.cpp, alle bestanden lokal unter Linux)**
Transparenz bei 1 Chunk, sample-genaue Wiederholung, Tonhöhe ±12 in Tape und Clean, Aliasing (−64 dB), Scale Lock/Bounce, alle Werks-Presets ohne Klicks/NaN, Presets/State/User-Presets/A/B, Trigger-Modi inkl. MIDI, Stille, Loop-Sprung, Tempowechsel, Stopp, Mono, 44,1/96 kHz, UI-Snapshot.

**Noch nicht getestet:** in Ableton (Mac) und Cubase (Windows).
