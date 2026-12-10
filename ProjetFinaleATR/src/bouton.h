#ifndef BOUTON_H
#define BOUTON_H

#include <Arduino.h>

// Lit la sortie Q d'une bascule 74LS279 (active a HIGH, pas de pull-up)
class Bouton
{
private:
    uint8_t _pin;

public:
    Bouton(uint8_t pin);
    void begin();
    bool appuye();   // true si Q = HIGH (appui memorise)
    bool relache();
};

#endif
