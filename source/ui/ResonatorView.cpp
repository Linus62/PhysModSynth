#include "ResonatorView.h"

#include "Parameters.h"
#include "PluginProcessor.h"

namespace pms
{

namespace
{
    const float pi = juce::MathConstants<float>::pi;

    // Farben passend zu resources/magic.xml
    const juce::Colour background { 0xFF14171C };
    const juce::Colour accent     { 0xFFE0A030 };   // Ueberdruck, Anregung
    const juce::Colour cool       { 0xFF4C8DD6 };   // Unterdruck, Luft
    const juce::Colour outline    { 0xFFB8C0CC };
    const juce::Colour idle       { 0xFF5A6270 };
    const juce::Colour dim        { 0xFF3A404B };

    /** Verlangsamte Schwingfrequenz fuer die Anzeige: pro Oktave etwas schneller. */
    float visualRate (float frequency)
    {
        return juce::jlimit (1.0f, 7.0f, 1.2f + 0.9f * std::log2 (juce::jmax (20.0f, frequency) / 55.0f));
    }

    float sinc (float x)
    {
        return std::abs (x) < 1.0e-4f ? 1.0f : std::sin (x) / x;
    }
}

//==============================================================================
ResonatorView::ResonatorView (juce::AudioProcessorValueTreeState& s, std::span<const VoiceMonitor> m, LiveEngine& liveEngine)
    : state (s),
      monitors (m),
      live (liveEngine),
      modelParam (state.getRawParameterValue (ids::model)),
      numVoices (juce::jmin (m.size(), voices.size()))
{
    setOpaque (false);
    setInterceptsMouseClicks (false, false);
    lastTime = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (60);
}

void ResonatorView::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto dt = (float) juce::jlimit (0.0, 0.1, (now - lastTime) * 0.001);
    lastTime = now;

    const int numModels = (int) getResonatorTypes().size();
    modelIndex = juce::jlimit (0, numModels, juce::roundToInt (modelParam->load()));     // numModels = Live-Modell

    for (size_t i = 0; i < numVoices; ++i)
    {
        const auto& monitor = monitors[i];
        auto& voice = voices[i];

        const bool playing = monitor.model.load (std::memory_order_relaxed) == modelIndex;
        const auto level = playing ? monitor.level.load (std::memory_order_relaxed) : 0.0f;
        const auto target = std::sqrt (juce::jlimit (0.0f, 1.0f, level * 6.0f));

        voice.amp += (target - voice.amp) * (target > voice.amp ? 0.5f : 0.12f);
        voice.pressure += ((playing ? monitor.pressure.load (std::memory_order_relaxed) : 0.0f) - voice.pressure) * 0.3f;

        if (voice.amp < 0.002f)
            voice.amp = 0.0f;

        if (playing)
        {
            if (const auto f = monitor.frequency.load (std::memory_order_relaxed); f > 1.0f)
                voice.frequency = f;

            voice.channel = monitor.channel.load (std::memory_order_relaxed);
            voice.note = monitor.note.load (std::memory_order_relaxed);
            voice.timbre = monitor.timbre.load (std::memory_order_relaxed);

            if (const auto count = monitor.noteOns.load (std::memory_order_relaxed); count != voice.noteOns)
            {
                voice.noteOns = count;
                voice.age = 0.0f;
            }
        }

        voice.age += dt;
        voice.phase = std::fmod (voice.phase + dt * 2.0f * pi * visualRate (voice.frequency), 2.0f * pi * 64.0f);
    }

    breathPhase = std::fmod (breathPhase + dt * (0.5f + 5.0f * maxPressure()), 1000.0f);

    if (isShowing())
        repaint();
}

bool ResonatorView::isLiveModel() const
{
    return modelIndex >= (int) getResonatorTypes().size();
}

juce::String ResonatorView::visualKind() const
{
    if (! isLiveModel())
        return juce::String (getResonatorTypes()[(size_t) modelIndex].visual);

    if (const auto* program = live.getProgram())
        return juce::String (program->visual);

    return {};
}

