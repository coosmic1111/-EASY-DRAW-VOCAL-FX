#pragma once
#include <JuceHeader.h>
#include <array>

enum class FxType { Throw = 0, Reverse, Stutter, Tape, Demon, Doubler, Phone };
constexpr int kNumFx = 7;
constexpr int kMaxParams = 10;

struct ParamSpec { const char* name; float min, max, def; const char* suffix; int choices; };
struct FxInfo
{
    const char* id; const char* name; const char* description; juce::uint32 colour;
    int numParams; std::array<ParamSpec, kMaxParams> p;
};

// Indices de parametros (deben coincidir con la tabla)
namespace ThrowP   { enum { Division, Time, Feedback, Repeats, HighPass, LowPass, Mix, FadeIn, FadeOut }; }
namespace ReverseP { enum { Space, Bright, Level, Length, Invert }; }
namespace StutterP { enum { Repeats, Speed, Division, Gate, Intensity, Mix }; }
namespace TapeP    { enum { Speed, Saturation, Wow, Flutter, Degrade, Filter, Mix }; }
namespace DemonP   { enum { Pitch, Formant, Distortion, Saturation, Resonance, Mix }; }
namespace DoubleP  { enum { Detune, Delay, Width, Mod, Mix }; }
namespace PhoneP   { enum { Low, High, Resonance, Distortion, Noise, Mix }; }

inline const FxInfo& fxInfo (FxType t)
{
    static const std::array<FxInfo, kNumFx> table {{
        { "throw", "THROW", "Lanza al eco solo las palabras marcadas, sincronizado al tempo.", 0xff9b7cff, 9,
          {{ {"DIVISIÓN",0,6,3,"",7}, {"TIEMPO",20,2000,375," ms",0}, {"FEEDBACK",0,95,55,"%",0}, {"REPETIR",1,8,4,"",0},
             {"CORTE BAJO",20,2000,250," Hz",0}, {"CORTE ALTO",800,20000,6000," Hz",0}, {"MEZCLA",0,100,45,"%",0},
             {"ENTRADA",1,500,10," ms",0}, {"SALIDA",1,500,30," ms",0} }} },
        { "reverse", "REVERSE", "Reverb al revés que ENTRA a la palabra. Ideal en intros y arranques de frase.", 0xff36a8ff, 5,
          {{ {"ESPACIO",0,100,70,"%",0}, {"BRILLO",0,100,65,"%",0}, {"ENTRADA",0,100,80,"%",0},
             {"MODO",0,2,1,"",3}, {"INVERTIR",0,1,1,"",2} }} },
        { "stutter", "STUTTER", "Repite el arranque del fragmento de forma rítmica.", 0xffffd84d, 6,
          {{ {"REPETIR",1,16,4,"",0}, {"VELOCIDAD",50,200,100,"%",0}, {"DIVISIÓN",0,4,3,"",5},
             {"DURACIÓN",10,100,90,"%",0}, {"INTENSIDAD",0,100,20,"%",0}, {"MEZCLA",0,100,100,"%",0} }} },
        { "tape", "TAPE", "Cinta analógica: saturación, wow, flutter y desgaste.", 0xffff6ab8, 7,
          {{ {"VELOCIDAD",0,100,50,"%",0}, {"SATURA",0,100,45,"%",0}, {"WOW",0,100,35,"%",0}, {"FLUTTER",0,100,25,"%",0},
             {"DESGASTE",0,100,20,"%",0}, {"FILTRO",1000,20000,9000," Hz",0}, {"MEZCLA",0,100,100,"%",0} }} },
        { "demon", "DEMON", "Voz oscura y grave con tono y formantes independientes.", 0xffff5560, 6,
          {{ {"PITCH",-12,12,-7," st",0}, {"FORMANTE",-12,12,-4," st",0}, {"DISTORSIÓN",0,100,20,"%",0},
             {"SATURA",0,100,35,"%",0}, {"RESONANCIA",0,100,30,"%",0}, {"MEZCLA",0,100,100,"%",0} }} },
        { "doubler", "DOUBLER", "Dos voces extra desafinadas y abiertas en estereo.", 0xff4ee6b0, 5,
          {{ {"DESAFINAR",0,50,14," ct",0}, {"RETARDO",5,60,22," ms",0}, {"ANCHURA",0,100,85,"%",0},
             {"MODULAR",0,100,30,"%",0}, {"MEZCLA",0,100,60,"%",0} }} },
        { "phone", "PHONE", "Llamada telefónica o radio de altavoz pequeño.", 0xffff9f43, 6,
          {{ {"CORTE BAJO",100,1500,400," Hz",0}, {"CORTE ALTO",1500,8000,3200," Hz",0}, {"RESONANCIA",0,100,35,"%",0},
             {"DISTORSIÓN",0,100,30,"%",0}, {"RUIDO",0,100,8,"%",0}, {"MEZCLA",0,100,100,"%",0} }} } }};
    return table[(size_t) t];
}

struct EffectRegion
{
    int id = 0;                 // tambien es el orden de insercion en la cadena
    double start = 0, end = 0;  // segundos
    FxType type = FxType::Reverse;
    bool enabled = true;
    std::array<float, kMaxParams> params {};

    static std::array<float, kMaxParams> defaults (FxType t)
    {
        std::array<float, kMaxParams> a {};
        for (int i = 0; i < fxInfo (t).numParams; ++i) a[(size_t) i] = fxInfo (t).p[(size_t) i].def;
        return a;
    }

    static float limit (FxType t, int i, float v)
    {
        const auto& s = fxInfo (t).p[(size_t) i];
        return std::isfinite (v) ? juce::jlimit (s.min, s.max, v) : s.def;
    }

    juce::ValueTree toTree() const
    {
        juce::ValueTree v ("REGION");
        v.setProperty ("id", id, nullptr);        v.setProperty ("start", start, nullptr);
        v.setProperty ("end", end, nullptr);      v.setProperty ("fx", fxInfo (type).id, nullptr);
        v.setProperty ("on", enabled, nullptr);
        for (int i = 0; i < fxInfo (type).numParams; ++i)
            v.setProperty ("p" + juce::String (i), params[(size_t) i], nullptr);
        return v;
    }

    static bool fromTree (const juce::ValueTree& v, EffectRegion& r)
    {
        for (int f = 0; f < kNumFx; ++f)
            if (v["fx"].toString() == fxInfo ((FxType) f).id)
            {
                r.type = (FxType) f;
                r.id = v["id"];
                r.start = juce::jmax (0.0, (double) v["start"]);
                r.end = (double) v["end"];
                r.enabled = v["on"];
                r.params = defaults (r.type);
                for (int i = 0; i < fxInfo (r.type).numParams; ++i)
                    r.params[(size_t) i] = limit (r.type, i, (float) v.getProperty ("p" + juce::String (i), r.params[(size_t) i]));
                return std::isfinite (r.start) && std::isfinite (r.end) && r.end > r.start;
            }
        return false;
    }
};
