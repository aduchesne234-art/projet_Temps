#ifndef Led_h
#define Led_h
#include <Arduino.h>

class Led
{
private:
    int broche;
    bool etat;

public:
    Led(int broche);
    void begin();
    void allumer();
    void eteindre();
    void toggle();
    bool getEtat();
};

#endif