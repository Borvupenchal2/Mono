#include "PluginEditor.h"

using namespace monofix;
using namespace monofix::ui;

namespace
{
// Layout (base coordinates, 980 x 620)
const juce::Rectangle<int> rCorrelator { 16, 60, 664, 336 };
const juce::Rectangle<int> rMeters     { 688, 60, 276, 336 };
const juce::Rectangle<int> rMonoSec    { 16, 404, 280, 200 };
const juce::Rectangle<int> rWidthSec   { 304, 404, 200, 200 };
const juce::Rectangle<int> rAlignSec   { 512, 404, 244, 200 };
const juce::Rectangle<int> rMonSec     { 764, 404, 200, 200 };
}

//==============================================================================
MonoFixAudioProcessorEditor::MonoFixAudioProcessorEditor (MonoFixAudioProcessor& p)
    : AudioProcessorEditor (p), proc (p), correlator (p.apvts)
{
    setLookAndFeel (&lnf);
    proc.editorOpened();
    frameBuffer.resize (64);

    content.onPaint = [this] (juce::Graphics& g) { paintContent (g); };
    addAndMakeVisible (content);

    auto& apvts = proc.apvts;

    //--- header -----------------------------------------------------------------
    for (int i = 0; i < (int) getPresets().size(); ++i)
    {
        if (i == (int) getPresets().size() - 1)
            presetBox.addSeparator();
        presetBox.addItem (utf8 (getPresets()[(size_t) i].name), i + 1);
    }
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.setTooltip (utf8 ("Presets : ils règlent le Mono Bass et la largeur. Ils ne touchent pas "
                              "à l'alignement L/R (spécifique à ta source), sauf « Neutre »."));
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id > 0)
        {
            proc.applyPreset (id - 1);
            showPresetName();
        }
    };
    showPresetName();
    content.addAndMakeVisible (presetBox);

    setupToggle (bypassButton, Col::bypass,
                 utf8 ("Bypass propre : fondu de 10 ms, puis la sortie est strictement identique à l'entrée."));
    bypassAtt = std::make_unique<ButtonAtt> (apvts, ParamID::bypass, bypassButton);

    //--- displays ------------------------------------------------------------------
    content.addAndMakeVisible (correlator);
    content.addAndMakeVisible (meters);

    //--- Mono Bass ---------------------------------------------------------------------
    setupToggle (mbOnButton, Col::mono,
                 utf8 ("Active le Mono Bass : passe-haut sur le canal SIDE uniquement. "
                     "Le Mid n'est jamais filtré, donc sous la coupure L = R."));
    mbOnAtt = std::make_unique<ButtonAtt> (apvts, ParamID::mbOn, mbOnButton);

    setupKnob (freqKnob, Col::mono,
               utf8 ("Fréquence du Mono Bass (20-300 Hz). Tout le Side en dessous devient mono.\n"
                   "Liée à la ligne cyan du corrélateur. Double-clic = 120 Hz, tu peux aussi taper la valeur."),
               freqDefault, false);
    freqAtt = std::make_unique<SliderAtt> (apvts, ParamID::mbFreq, freqKnob);

    slopeChoice = std::make_unique<SegmentedChoice> (*apvts.getParameter (ParamID::mbSlope),
                                                     juce::StringArray { "12 dB", "24 dB", "48 dB" }, Col::mono, 1);
    for (int i = 0; i < 3; ++i)
        slopeChoice->setButtonTooltip (i, utf8 ("Pente du passe-haut sur le Side (dB/octave). "
                                              "48 dB = coupure nette, 12 dB = transition douce."));
    content.addAndMakeVisible (*slopeChoice);

    //--- Width ---------------------------------------------------------------------------
    setupKnob (widthKnob, Col::width,
               utf8 ("Largeur du Side restant (au-dessus de la coupure). 100 % = intact, 0 % = mono.\n"
                   "Ne dépasse jamais 100 % : ce plugin n'élargit pas. Double-clic = 100 %."),
               100.0, false);
    widthAtt = std::make_unique<SliderAtt> (apvts, ParamID::width, widthKnob);

    setupToggle (collapseButton, Col::width,
                 utf8 ("Mono total : Side à −∞ sur tout le spectre.\n"
                     "Regarde d'abord le corrélateur : si une bande est négative, aligne avant (sinon ça s'annule)."));
    collapseAtt = std::make_unique<ButtonAtt> (apvts, ParamID::collapse, collapseButton);

    //--- Alignment -------------------------------------------------------------------------
    polLButton.setButtonText (utf8 ("Ø L"));
    polRButton.setButtonText (utf8 ("Ø R"));
    setupToggle (polLButton, Col::align, utf8 ("Inverse la polarité du canal GAUCHE (pleine bande).\n"
                                             "Pour un simulateur d'ampli qui sort un canal inversé : corrélation proche de −1 partout."));
    setupToggle (polRButton, Col::align, utf8 ("Inverse la polarité du canal DROIT (pleine bande)."));
    polLAtt = std::make_unique<ButtonAtt> (apvts, ParamID::polL, polLButton);
    polRAtt = std::make_unique<ButtonAtt> (apvts, ParamID::polR, polRButton);

    setupKnob (alignKnob, Col::align,
               utf8 ("Retarde L ou R de 0 à 100 échantillons (pas de 0.1) pour réaligner les deux canaux "
                   "AVANT la mise en mono des basses. Latence du plugin : toujours 0.\n"
                   "Gauche du centre = L retardé, droite = R retardé. Double-clic = 0."),
               0.0, true);
    alignAtt = std::make_unique<SliderAtt> (apvts, ParamID::align, alignKnob);

    autoButton.setColour (juce::TextButton::buttonOnColourId, Col::align);
    autoButton.setTooltip (utf8 ("Mesure la dernière seconde de basses (20-250 Hz) en entrée et règle "
                               "délai + polarité pour maximiser la corrélation.\nJoue le son pendant ~1 s avant de cliquer."));
    autoButton.onClick = [this]
    {
        const auto r = proc.runAutoAlign();
        correlator.showMessage (r.message, r.applied ? Col::good : Col::warn);
    };
    content.addAndMakeVisible (autoButton);

    //--- Monitoring ---------------------------------------------------------------------------
    monitorChoice = std::make_unique<SegmentedChoice> (*apvts.getParameter (ParamID::monitor),
                                                       juce::StringArray { "OFF", "MID", "SIDE", "SIDE LOW" }, Col::monitor, 2);
    monitorChoice->setButtonTooltip (0, utf8 ("Écoute normale."));
    monitorChoice->setButtonTooltip (1, utf8 ("Solo Mid : (L+R)/2."));
    monitorChoice->setButtonTooltip (2, utf8 ("Solo Side : (L−R)/2, joué en mono sur les deux enceintes."));
    monitorChoice->setButtonTooltip (3, utf8 ("Solo du Side SOUS la fréquence du Mono Bass : exactement ce qui « bave ».\n"
                                            "En AVANT tu l'entends, en APRÈS il doit (quasi) disparaître."));
    content.addAndMakeVisible (*monitorChoice);

    pointChoice = std::make_unique<SegmentedChoice> (*apvts.getParameter (ParamID::monPoint),
                                                     juce::StringArray { "AVANT", utf8 ("APRÈS") }, Col::monitor, 2);
    pointChoice->setButtonTooltip (0, utf8 ("Écoute le signal d'ENTRÉE (diagnostic)."));
    pointChoice->setButtonTooltip (1, utf8 ("Écoute la SORTIE corrigée (vérification)."));
    content.addAndMakeVisible (*pointChoice);

    //--- window ---------------------------------------------------------------------------------
    setResizable (true, true);
    setResizeLimits (baseWidth * 7 / 10, baseHeight * 7 / 10, baseWidth * 2, baseHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) baseWidth / (double) baseHeight);

    const int savedWidth = juce::jlimit (baseWidth * 7 / 10, baseWidth * 2,
                                         (int) apvts.state.getProperty ("uiWidth", baseWidth));
    setSize (savedWidth, juce::roundToInt (savedWidth * (double) baseHeight / (double) baseWidth));

    // components were built before being parented: push the custom look to all of them
    sendLookAndFeelChange();

    refreshDisplays();
    startTimerHz (30);
}

