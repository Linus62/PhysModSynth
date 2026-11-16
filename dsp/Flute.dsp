declare name "Floete";
declare description "Querfloete: beidseitig offenes Rohr, angeblasen ueber einen Luftstrahl";
declare visual "flute";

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
embouchure  = hslider("Embouchure [tooltip:Laufzeit des Luftstrahls zur Kante. 0.5 = Grundton, kleiner = ueberblasen]", 0.5, 0.2, 0.6, 0.001) : si.smoo;
brightness  = hslider("Brightness [tooltip:Hoehenverlust im Rohr und bei der Abstrahlung]", 0.5, 0, 1, 0.001) : si.smoo;
breathNoise = hslider("Breath Noise [tooltip:Anblasgeraeusch (Turbulenz an der Kante)]", 0.3, 0, 1, 0.001) : si.smoo;
vibrato     = hslider("Vibrato [tooltip:Tiefe des Atem-Vibratos (5 Hz)]", 0.15, 0, 1, 0.001) : si.smoo;
attack      = hslider("Attack [unit:s][scale:log]", 0.05, 0.002, 1, 0.001);
release     = hslider("Release [unit:s][scale:log]", 0.1, 0.005, 2, 0.001);

// ---- Anblasdruck ------------------------------------------------------------
// Der Druck (MPE-Z) IST der Atem; timbre (MPE-Y) verschiebt die Lippenspannung.
env    = en.asr(attack, 1.0, release, v.gate);
amount = max(0.0, env * v.pressure * (0.75 + 0.25 * v.gain) - 0.002) / 0.998;
level  = pow(amount, 0.5);
breath = level * (0.32 + 0.1 * (v.timbre - 0.5))
       * (1.0 + vibrato * 0.25 * os.osc(5.0));

// Anblasgeraeusch: Turbulenz an der Kante. Ein Teil regt das Rohr an (und wird von dessen
// Resonanzen gefaerbt), der Rest ist direkt zu hoeren. Bewusst NICHT durch den traegen
// Strahl gefuehrt - dessen Tiefpass wuerde das Rauschen fast vollstaendig schlucken.
turbulence = no.noise : fi.highpass(1, 1500) : fi.lowpass(1, 8000) : *(breathNoise * level);

// ---- Luftstrahl (Jet) ---------------------------------------------------------
// Der Strahl braucht eine halbe Periode bis zur Kante und wird dort vom Rohrdruck
// ausgelenkt. Kennlinie x - x^3: saettigende Umschaltung "ins Rohr / am Rohr vorbei".
period    = ma.SR / v.freq;
// Der Strahl ist traege (Tiefpass bei 2 f): das haelt die Schwingung auf dem Grundton,
// statt in die Duodezime umzuschlagen. Seine Laufzeit (empirisch 0.062 Perioden) wird abgezogen, damit die Stimmung passt.
jetDelay  = max(1.0, (embouchure - 0.062) * period);
jetInertia = fi.lowpass(1, min(0.45 * ma.SR, 2.0 * v.freq));
jetTable(x) = max(-1.0, min(1.0, x - x * x * x));
jetCoupling = 0.85;                                         // Rueckwirkung Rohr -> Strahl
endReflection = 0.62;                                      // Reflexion am offenen Rohrende

// ---- Rohr ---------------------------------------------------------------------
// beidseitig offen: Grundton bei halber Wellenlaenge => Schleife = eine Periode.
// Abgezogen werden 1 Sample (implizit durch ~) und die Laufzeit des Tiefpasses.
borePole  = 0.75 - 0.6 * brightness;
boreLoss  = fi.pole(borePole) * (1.0 - borePole);
boreDelay = period - 1.0 - borePole / (1.0 - borePole);

flute(fb) = jet + 0.3 * turbulence + endReflection * fb : boreLoss : de.fdelay4(4096, max(1.0, boreDelay))
with {
    // Ohne Atem gibt es keinen Strahl: seine Staerke waechst mit dem Anblasdruck.
    // Sonst wuerde das Rohr auch ohne Atem von selbst weiterschwingen.
    jet = (breath - jetCoupling * fb) : de.fdelay4(2048, jetDelay) : jetInertia : jetTable : *(min(1.0, 3.0 * level)) : fi.dcblockerat(4.0);
};

// ---- Abstrahlung ---------------------------------------------------------------
// Im Rohr schwingt eine fast symmetrische Welle (ungerade Teiltoene). Die Unsymmetrie am
// Anblasloch (quadratischer Anteil) ergaenzt die geraden Teiltoene; Brightness oeffnet
// den Tiefpass der Abstrahlung.
radiation(x) = y - 1.5 * y * y
with {
    y = x : fi.lowpass(1, min(0.4 * ma.SR, v.freq * (3.0 + 12.0 * brightness)));
};

process = flute ~ _ : radiation : +(0.5 * turbulence) : fi.dcblocker : *(0.55);
