#include "Bouton.h"

Bouton::Bouton(uint8_t pin)
{
    _pin = pin;
}

void Bouton::begin()
{
    pinMode(_pin, INPUT);   // pas de pull-up: la bascule fournit le niveau
}

bool Bouton::appuye()
{
    return digitalRead(_pin) == HIGH;
}

bool Bouton::relache()
{
    return digitalRead(_pin) == LOW;
}
