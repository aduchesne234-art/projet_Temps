#include "Led.h"

Led::Led(int pin)
{
  broche = pin;
  etat = false;
}

void Led::begin()
{
  pinMode(broche, OUTPUT);
  digitalWrite(broche, LOW);
  etat = false;
}

bool Led::getEtat()
{
  return etat;
}

void Led::allumer()
{
  digitalWrite(broche, HIGH);
  etat = true;
}

void Led::eteindre()
{
  digitalWrite(broche, LOW);
  etat = false;
}

void Led::toggle()
{
  if (etat) eteindre();
  else      allumer();
}