MonoFixAudioProcessorEditor::~MonoFixAudioProcessorEditor()
{
    stopTimer();
    proc.editorClosed();
    setLookAndFeel (nullptr);
}

//==============================================================================
void MonoFixAudioProcessorEditor::setupKnob (juce::Slider& s, juce::Colour accent, const juce::String& tip,
                                             double doubleClickValue, bool bipolar)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 130, 26);
    s.setColour (juce::Slider::rotarySliderFillColourId, accent);
    s.setDoubleClickReturnValue (true, doubleClickValue);
    s.setMouseDragSensitivity (300);
    s.setTooltip (tip);
    s.getProperties().set ("bipolar", bipolar);
    content.addAndMakeVisible (s);
}

void MonoFixAudioProcessorEditor::setupToggle (juce::TextButton& b, juce::Colour accent, const juce::String& tip)
{
    b.setClickingTogglesState (true);
    b.setColour (juce::TextButton::buttonOnColourId, accent);
    b.setTooltip (tip);
    content.addAndMakeVisible (b);
}

void MonoFixAudioProcessorEditor::showPresetName()
{
    const auto name = proc.getPresetName();
    presetBox.setSelectedId (0, juce::dontSendNotification);   // lets you re-select the same preset
    presetBox.setText (name, juce::dontSendNotification);
}

