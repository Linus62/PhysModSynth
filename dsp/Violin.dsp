declare name "Violine";
declare description "Gestrichene Saite: Bogen-Reibung in der Rueckkopplung (Wellenleiter nach Smith / STK)";
declare visual "bowed";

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
bowForce    = hslider("Bow Force [tooltip:Andruck des Bogens: wenig = fluechtig, viel = kratzig]", 0.45, 0, 1, 0.001) : si.smoo;
bowPosition = hslider("Bow Position [tooltip:Abstand vom Steg. Klein = sul ponticello (hell), gross = sul tasto (weich). MPE-Y verschiebt ihn.]", 0.12, 0.04, 0.4, 0.001) : si.smoo;
brightness  = hslider("Brightness [tooltip:Hoehenverlust an Steg und Fingern]", 0.6, 0, 1, 0.001) : si.smoo;
vibrato     = hslider("Vibrato [tooltip:Tiefe des Vibratos. Setzt verzoegert ein, Tempo schwankt leicht.]", 0.3, 0, 1, 0.001) : si.smoo;
bowNoise    = hslider("Bow Noise [tooltip:Rauschen der Bogenhaare, waechst mit dem Andruck]", 0.2, 0, 1, 0.001) : si.smoo;
attack      = hslider("Attack [unit:s][scale:log]", 0.08, 0.005, 1, 0.001);
release     = hslider("Release [unit:s][scale:log]", 0.15, 0.01, 3, 0.001);

// ---- Bogen ------------------------------------------------------------------
// Der Druck (MPE-Z) ist die Bogengeschwindigkeit: ohne Druck steht der Bogen still.
// Ohne MPE uebernimmt die Anschlagstaerke diese Rolle (siehe ResonatorVoice).
env      = en.asr(attack, 1.0, release, v.gate);
amount   = max(0.0, env * v.pressure - 0.002) / 0.998;
bowSpeed = 0.03 + 0.22 * pow(amount, 0.7);                 // Geschwindigkeit relativ zur Saite
bowing   = amount > 0.0005;

// Bogen-Kennlinie (Reibung): Haften bei kleiner Relativgeschwindigkeit, Gleiten bei grosser.
// Mehr Andruck = flachere Kennlinie = laengeres Haften. Mit Haarrauschen.
slope       = 5.0 - 4.0 * bowForce;
bowTable(x) = min(1.0, pow(abs(x * slope) + 0.75, -4.0));
hairNoise   = no.noise : fi.lowpass(1, 6000) : *(bowNoise * 0.04 * (0.4 + bowForce));

// ---- Tonhoehe: Vibrato mit verzoegertem Einsatz und leicht schwankendem Tempo -------
vibRate  = 5.5 + 0.6 * no.lfnoise(0.7);
vibDepth = vibrato * 0.006 * en.asr(0.6, 1.0, 0.3, v.gate) : si.smooth(ba.tau2pole(0.35));
pitch    = v.freq * (1.0 + vibDepth * os.osc(vibRate));

// ---- Saite ----------------------------------------------------------------------
// Der Bogen teilt die Saite in zwei Abschnitte (Steg-Seite, Griffbrett-Seite). Beide Enden
// reflektieren invertierend; am Steg zusaetzlich Hoehenverlust. Der Bogen speist die
// Geschwindigkeitsdifferenz in beide Richtungen ein.
// Schleife = beide Abschnitte + 2 Samples (je ein ~) + Laufzeit des Stegfilters.
position   = max(0.02, min(0.45, bowPosition + 0.15 * (v.timbre - 0.5)));
pole       = 0.15 + 0.6 * (1.0 - brightness);
bridgeLoss = fi.pole(pole) * (1.0 - pole) * 0.995;
loopDelay  = ma.SR / pitch - 2.0 - pole / (1.0 - pole);
bridgeSide = max(1.0, position * loopDelay);
neckSide   = max(1.0, (1.0 - position) * loopDelay);

// 2 Rueckkopplungen (Griffbrett, Steg) -> 2 neue Wellen + Ausgang (Kraft auf den Steg)
string(fromNeck, fromBridge) = toNeck, toBridge, bridgeRefl
with {
    bridgeRefl = 0.0 - bridgeLoss(fromBridge);
    neckRefl   = 0.0 - 0.995 * fromNeck;
    stringVel  = bridgeRefl + neckRefl;
    diff       = bowSpeed * bowing - stringVel + hairNoise * bowing;
    newVel     = diff * bowTable(diff) * bowing;
    toNeck     = (bridgeRefl + newVel) : de.fdelay4(4096, neckSide);
    toBridge   = (neckRefl + newVel) : de.fdelay4(4096, bridgeSide);
};

// ---- Korpus (vereinfacht) -------------------------------------------------------------
// Einige Resonanzen eines Geigenkorpus (Luft- und Holzmoden, Steg). Fuer einen echten
// Korpus: Body-Faltung im Effektteil ("Body" = Violine) dazuschalten.
body(x) = x * 0.5 + (x <: fi.resonbp(275, 8, 0.6), fi.resonbp(460, 10, 0.5), fi.resonbp(550, 12, 0.4),
                           fi.resonbp(1100, 6, 0.3), fi.resonbp(2700, 3, 0.5) :> _);

process = string ~ (_, _) : !, !, _ : fi.dcblocker : body : *(0.3);