float ResonatorView::param (const char* paramId, float fallback) const
{
    if (isLiveModel())
    {
        // Live-Modell: Regler anhand ihrer ID im uebersetzten Programm suchen
        if (const auto* program = live.getProgram())
            for (size_t i = 0; i < program->params.size(); ++i)
                if (program->params[i].id == paramId)
                    return live.getValue ((int) i);

        return fallback;
    }

    const auto& type = getResonatorTypes()[(size_t) modelIndex];

    if (auto* value = state.getRawParameterValue (juce::String (type.id) + "_" + paramId))
        return value->load();

    return fallback;
}

const ResonatorView::Voice* ResonatorView::loudestVoice() const
{
    const Voice* best = nullptr;

    for (size_t i = 0; i < numVoices; ++i)
        if (voices[i].amp > 0.0f && (best == nullptr || voices[i].amp > best->amp))
            best = &voices[i];

    return best;
}

float ResonatorView::maxPressure() const
{
    float result = 0.0f;

    for (size_t i = 0; i < numVoices; ++i)
        result = juce::jmax (result, voices[i].pressure);

    return result;
}

//==============================================================================
void ResonatorView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (2.0f);

    g.setColour (background);
    g.fillRoundedRectangle (area, 8.0f);

    const auto inner = area.reduced (16.0f, 10.0f);

    if (inner.getWidth() < 80.0f || inner.getHeight() < 30.0f)
        return;

    const auto kind = visualKind();

    if (kind == "string" || kind == "bowed")                          paintString (g, inner, kind == "bowed");
    else if (kind == "clarinet" || kind == "flute" || kind == "sax" || kind == "brass") paintWind (g, inner, kind);
    else if (kind == "modal")                                       paintModal (g, inner);
    else                                                            paintGeneric (g, inner);

    paintNoteInfo (g, area);
}

// Was vom Controller ankommt, fuer die lauteste Stimme: Taste, Verstimmung durch Pitch-Bend
// (Osmose: Taste seitlich bewegen), Druck (Z), Timbre (Y) und MIDI-Kanal. Im MPE-Betrieb
// liegen die Noten auf den Kanaelen 2-16; Kanal 1 bedeutet: der Controller sendet kein MPE.
void ResonatorView::paintNoteInfo (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto* voice = loudestVoice();

    if (voice == nullptr || voice->note <= 0)
        return;

    const auto keyFrequency = 440.0f * std::pow (2.0f, (float) (voice->note - 69) / 12.0f);
    const auto cents = juce::roundToInt (1200.0f * std::log2 (juce::jmax (1.0f, voice->frequency) / keyFrequency));

    const auto info = juce::MidiMessage::getMidiNoteName (voice->note, true, true, 3)
                    + (cents >= 0 ? "  +" : "  ") + juce::String (cents) + " ct"
                    + "   Z " + juce::String (voice->pressure, 2)
                    + "   Y " + juce::String (voice->timbre, 2)
                    + "   Ch " + juce::String (voice->channel);

    g.setColour (std::abs (cents) > 0 ? accent.withAlpha (0.9f) : outline.withAlpha (0.55f));
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain));
    g.drawText (info, area.reduced (10.0f, 4.0f).removeFromBottom (14.0f), juce::Justification::centredRight);
}