//==============================================================================
void MonoFixAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (Col::bg);
}

void MonoFixAudioProcessorEditor::resized()
{
    const float scale = (float) getWidth() / (float) baseWidth;
    content.setBounds (0, 0, baseWidth, baseHeight);
    content.setTransform (juce::AffineTransform::scale (scale));
    proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);

    presetBox.setBounds (560, 13, 238, 32);
    bypassButton.setBounds (814, 13, 150, 32);

    correlator.setBounds (rCorrelator);
    meters.setBounds (rMeters);

    // Mono Bass
    {
        const auto r = rMonoSec;
        mbOnButton.setBounds (r.getRight() - 14 - 58, r.getY() + 10, 58, 26);
        freqKnob.setBounds (r.getX() + 8, r.getY() + 38, 144, 156);
        slopeChoice->setBounds (r.getX() + 160, r.getY() + 66, r.getWidth() - 160 - 14, 122);
    }
    // Width
    {
        const auto r = rWidthSec;
        collapseButton.setBounds (r.getRight() - 14 - 94, r.getY() + 10, 94, 26);
        widthKnob.setBounds (r.getX() + (r.getWidth() - 150) / 2, r.getY() + 38, 150, 156);
    }
    // Alignment
    {
        const auto r = rAlignSec;
        polLButton.setBounds (r.getX() + 14, r.getY() + 42, 74, 34);
        polRButton.setBounds (r.getX() + 14, r.getY() + 82, 74, 34);
        autoButton.setBounds (r.getX() + 14, r.getY() + 132, 74, 54);
        alignKnob.setBounds (r.getX() + 98, r.getY() + 36, r.getWidth() - 98 - 8, 158);
    }
    // Monitoring
    {
        const auto r = rMonSec;
        monitorChoice->setBounds (r.getX() + 14, r.getY() + 42, r.getWidth() - 28, 80);
        pointChoice->setBounds (r.getX() + 14, r.getY() + 154, r.getWidth() - 28, 34);
    }
}

