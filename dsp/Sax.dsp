declare name "Saxophon";
declare description "Saxophon: konisches Rohr mit Rohrblatt (alle Teiltoene, kraeftiger Klang)";
declare visual "sax";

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


// ---- Modell-Parameter -------------------------------------------------------
reedStiffness = hslider("Reed Stiffness [tooltip:Steilheit der Blatt-Kennlinie]", 0.5, 0, 1, 0.001) : si.smoo;
mouthpiece    = hslider("Mouthpiece [tooltip:Lage des Blatts auf dem Konus - praegt die Formanten]", 0.2, 0.05, 0.5, 0.001) : si.smoo;
bellDamping   = hslider("Bell Damping [tooltip:Hoehenverlust am Schallbecher]", 0.3, 0, 1, 0.001) : si.smoo;
growl         = hslider("Growl [tooltip:Rauschen und Rauheit im Atem]", 0.15, 0, 1, 0.001) : si.smoo;
attack        = hslider("Attack [unit:s][scale:log]", 0.03, 0.002, 1, 0.001);
release       = hslider("Release [unit:s][scale:log]", 0.08, 0.005, 2, 0.001);

// ---- Rohrblatt ----------------------------------------------------------------
reedOffset   = 0.7;
reedSlope    = 0.2 + 0.2 * reedStiffness + 0.1 * (v.timbre - 0.5);
reedTable(x) = max(-1.0, min(1.0, reedOffset + reedSlope * x));

// ---- Anblasdruck ------------------------------------------------------------
env    = en.asr(attack, 1.0, release, v.gate);
amount = max(0.0, env * v.pressure * (0.75 + 0.25 * v.gain) - 0.002) / 0.998;
breath = 0.85 * pow(amount, 0.3)
       * (1.0 + growl * 0.4 * (no.noise : fi.lowpass(1, 2500)))
       * (1.0 + growl * 0.15 * os.osc(70.0));

// ---- Konisches Rohr -----------------------------------------------------------
// Ein Konus verhaelt sich wie eine an einem Zwischenpunkt angeregte Saite: das Blatt
// teilt die Schleife (eine Periode) in zwei Abschnitte. Beide Enden reflektieren
// invertierend, dadurch entstehen - anders als bei der Klarinette - alle Teiltoene.
bellPole   = 0.1 + 0.6 * bellDamping;
bellFilter = fi.pole(bellPole) * (1.0 - bellPole);
loopDelay  = ma.SR / v.freq - 1.0 - bellPole / (1.0 - bellPole);
longDelay  = max(1.0, (1.0 - mouthpiece) * loopDelay);
shortDelay = max(1.0, mouthpiece * loopDelay);

// 1 Eingang (Rueckkopplung), 2 Ausgaenge: (Rohr, Schalldruck am Blatt)
sax(fb) = de.fdelay4(4096, longDelay, breath - pd * reedTable(pd) - bell), out
with {
    bell = -0.95 * bellFilter(fb);                         // Reflexion am Schallbecher
    out  = bell - de.fdelay4(4096, shortDelay, bell);
    pd   = breath - out;                                   // Druckdifferenz am Blatt
};

process = sax ~ _ : !, _ : fi.dcblocker : *(0.5);
