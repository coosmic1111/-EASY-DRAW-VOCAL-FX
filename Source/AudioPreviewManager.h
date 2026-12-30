#pragma once
#include <JuceHeader.h>
#include <atomic>

// Transporte de escucha previa. La interfaz envia ordenes; el hilo de audio avanza la posicion.
class AudioPreviewManager
{
public:
    void play (double fromSeconds);
    void playRange (double start, double end, bool loopIt);
    void stop();
    void clearRange();

    std::atomic<bool> playing { false }, loop { false }, rangeActive { false };
    std::atomic<double> position { 0 }, rangeStart { 0 }, rangeEnd { 0 };
    std::atomic<int> soloRegion { -1 };
    std::atomic<int> seekCounter { 0 };  // cambia cuando hay que reiniciar colas
};