void MonoFixAudioProcessorEditor::paintContent (juce::Graphics& g)
{
    using namespace juce;

    g.fillAll (Col::bg);

    // --- header -------------------------------------------------------------------
    g.setColour (Col::text);
    g.setFont (font (26.0f, true));
    g.drawText ("MONOFIX", Rectangle<int> (20, 12, 160, 34), Justification::centredLeft);
    g.setColour (Col::textDim);
    g.setFont (font (13.0f));
    g.drawText (utf8 ("stereo low-end repair  ·  latence 0"), Rectangle<int> (168, 20, 260, 20), Justification::centredLeft);

    g.setColour (Col::textFaint);
    g.setFont (font (12.0f, true));
    g.drawText ("PRESET", Rectangle<int> (496, 13, 58, 32), Justification::centredRight);

    const bool bypassed = proc.apvts.getRawParameterValue (ParamID::bypass)->load() > 0.5f;
    const int  monitor  = (int) std::lround (proc.apvts.getRawParameterValue (ParamID::monitor)->load());

    // --- sections ------------------------------------------------------------------------
    struct Section { Rectangle<int> r; const char* title; Colour accent; };
    const Section sections[] = {
        { rMonoSec,  "MONO BASS",        Col::mono },
        { rWidthSec, "LARGEUR",          Col::width },
        { rAlignSec, "ALIGNEMENT L/R",   Col::align },
        { rMonSec,   "ÉCOUTE",           Col::monitor },
    };

    for (const auto& s : sections)
    {
        const auto r = s.r.toFloat();
        g.setColour (Col::panel);
        g.fillRoundedRectangle (r, 10.0f);

        const bool soloActive = (s.r == rMonSec) && monitor != monOff;
        g.setColour (soloActive ? Col::monitor : Col::panelEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, soloActive ? 2.0f : 1.0f);

        g.setColour (s.accent);
        g.fillRoundedRectangle (r.getX() + 14.0f, r.getY() + 16.0f, 4.0f, 14.0f, 2.0f);
        g.setColour (Col::text);
        g.setFont (font (14.0f, true));
        g.drawText (utf8 (s.title), Rectangle<float> (r.getX() + 24.0f, r.getY() + 12.0f, r.getWidth() - 30.0f, 22.0f),
                    Justification::centredLeft);
    }

    g.setColour (Col::textDim);
    g.setFont (font (12.0f, true));
    g.drawText ("PENTE", Rectangle<int> (rMonoSec.getX() + 160, rMonoSec.getY() + 44, 110, 18), Justification::centredLeft);
    g.drawText (utf8 ("POINT D'ÉCOUTE"), Rectangle<int> (rMonSec.getX() + 14, rMonSec.getY() + 132, 180, 18), Justification::centredLeft);

    if (monitor != monOff)
    {
        g.setColour (Col::monitor);
        g.setFont (font (12.5f, true));
        g.drawText (utf8 ("● SOLO ACTIF"), Rectangle<int> (rMonSec.getRight() - 112, rMonSec.getY() + 12, 100, 22),
                    Justification::centredRight);
    }

    if (bypassed)
    {
        g.setColour (Col::bypass);
        g.setFont (font (13.0f, true));
        g.drawText (utf8 ("BYPASS : sortie = entrée"), Rectangle<int> (168, 38, 260, 16), Justification::centredLeft);
    }
}

//==============================================================================
void MonoFixAudioProcessorEditor::refreshDisplays()
{
    const double sr  = proc.getSampleRate() > 0.0 ? proc.getSampleRate() : 44100.0;
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;

    bool gotFrames = false;
    for (;;)
    {
        const int n = proc.pullAnalysisFrames (frameBuffer.data(), (int) frameBuffer.size());
        if (n <= 0)
            break;

        for (int i = 0; i < n; ++i)
            model.ingest (frameBuffer[(size_t) i], sr);

        gotFrames = true;
    }

    const double dt = lastTick > 0.0 ? juce::jlimit (0.0, 0.25, now - lastTick) : 1.0 / 30.0;
    lastTick = now;

    if (gotFrames)
        lastFrameTime = now;
    else if (now - lastFrameTime > 0.25)
    {
        // audio stopped: let the displays fall back instead of freezing
        AnalysisFrame silence;
        silence.numSamples = juce::jmax (1, (int) (dt * sr));
        model.ingest (silence, sr);
    }

    model.tick (dt);

    const bool mbOn = proc.apvts.getRawParameterValue (ParamID::mbOn)->load() > 0.5f;
    correlator.update (model, mbOn);
    meters.update (model, mbOn);

    const int  monitor  = (int) std::lround (proc.apvts.getRawParameterValue (ParamID::monitor)->load());
    const bool bypassed = proc.apvts.getRawParameterValue (ParamID::bypass)->load() > 0.5f;
    if (monitor != lastMonitor || bypassed != lastBypass)
    {
        lastMonitor = monitor;
        lastBypass  = bypassed;
        content.repaint();
    }

    // keep the preset label in sync (e.g. after a project reload)
    if (presetBox.getText() != proc.getPresetName() && ! presetBox.isPopupActive())
        showPresetName();
}
