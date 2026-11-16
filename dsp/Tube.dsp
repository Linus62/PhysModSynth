declare name "Klarinette";
declare description "Klarinette: zylindrisches Rohr mit Rohrblatt (nur ungerade Teiltoene)";
declare visual "clarinet";

import("stdfaust.lib");
v = library("voice.lib");

// ---- Modell-Parameter -------------------------------------------------------
reedStiffness = hslider("Reed Stiffness [tooltip:Steilheit der Blatt-Kennlinie]", 0.5, 0, 1, 0.001) : si.smoo;
bellDamping   = hslider("Bell Damping [tooltip:Hoehenverlust an der Stuerze]", 0.3, 0, 1, 0.001) : si.smoo;
breathNoise   = hslider("Breath Noise", 0.15, 0, 1, 0.001) : si.smoo;
attack        = hslider("Attack [unit:s][scale:log]", 0.03, 0.002, 1, 0.001);
release       = hslider("Release [unit:s][scale:log]", 0.08, 0.005, 2, 0.001);

// ---- Rohrblatt: nichtlineare Kennlinie ---------------------------------------
// Blattoeffnung als Funktion der Druckdifferenz; bei 1 ist das Blatt voll offen.
reedOffset   = 0.7;
reedSlope    = 0.0 - (0.25 + 0.3 * reedStiffness + 0.1 * (v.timbre - 0.5));
reedTable(x) = max(-1.0, min(1.0, reedOffset + reedSlope * x));
maxBreath    = (1.0 - reedOffset) / abs(reedSlope);        // darueber "schlaegt" das Blatt zu

// ---- Anblasdruck ------------------------------------------------------------
// Der Druck (MPE-Z) IST der Atem. Die Huellkurve sorgt nur fuer weiches Ein-/Ausschwingen.
// Ein echtes Rohrblatt schwingt erst ab ca. 60 % des Maximaldrucks an - die Kennlinie
// pow(x, 0.3) legt diesen Schwellwert auf leichten Tastendruck.
env    = en.asr(attack, 1.0, release, v.gate);
// Kleine Totzone: pow(x, 0.3) wuerde sonst winzige Druckreste stark anheben.
amount = max(0.0, env * v.pressure * (0.75 + 0.25 * v.gain) - 0.002) / 0.998;
breath = maxBreath * 0.95 * pow(amount, 0.3)
       * (1.0 + breathNoise * 0.2 * (no.noise : fi.lowpass(1, 3000)));

// ---- Rohr ---------------------------------------------------------------------
// Reflexion am offenen Ende: Vorzeichenwechsel + Tiefpass
bellPole   = 0.1 + 0.6 * bellDamping;
reflection = fi.pole(bellPole) * (1.0 - bellPole) : *(-0.95);

// geschlossen-offenes Rohr: Grundton bei Viertelwellenlaenge => Schleife = SR / (2 f).
// Abgezogen werden 1 Sample (implizit durch ~) und die Laufzeit des Tiefpasses.
boreDelay = ma.SR / (2.0 * v.freq) - 1.0 - bellPole / (1.0 - bellPole);

tube(fb) = (breath + pd * reedTable(pd)) : de.fdelay4(4096, max(1.0, boreDelay))
with {
    pd = reflection(fb) - breath;                          // Druckdifferenz am Blatt
};

process = tube ~ _ : fi.dcblocker : *(0.6);
