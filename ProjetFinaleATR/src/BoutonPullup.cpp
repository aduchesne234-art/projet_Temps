#include "BoutonPullup.h"

BoutonPullup::BoutonPullup(uint8_t pin)
{
    _pin = pin;
}

void BoutonPullup::begin()
{
    pinMode(_pin, INPUT_PULLUP);   // la broche reste a HIGH tant qu'on n'appuie pas
}

bool BoutonPullup::appuye()
{
    return digitalRead(_pin) == LOW;
}

bool BoutonPullup::relache()
{
    return digitalRead(_pin) == HIGH;
}
