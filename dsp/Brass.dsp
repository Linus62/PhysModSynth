declare name "Trompete";
declare description "Blechblaeser (vereinfacht): Rohr mit allen Naturtoenen, harte Lippen-Kennlinie, heller Schallbecher";
declare visual "brass";

import("stdfaust.lib");
// Stimmen-Schnittstelle: wird pro Stimme vom C++-Code gesetzt, keine Plugin-Parameter.
// Direkt hier definiert, damit die Datei unveraendert auch in der Faust-IDE laeuft.
// Gleichwertig (Inhalt identisch, siehe voice.lib):
// v = library("voice.lib");
v = environment {
    freq     = hslider("freq", 220, 20, 12000, 0.01);           // Tonhoehe in Hz, inkl. Pitch-Bend
    gain     = hslider("gain", 0.8, 0, 1, 0.001);               // Anschlagstaerke 0..1
    gate     = button("gate");                                  // 1 solange die Taste gehalten wird
    pressure = hslider("pressure", 0, 0, 1, 0.001) : si.smoo;   // Druck 0..1 (MPE-Z / Aftertouch)
    timbre   = hslider("timbre", 0.5, 0, 1, 0.001) : si.smoo;   // 0..1 (MPE-Y / CC74), Ruhelage 0.5
};

// Hinweis: Ein "echtes" Lippenmodell (Lippen als Resonanzfilter, nach STK Brass) liess sich
// nicht stabil stimmen. Dieses Modell nutzt deshalb die Rohrstruktur des Saxophons (ein
// Rohr, das alle Naturtoene hat - wie ein Blechblasinstrument mit Mundstueck und Becher)
// und erzeugt den Blech-Charakter ueber eine harte Lippen-Kennlinie und den Becher.

// ---- Modell-Parameter -------------------------------------------------------
lipTension  = hslider("Lip Tension [tooltip:Lippenspannung: mehr = haerter und heller. MPE-Y verschiebt sie.]", 0.5, 0, 1, 0.001) : si.smoo;
brightness  = hslider("Brightness [tooltip:Abstrahlung des Schallbechers: mehr = schmetternd]", 0.5, 0, 1, 0.001) : si.smoo;
mute        = hslider("Mute [tooltip:Daempfer im Schallbecher]", 0.0, 0, 1, 0.001) : si.smoo;
breathNoise = hslider("Breath Noise", 0.1, 0, 1, 0.001) : si.smoo;
vibrato     = hslider("Vibrato [tooltip:Tiefe des Atem-Vibratos (setzt verzoegert ein)]", 0.15, 0, 1, 0.001) : si.smoo;
attack      = hslider("Attack [unit:s][scale:log]", 0.025, 0.002, 1, 0.001);
release     = hslider("Release [unit:s][scale:log]", 0.08, 0.005, 2, 0.001);

// ---- Lippen ------------------------------------------------------------------
// Steile Kennlinie = Lippen schliessen hart -> viele Obertoene (Blech).
tension     = max(0.0, min(1.0, lipTension + 0.4 * (v.timbre - 0.5)));
lipOffset   = 0.7;
lipSlope    = 0.35 + 0.35 * tension;
lipTable(x) = max(-1.0, min(1.0, lipOffset + lipSlope * x));

// ---- Atem ---------------------------------------------------------------------
// Der Druck (MPE-Z) IST der Atem. Ohne MPE uebernimmt die Anschlagstaerke.
env      = en.asr(attack, 1.0, release, v.gate);
amount   = max(0.0, env * v.pressure * (0.75 + 0.25 * v.gain) - 0.002) / 0.998;
vibDepth = vibrato * en.asr(0.5, 1.0, 0.2, v.gate);
// Ueber (1 - offset) / slope wuerden die Lippen ganz schliessen -> knapp darunter bleiben
maxBreath = (1.0 - lipOffset) / lipSlope;
breath   = 0.9 * maxBreath * pow(amount, 0.3)
         * (1.0 + vibDepth * 0.06 * os.osc(5.2))
         * (1.0 + breathNoise * 0.25 * (no.noise : fi.lowpass(1, 3000)));

// ---- Rohr ---------------------------------------------------------------------
// Wie beim Saxophon: die Lippen teilen die Schleife (eine Periode) in einen kurzen
// (Mundstueck) und einen langen Abschnitt; beide Enden reflektieren invertierend.
bellPole   = 0.05 + 0.5 * (1.0 - brightness);
bellFilter = fi.pole(bellPole) * (1.0 - bellPole);
loopDelay  = ma.SR / v.freq - 1.0 - bellPole / (1.0 - bellPole);
// Das Mundstueck praegt ein festes Klangmaximum (Formant) um 1.2 kHz, unabhaengig vom Ton:
// Anregung an der Stelle m ergibt Teiltoene mit sin(pi k m) - Maximum bei f = SR / (2 * kurzer Abschnitt).
formant    = 1200.0;
mouthpiece = min(0.45, v.freq / (2.0 * formant));
longDelay  = max(1.0, (1.0 - mouthpiece) * loopDelay);
shortDelay = max(1.0, mouthpiece * loopDelay);

// 1 Eingang (Rueckkopplung), 2 Ausgaenge: (Rohr, Schall am Becher)
brass(fb) = de.fdelay4(4096, longDelay, breath - pd * lipTable(pd) - bell), bell
with {
    bell = -0.96 * bellFilter(fb);
    out  = bell - de.fdelay4(4096, shortDelay, bell);
    pd   = breath - out;
};

// ---- Schallbecher ---------------------------------------------------------------------
// Der Becher strahlt die Hoehen bevorzugt ab; der Daempfer nimmt sie weg.
radiate(x) = (x + brightness * 1.5 * (x - x')) : fi.lowpass(1, 14000 - 12500 * mute) : *(1.0 - 0.4 * mute);

process = brass ~ _ : !, _ : radiate : fi.dcblocker : *(0.8);