//==============================================================================
// Saiten: jede Stimme zupft / streicht eine Saite. Die Form entsteht aus den Teiltoenen
// einer an der Anregungsposition ausgelenkten Saite - der Knick laeuft sichtbar hin und her.
void ResonatorView::paintString (juce::Graphics& g, juce::Rectangle<float> r, bool bowed)
{
    // Gestrichen (Violine): 4 Saiten, Bogen immer sichtbar, Abstand vom Steg (rechts) = Bow Position
    const auto pluckPos   = juce::jlimit (0.02f, 0.5f, bowed ? param ("bow_position", 0.12f) : param ("pluck_position", 0.2f));
    const auto brightness = juce::jlimit (0.0f, 1.0f, param ("brightness", 0.7f));
    const auto bow        = bowed ? juce::jlimit (0.3f, 1.0f, param ("bow_force", 0.45f)) : juce::jlimit (0.0f, 1.0f, param ("bow", 0.0f));

    constexpr int numPartials = 8, numPoints = 96;
    const int numStrings = bowed ? 4 : 6;

    const auto left = r.getX() + 8.0f, right = r.getRight() - 8.0f;
    const auto length = right - left;
    const auto spacing = r.getHeight() / (float) numStrings;
    const auto excitationX = bowed ? right - pluckPos * length : left + pluckPos * length;

    // Teilton-Amplituden einer dreieckig ausgelenkten Saite; Brightness daempft die hohen
    float partial[numPartials];
    for (int k = 1; k <= numPartials; ++k)
        partial[k - 1] = 2.0f * std::sin ((float) k * pi * pluckPos) / ((float) (k * k) * pi * pi * pluckPos * (1.0f - pluckPos))
                       * std::pow (0.3f + 0.7f * brightness, (float) (k - 1));

    // Sattel und Steg
    g.setColour (dim);
    g.fillRoundedRectangle (r.getX(), r.getY(), 6.0f, r.getHeight(), 3.0f);
    g.fillRoundedRectangle (r.getRight() - 6.0f, r.getY(), 6.0f, r.getHeight(), 3.0f);

    // Anregungsposition
    g.setColour (accent.withAlpha (0.18f));
    g.drawVerticalLine (juce::roundToInt (excitationX), r.getY(), r.getBottom());

    for (int s = 0; s < numStrings; ++s)
    {
        // Stimmen reihum auf die Saiten verteilen; bei Mehrfachbelegung gewinnt die lauteste
        const Voice* voice = nullptr;
        for (size_t i = (size_t) s; i < numVoices; i += numStrings)
            if (voices[i].amp > 0.0f && (voice == nullptr || voices[i].amp > voice->amp))
                voice = &voices[i];

        const auto y0 = r.getY() + spacing * ((float) s + 0.5f);
        const auto amp = voice != nullptr ? voice->amp : 0.0f;

        auto makePath = [&] (float phase)
        {
            juce::Path path;

            for (int n = 0; n <= numPoints; ++n)
            {
                const auto x = (float) n / (float) numPoints;
                float y = 0.0f;

                for (int k = 1; k <= numPartials; ++k)
                    y += partial[k - 1] * std::sin ((float) k * pi * x) * std::cos ((float) k * phase);

                const juce::Point<float> p (left + x * length, y0 - y * amp * spacing * 0.9f);
                n == 0 ? path.startNewSubPath (p) : path.lineTo (p);
            }

            return path;
        };

        if (amp > 0.0f)
        {
            // Nachzieh-Spuren fuer den Eindruck der schnellen Schwingung
            g.setColour (accent.withAlpha (0.12f));
            g.strokePath (makePath (voice->phase - 0.5f), juce::PathStrokeType (1.2f));
            g.setColour (accent.withAlpha (0.25f));
            g.strokePath (makePath (voice->phase - 0.25f), juce::PathStrokeType (1.2f));

            g.setColour (idle.interpolatedWith (accent, juce::jmin (1.0f, amp * 1.5f)));
            g.strokePath (makePath (voice->phase), juce::PathStrokeType (1.8f));
        }
        else
        {
            g.setColour (idle);
            g.drawLine (left, y0, right, y0, 1.4f);
        }
    }

    if (bow > 0.02f)
    {
        // Bogen: streicht quer ueber die Saiten, schneller bei mehr Druck
        const auto travel = std::sin (breathPhase * 1.6f) * 0.5f * spacing;
        const juce::Line<float> bowLine (excitationX - 10.0f, r.getY() - 4.0f + travel, excitationX + 10.0f, r.getBottom() + 4.0f + travel);

        g.setColour (outline.withAlpha (0.25f + 0.6f * bow));
        g.drawLine (bowLine, 3.0f);
        g.setColour (accent.withAlpha (0.2f + 0.5f * bow));
        g.drawLine (bowLine.getStartX() + 3.0f, bowLine.getStartY(), bowLine.getEndX() + 3.0f, bowLine.getEndY(), 1.0f);
    }
    else
    {
        // Plektrum
        juce::Path pick;
        pick.addTriangle (excitationX - 5.0f, r.getY() - 6.0f, excitationX + 5.0f, r.getY() - 6.0f, excitationX, r.getY() + 3.0f);
        g.setColour (accent.withAlpha (0.8f));
        g.fillPath (pick);
    }
}

//==============================================================================
/** Verlauf eines Rohrs: Mittellinie, Normale und Radius an numPoints + 1 Stellen. */
struct ResonatorView::Bore
{
    static constexpr int numPoints = 80;

