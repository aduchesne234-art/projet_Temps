#ifndef BOUTON_PULLUP_H
#define BOUTON_PULLUP_H

#include <Arduino.h>

// Bouton branche entre la broche et GND (pull-up interne, actif a LOW)
class BoutonPullup
{
private:
    uint8_t _pin;

public:
    BoutonPullup(uint8_t pin);
    void begin();
    bool appuye();   // true si la broche est a LOW
    bool relache();  // true si la broche est a HIGH
};

#endif