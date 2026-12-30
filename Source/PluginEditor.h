#pragma once
#include "WaveformEditor.h"

struct FxTab : juce::Button
{
    FxTab (FxType t) : juce::Button (fxInfo (t).name), type (t) {}
    FxType type; int zones = 0; bool enabled = true;
    std::function<void()> onPower, onSelect;
    void paintButton (juce::Graphics&, bool, bool) override;
    void clicked() override;
};

// Todo se dibuja en coordenadas 1056 x 1489 (las del boceto) y se escala.
class EditorCanvas : public juce::Component, private juce::Timer
{
public:
    explicit EditorCanvas (EasyDrawProcessor&);
    ~EditorCanvas() override;
    static constexpr int W = 1056, H = 1489;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void refresh();                 // sincroniza todo con el modelo
    void changed();                 // publica el plan y refresca
    void selectFx (FxType);
    void togglePlay();
    void load (const juce::File&);
    WaveformEditor wave;

private:
    void timerCallback() override;
    void buildPanel();
    void applyToSelection();
    void playSelection();
    void showMenu();
    void chooseFile (const juce::String& title, const juce::String& pattern, bool saving, std::function<void (juce::File)>);
    void setParamValue (int index, float value);
    void beginParamEdit();
    int ticks = 0;
    float shownValue (int index) const;

    EasyDrawProcessor& processor;
    ui::Pill menu { "Menu", ui::Icon::Menu }, prev { "Anterior", ui::Icon::Left }, next { "Siguiente", ui::Icon::Right }, star { "Favorito", ui::Icon::Star }, presetName { "Preset" };
    ui::Pill draw { "Dibujar", ui::Icon::Pencil }, select { "Seleccionar", ui::Icon::Cursor }, move { "Mover", ui::Icon::Move },
             cut { "Cortar", ui::Icon::Cut }, erase { "Borrar", ui::Icon::Erase }, live { "EN VIVO", ui::Icon::Dot },
             clear { "LIMPIAR", ui::Icon::Clear }, undo { "Deshacer", ui::Icon::Undo }, redo { "Rehacer", ui::Icon::Redo },
             play { "PLAY", ui::Icon::Play }, repeat { "REPETIR", ui::Icon::Repeat };
    juce::OwnedArray<FxTab> tabs;
    juce::OwnedArray<juce::Slider> knobs;
    juce::OwnedArray<ui::Pill> choices;
    std::vector<int> knobParam, choiceParam, choiceValue;
    ui::Pill apply { juce::String::fromUTF8 ("APLICAR A LA SELECCIÓN") }, regionOn { juce::String::fromUTF8 ("REGIÓN ACTIVA") }, regionDelete { "QUITAR" };
    juce::Slider fxAmount, mix, gain, bpm;
    ui::Pill playSel { juce::String::fromUTF8 ("OÍR SELECCIÓN"), ui::Icon::Play }, solo { "SOLO ESTE EFECTO" }, compare { "ORIGINAL (A/B)" },
             exportButton { "EXPORTAR WAV" };
    std::unique_ptr<juce::FileChooser> chooser;
    int builtType = -1;
};

class EasyDrawEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget
{
public:
    explicit EasyDrawEditor (EasyDrawProcessor&);
    ~EasyDrawEditor() override;
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (ui::bg); }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    EditorCanvas& getCanvas() { return canvas; }

private:
    ui::Look look;
    juce::TooltipWindow tooltips { this, 500 };
    EditorCanvas canvas;
};