    juce::Point<float> centre[numPoints + 1], normal[numPoints + 1];
    float radius[numPoints + 1] {};

    juce::Point<float> upper (int i) const   { return centre[i] - normal[i] * radius[i]; }
    juce::Point<float> lower (int i) const   { return centre[i] + normal[i] * radius[i]; }

    juce::Point<float> upperAt (float s, float extra = 0.0f) const
    {
        const auto i = juce::jlimit (0, numPoints, juce::roundToInt (s * (float) numPoints));
        return centre[i] - normal[i] * (radius[i] + extra);
    }
};

// Blasinstrumente: gezeichnet wird die stehende Druckwelle im Rohr (orange = Ueberdruck,
// blau = Unterdruck). Die Tonloecher zeigen die klingende Rohrlaenge: je hoeher der Ton,
// desto mehr Loecher sind offen und desto kuerzer ist die Welle.
void ResonatorView::paintWind (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& kind)
{
    const bool isFlute = kind == "flute", isSax = kind == "sax", isBrass = kind == "brass";
    constexpr int n = Bore::numPoints;

    Bore bore;
    const auto h = r.getHeight();

    // ---- Form des Rohrs -------------------------------------------------------
    if (isSax)
    {
        // Konus mit hochgebogenem Schallbecher
        const auto bendRadius = h * 0.22f;
        const auto baseY = r.getBottom() - h * 0.2f;
        const auto x0 = r.getX() + 34.0f;
        const auto x1 = r.getRight() - bendRadius - h * 0.3f;
        const auto bendAngle = 0.72f * pi;
        const auto straight = x1 - x0, arc = bendRadius * bendAngle, bell = h * 0.2f;
        const auto total = straight + arc + bell;
        const auto rMin = h * 0.035f, rMax = h * 0.12f;

        for (int i = 0; i <= n; ++i)
        {
            const auto s = (float) i / (float) n;
            const auto d = s * total;

            if (d <= straight)
            {
                bore.centre[i] = { x0 + d, baseY };
                bore.normal[i] = { 0.0f, 1.0f };
            }
            else
            {
                const auto theta = juce::jmin (bendAngle, (d - straight) / bendRadius);
                const auto beyond = juce::jmax (0.0f, d - straight - arc);
                const juce::Point<float> tangent (std::cos (theta), -std::sin (theta));

                bore.centre[i] = juce::Point<float> (x1 + bendRadius * std::sin (theta), baseY - bendRadius + bendRadius * std::cos (theta)) + tangent * beyond;
                bore.normal[i] = { std::sin (theta), std::cos (theta) };
            }

            const auto flare = juce::jmax (0.0f, (s - 0.9f) / 0.1f);
            bore.radius[i] = (rMin + (rMax - rMin) * s) * (1.0f + 0.45f * flare * flare);
        }
    }
    else
    {
        const auto x0 = r.getX() + (isFlute ? 14.0f : 34.0f);
        const auto x1 = r.getRight() - 12.0f;
        const auto y = r.getCentreY() + (isFlute ? 6.0f : 0.0f);
        const auto radius = juce::jmin (h * 0.15f, 15.0f);

        for (int i = 0; i <= n; ++i)
        {
            const auto s = (float) i / (float) n;
            bore.centre[i] = { x0 + s * (x1 - x0), y };
            bore.normal[i] = { 0.0f, 1.0f };

            if (isFlute)
            {
                bore.radius[i] = radius;
            }
            else if (isBrass)
            {
                // Trompete: Mundstueck-Kessel links, enges Rohr, weit ausladender Schallbecher
                const auto cup = juce::jmax (0.0f, 1.0f - s / 0.05f);
                const auto flare = juce::jmax (0.0f, (s - 0.7f) / 0.3f);
                bore.radius[i] = radius * (0.55f + 0.5f * cup * cup) * (1.0f + 3.2f * std::pow (flare, 2.5f));
            }
            else
            {
                // Klarinette: Schnabel links, Schallbecher rechts
                const auto beak = juce::jmin (1.0f, s / 0.07f);
                const auto flare = juce::jmax (0.0f, (s - 0.88f) / 0.12f);
                bore.radius[i] = radius * (0.45f + 0.55f * beak) * (1.0f + 1.3f * flare * flare);
            }
        }
    }

    // ---- Klingende Laenge und Druckverteilung -----------------------------------
    const auto lowestNote = isFlute ? 196.0f : (isSax ? 82.0f : (isBrass ? 165.0f : 98.0f));
    const auto mouth = isFlute ? 0.1f : 0.0f;                   // Lage des Anblaslochs

    auto soundingLength = [&] (float frequency)
    {
        const auto octaves = juce::jlimit (0.0f, 1.0f, std::log2 (juce::jmax (1.0f, frequency) / lowestNote) / 3.0f);
        return 1.0f - 0.72f * octaves;
    };

    auto pressureAt = [&] (float s)
    {
        float sum = 0.0f;

        for (size_t i = 0; i < numVoices; ++i)
        {
            const auto& voice = voices[i];

            if (voice.amp <= 0.0f)
                continue;

            const auto u = (s - mouth) / (soundingLength (voice.frequency) - mouth);

            if (u < 0.0f || u > 1.0f)
                continue;

            float p;

            if (isFlute)        // beidseitig offen: Druckknoten an beiden Enden, alle Teiltoene
                p = std::sin (pi * u) * std::cos (voice.phase) + 0.3f * std::sin (2.0f * pi * u) * std::cos (2.0f * voice.phase);
            else if (isBrass)   // Lippen geschlossen, der Becher ergaenzt die geraden Naturtoene
                p = std::cos (0.5f * pi * u) * std::cos (voice.phase) + 0.4f * std::cos (pi * u) * std::cos (2.0f * voice.phase);
            else if (isSax)     // Konus: Kugelwelle, Druckbauch an der Spitze, alle Teiltoene
                p = sinc (pi * u) * std::cos (voice.phase) + 0.45f * sinc (2.0f * pi * u) * std::cos (2.0f * voice.phase);
            else                // einseitig geschlossen: Druckbauch am Blatt, nur ungerade Teiltoene
                p = std::cos (0.5f * pi * u) * std::cos (voice.phase) + 0.3f * std::cos (1.5f * pi * u) * std::cos (3.0f * voice.phase);

            sum += p * voice.amp;
        }

        return juce::jlimit (-1.0f, 1.0f, sum);
    };

    for (int i = 0; i < n; ++i)
    {
        const auto p = pressureAt (((float) i + 0.5f) / (float) n);

        if (std::abs (p) < 0.01f)
            continue;

        juce::Path slice;
        slice.addQuadrilateral (bore.upper (i).x, bore.upper (i).y, bore.upper (i + 1).x, bore.upper (i + 1).y,
                                bore.lower (i + 1).x, bore.lower (i + 1).y, bore.lower (i).x, bore.lower (i).y);
        g.setColour ((p > 0.0f ? accent : cool).withAlpha (juce::jmin (0.9f, std::abs (p))));
        g.fillPath (slice);
    }

    // ---- Wandung ----------------------------------------------------------------
    juce::Path walls;
    walls.startNewSubPath (bore.upper (0));
    for (int i = 1; i <= n; ++i)
        walls.lineTo (bore.upper (i));

    walls.startNewSubPath (bore.lower (0));
    for (int i = 1; i <= n; ++i)
        walls.lineTo (bore.lower (i));

    if (isFlute)        // Kopfstueck ist mit einem Korken verschlossen
    {
        walls.startNewSubPath (bore.upper (0));
        walls.lineTo (bore.lower (0));
    }

    g.setColour (outline);
    g.strokePath (walls, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // ---- Tonloecher ---------------------------------------------------------------
    const auto* lead = loudestVoice();
    const auto openFrom = lead != nullptr ? soundingLength (lead->frequency) : 2.0f;
    constexpr int numHoles = 10;

    if (isBrass)
    {
        // Ventile statt Tonloecher; Griffe fuer 0..6 Halbtoene unter einem Naturton (vereinfacht)
        static constexpr int fingering[7] = { 0b000, 0b010, 0b100, 0b110, 0b011, 0b101, 0b111 };
        const int pressed = lead != nullptr ? fingering[(lead->note % 12) % 7] : 0;

        for (int j = 0; j < 3; ++j)
        {
            const auto base = bore.upperAt (0.36f + 0.07f * (float) j, 1.0f);
            const bool down = ((pressed >> (2 - j)) & 1) != 0;
            const auto top = base.y - (down ? 8.0f : 16.0f);

            g.setColour (down ? accent : idle);
            g.fillRoundedRectangle (base.x - 4.0f, top, 8.0f, base.y - top + 2.0f, 2.0f);
            g.fillRoundedRectangle (base.x - 6.0f, top - 3.0f, 12.0f, 4.0f, 2.0f);
        }
    }

    for (int j = 0; j < numHoles && ! isBrass; ++j)
    {
        const auto s = 0.3f + 0.7f * ((float) j + 0.5f) / (float) numHoles * (isSax ? 0.72f : 0.9f);
        const auto centre = bore.upperAt (s, 5.0f);
        const auto hole = juce::Rectangle<float> (7.0f, 7.0f).withCentre (centre);

        if (s >= openFrom - 0.01f)
        {
            g.setColour (accent);
            g.drawEllipse (hole, 1.6f);
        }
        else
        {
            g.setColour (idle);
            g.fillEllipse (hole);
        }
    }

    // ---- Anregung -------------------------------------------------------------------
    const auto pressure = maxPressure();
    const auto leadAmp = lead != nullptr ? lead->amp : 0.0f;
    const auto leadPhase = lead != nullptr ? lead->phase : 0.0f;

    if (isFlute)
    {
        // Anblasloch und Luftstrahl, der an der Kante hin- und herkippt
        const auto holeCentre = bore.upperAt (mouth, 2.0f);
        g.setColour (outline);
        g.drawEllipse (juce::Rectangle<float> (16.0f, 7.0f).withCentre (holeCentre), 1.8f);

        const auto jetLength = 22.0f + 50.0f * juce::jlimit (0.0f, 1.0f, param ("embouchure", 0.5f));
        const juce::Point<float> lips (holeCentre.x - jetLength * 0.75f, holeCentre.y - jetLength * 0.5f);
        const juce::Point<float> edge (holeCentre.x + 7.0f, holeCentre.y + 5.0f * leadAmp * std::cos (leadPhase));

        juce::Path jet;
        jet.startNewSubPath (lips);
        jet.quadraticTo (lips.x + jetLength * 0.5f, lips.y + jetLength * 0.2f, edge.x, edge.y);
        g.setColour (cool.withAlpha (0.25f + 0.75f * pressure));
        g.strokePath (jet, juce::PathStrokeType (1.5f + 3.0f * pressure, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Luft, die den Strahl entlang stroemt
        for (int k = 0; k < 3; ++k)
        {
            const auto t = std::fmod (breathPhase * 0.6f + (float) k / 3.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (pressure * (1.0f - t) * 0.8f));
            g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (jet.getPointAlongPath (t * jet.getLength())));
        }
    }
    else
    {
        // Rohrblatt: schwingt unter dem Schnabel und oeffnet / schliesst den Spalt
        const auto stiffness = juce::jlimit (0.0f, 1.0f, param ("reed_stiffness", 0.5f));
        const int heelIndex = n / 10;
        const auto tip = bore.lower (0) + bore.normal[0] * (3.0f + 4.0f * leadAmp * (0.5f + 0.5f * std::cos (leadPhase)));
        const auto heel = bore.lower (heelIndex) + bore.normal[heelIndex] * 2.5f;

        if (isBrass)
        {
            // Lippen vor dem Mundstueck: zwei Polster, die sich im Takt oeffnen und schliessen
            const auto tension = juce::jlimit (0.0f, 1.0f, param ("lip_tension", 0.5f));
            const auto gap = 1.0f + 3.0f * leadAmp * (0.5f + 0.5f * std::cos (leadPhase));
            const auto lipX = bore.centre[0].x - 7.0f;
            const auto lipY = bore.centre[0].y;
            const auto lipH = 7.0f + 3.0f * (1.0f - tension);

            g.setColour (accent.interpolatedWith (outline, 0.3f));
            g.fillEllipse (lipX - 5.0f, lipY - gap - lipH, 10.0f, lipH);
            g.fillEllipse (lipX - 5.0f, lipY + gap, 10.0f, lipH);
        }
        else
        {
            g.setColour (accent);
            g.drawLine ({ heel, tip }, 1.5f + 2.5f * stiffness);
        }

        // Atem
        const auto mouthPoint = (bore.centre[0] + tip) * 0.5f;
        for (int k = 0; k < 3; ++k)
        {
            const auto t = std::fmod (breathPhase * 0.6f + (float) k / 3.0f, 1.0f);
            const auto x = mouthPoint.x - 26.0f + 22.0f * t;
            const auto y = mouthPoint.y + ((float) k - 1.0f) * 5.0f * (1.0f - t);

            g.setColour (cool.withAlpha (pressure * std::sin (pi * t)));
            g.drawLine (x - 5.0f - 6.0f * pressure, y, x, y, 1.6f);
        }
    }
}

//==============================================================================
// Modal: ein frei schwingender Stab, dessen Biegung sich aus den Eigenmoden zusammensetzt.
// Darunter die Lage der acht Teiltoene (Inharmonicity verschiebt sie) mit ihrem Ausklingen.
void ResonatorView::paintModal (juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto decay    = juce::jmax (0.05f, param ("decay", 3.0f));
    const auto inharm   = juce::jlimit (0.0f, 1.0f, param ("inharmonicity", 1.0f));
    const auto hfDamp   = juce::jlimit (0.0f, 1.0f, param ("hf_damping", 0.5f));
    const auto hardness = juce::jlimit (0.0f, 1.0f, param ("hardness", 0.6f));

    constexpr int numModes = 8, numPoints = 72;
    constexpr float barRatio[numModes] = { 1.0f, 2.756f, 5.404f, 8.933f, 13.344f, 18.638f, 24.812f, 31.866f };

    float ratio[numModes], energy[numModes] {};
    for (int i = 0; i < numModes; ++i)
        ratio[i] = (float) (i + 1) + (barRatio[i] - (float) (i + 1)) * inharm;

    auto spectrum = r.removeFromBottom (juce::jmin (22.0f, r.getHeight() * 0.22f));
    r.removeFromBottom (4.0f);

    const auto left = r.getX() + 40.0f, right = r.getRight() - 40.0f;
    const auto length = right - left;
    const auto barY = r.getCentreY() + 10.0f;
    const auto thickness = juce::jmin (14.0f, r.getHeight() * 0.2f);
    const auto maxDeflection = r.getHeight() * 0.22f;
    const auto strikeX = 0.38f;

    // ---- Biegelinie: Summe der Eigenformen aller klingenden Stimmen ---------------
    float deflection[numPoints + 1] {};
    float total = 0.0f;
    const Voice* latest = nullptr;

    for (size_t v = 0; v < numVoices; ++v)
    {
        const auto& voice = voices[v];

        if (latest == nullptr || voice.age < latest->age)
            latest = &voice;

        if (voice.amp <= 0.0f)
            continue;

        total = juce::jmax (total, voice.amp);

        for (int i = 0; i < numModes; ++i)
        {
            // hohe Moden klingen schneller aus (wie im Modell: t60 = decay / (1 + 3 i hfDamp))
            const auto fade = std::exp (-voice.age * 6.9f * (float) i * 3.0f * hfDamp / decay);
            const auto a = voice.amp * fade * (0.4f + 0.6f * hardness + 0.6f * (1.0f - hardness) / (float) (i + 1)) / (float) (i + 1);
            energy[i] = juce::jmax (energy[i], a);

            if (i >= 5 || a < 0.003f)
                continue;

            // Eigenformen des freien Stabs, angenaehert: Baeuche an den Enden, i + 2 Knoten
            const auto swing = a * std::cos (voice.phase * std::sqrt (ratio[i])) * std::cos ((float) (i + 2) * pi * strikeX);

            for (int k = 0; k <= numPoints; ++k)
                deflection[k] += swing * std::cos ((float) (i + 2) * pi * (float) k / (float) numPoints);
        }
    }

    // ---- Auflager in den Knoten der Grundschwingung --------------------------------
    g.setColour (dim);
    for (float nodeX : { 0.25f, 0.75f })
    {
        const auto x = left + nodeX * length;
        juce::Path support;
        support.addTriangle (x, barY + thickness * 0.5f + 1.0f, x - 7.0f, r.getBottom(), x + 7.0f, r.getBottom());
        g.fillPath (support);
    }

    // ---- Stab ------------------------------------------------------------------------
    juce::Path bar;
    for (int k = 0; k <= numPoints; ++k)
    {
        const juce::Point<float> p (left + length * (float) k / (float) numPoints,
                                    barY - thickness * 0.5f - juce::jlimit (-1.0f, 1.0f, deflection[k]) * maxDeflection);
        k == 0 ? bar.startNewSubPath (p) : bar.lineTo (p);
    }

    for (int k = numPoints; k >= 0; --k)
        bar.lineTo (left + length * (float) k / (float) numPoints,
                    barY + thickness * 0.5f - juce::jlimit (-1.0f, 1.0f, deflection[k]) * maxDeflection);

    bar.closeSubPath();

    g.setColour (dim.interpolatedWith (accent, 0.55f * juce::jmin (1.0f, total)));
    g.fillPath (bar);
    g.setColour (outline.interpolatedWith (accent, juce::jmin (1.0f, total)));
    g.strokePath (bar, juce::PathStrokeType (1.5f));

    // ---- Schlaegel: harter Kopf klein und hell, weicher Kopf gross -------------------
    const auto age = latest != nullptr ? latest->age : 100.0f;
    const auto lift = (1.0f - std::exp (-age * 9.0f)) * r.getHeight() * 0.16f;
    const auto headRadius = 9.0f - 4.0f * hardness;
    const auto strikeIndex = juce::roundToInt (strikeX * (float) numPoints);
    const juce::Point<float> head (left + strikeX * length,
                                   barY - thickness * 0.5f - juce::jlimit (-1.0f, 1.0f, deflection[strikeIndex]) * maxDeflection - headRadius - 1.0f - lift);

    g.setColour (idle);
    g.drawLine (head.x, head.y, head.x + 40.0f, head.y - 9.0f, 2.5f);
    g.setColour (outline.interpolatedWith (accent, hardness));
    g.fillEllipse (juce::Rectangle<float> (headRadius * 2.0f, headRadius * 2.0f).withCentre (head));

    // ---- Teiltoene -------------------------------------------------------------------
    g.setColour (dim);
    g.fillRect (spectrum.getX(), spectrum.getBottom() - 1.0f, spectrum.getWidth(), 1.0f);

    for (int i = 0; i < numModes; ++i)
    {
        const auto x = spectrum.getX() + 6.0f + (spectrum.getWidth() - 12.0f) * std::log2 (ratio[i]) / 5.0f;
        const auto height = 3.0f + (spectrum.getHeight() - 4.0f) * juce::jmin (1.0f, energy[i] * (float) (i + 1) * 0.8f);

        g.setColour (energy[i] > 0.003f ? accent : idle);
        g.fillRoundedRectangle (x - 1.5f, spectrum.getBottom() - 1.0f - height, 3.0f, height, 1.5f);
    }
}

//==============================================================================
// Modelle ohne eigene Darstellung: schlichte Welle im Takt der klingenden Stimmen
void ResonatorView::paintGeneric (juce::Graphics& g, juce::Rectangle<float> r)
{
    juce::Path wave;

    for (int n = 0; n <= 96; ++n)
    {
        const auto x = (float) n / 96.0f;
        float y = 0.0f;

        for (size_t i = 0; i < numVoices; ++i)
            y += voices[i].amp * std::sin (2.0f * pi * x * visualRate (voices[i].frequency) - voices[i].phase);

        const juce::Point<float> p (r.getX() + x * r.getWidth(), r.getCentreY() - juce::jlimit (-1.0f, 1.0f, y * 0.5f) * r.getHeight() * 0.45f);
        n == 0 ? wave.startNewSubPath (p) : wave.lineTo (p);
    }

    g.setColour (loudestVoice() != nullptr ? accent : idle);
    g.strokePath (wave, juce::PathStrokeType (1.8f));
}

//==============================================================================
ResonatorViewItem::ResonatorViewItem (foleys::MagicGUIBuilder& builder, const juce::ValueTree& node) : foleys::GuiItem (builder, node)
{
    if (auto* processor = dynamic_cast<PhysModSynthProcessor*> (builder.getMagicState().getProcessor()))
    {
        view = std::make_unique<ResonatorView> (processor->getParameters(), processor->getVoiceMonitors(), processor->getLive());
        addAndMakeVisible (view.get());
    }
}

} // namespace pms
