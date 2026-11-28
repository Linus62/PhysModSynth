declare name "String";
declare description "Plucked / bowed string (Karplus-Strong waveguide)";
declare visual "string";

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


// ---- Modell-Parameter (werden automatisch zu Plugin-Parametern) -------------
// Hinweis: Decay bewusst OHNE si.smoo - ein Glaetter startet bei 0 und wuerde
// die Saite waehrend des Anzupfens kurz komplett bedaempfen.
decay      = hslider("Decay [unit:s][scale:log][tooltip:Decay time T60]", 4, 0.1, 20, 0.01);
brightness = hslider("Brightness [tooltip:Treble damping in the string]", 0.7, 0, 1, 0.001) : si.smoo;
pluckPos   = hslider("Pluck Position [tooltip:Excitation position, 0.5 = middle of the string]", 0.2, 0.02, 0.5, 0.001) : si.smoo;
bow        = hslider("Bow [tooltip:Sustained excitation via pressure (MPE-Z / aftertouch)]", 0.0, 0, 1, 0.001) : si.smoo;
release    = hslider("Release [unit:s][scale:log]", 0.25, 0.02, 5, 0.001);

// ---- Anregung ---------------------------------------------------------------
period = ma.SR / v.freq;                                   // Samples pro Schwingung

// Zupfen: Rauschimpuls von einer Periodenlaenge; haerterer Anschlag = heller
pluck = no.noise * en.ar(0.0005, 1.0 / v.freq, v.gate) * v.gain
      : fi.lowpass(1, 400 + 9000 * v.gain * v.gain);

// Streichen: druckgesteuertes, gefiltertes Rauschen
bowing = no.noise * bow * v.pressure * v.pressure * 0.05
       : fi.lowpass(1, 1000 + 6000 * v.timbre);

// Kammfilter fuer die Anregungsposition
position(x) = x - de.fdelay(4096, pluckPos * period, x);

excitation = (pluck + bowing) : position;

// ---- Saite: Verzoegerungsleitung + Verlustfilter in der Rueckkopplung -------
// Schleife = 1 Sample (implizit durch ~) + 1 Sample (FIR) + Delay  =>  exakte Stimmung
t60      = ba.if(v.gate > 0, decay, min(decay, release));
loopGain = pow(0.001, 1.0 / (v.freq * t60));               // -60 dB nach t60
a        = 0.25 * (1.0 - brightness) * (0.4 + 0.6 * (1.0 - v.timbre));
lossFIR(x) = a * x + (1.0 - 2.0 * a) * x' + a * x'';       // linearphasig, 1 Sample Delay
stringLoop = de.fdelay4(4096, period - 2.0) : lossFIR : *(loopGain);

process = excitation : (+ ~ stringLoop) : fi.dcblocker : *(0.5);
