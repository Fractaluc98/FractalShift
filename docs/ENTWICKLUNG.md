# FractalShift – Entwicklungsstand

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
