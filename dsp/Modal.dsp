declare name "Modal";
declare description "Modaler Resonator: Stab / Glocke / Platte aus 8 Eigenmoden";
declare visual "modal";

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
decay    = hslider("Decay [unit:s][scale:log]", 3, 0.05, 20, 0.01);
inharm   = hslider("Inharmonicity [tooltip:0 = harmonisch (Saite), 1 = freier Stab]", 1.0, 0, 1, 0.001) : si.smoo;
hfDamp   = hslider("HF Damping [tooltip:Hohe Moden klingen schneller aus]", 0.5, 0, 1, 0.001) : si.smoo;
hardness = hslider("Hardness [tooltip:Haerte des Schlaegels]", 0.6, 0, 1, 0.001) : si.smoo;
rub      = hslider("Rub [tooltip:Daueranregung ueber Druck (MPE-Z / Aftertouch)]", 0.0, 0, 1, 0.001) : si.smoo;

// ---- Anregung ---------------------------------------------------------------
strike = no.noise * en.ar(0.0003, 0.004 + 0.02 * (1.0 - hardness), v.gate) * v.gain
       : fi.lowpass(2, 300 + 12000 * hardness * (0.3 + 0.7 * v.gain));
rubbing = no.noise * rub * v.pressure * v.pressure * 0.02;
excitation = strike + rubbing;

// ---- Eigenmoden -------------------------------------------------------------
nModes = 8;
barRatio(i)  = ba.take(i + 1, (1.0, 2.756, 5.404, 8.933, 13.344, 18.638, 24.812, 31.866));
modeRatio(i) = (i + 1) + (barRatio(i) - (i + 1)) * inharm;

mode(i) = pm.modeFilter(f, t60, g)
with {
    fRaw = v.freq * modeRatio(i) * (1.0 + 0.02 * i * (v.timbre - 0.5));
    f    = min(fRaw, 0.45 * ma.SR);
    live = fRaw < 0.45 * ma.SR;                            // Moden ueber Nyquist stumm
    held = ba.if(v.gate > 0, 1.0, 0.25);                   // losgelassen: schneller aus
    t60  = max(0.02, decay * held / (1.0 + i * 3.0 * hfDamp));
    g    = live / (i + 1);
};

process = excitation <: par(i, nModes, mode(i)) :> fi.dcblocker : *(0.03);
