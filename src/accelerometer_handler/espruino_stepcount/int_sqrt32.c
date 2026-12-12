// For stepcount.c, as in Espruino's jsutils.c. Not from Espruino (MIT, as akelito)
#include "jsutils.h"

unsigned short int
int_sqrt32(unsigned int x)
{
    // Bit by bit, from the highest power of four
    unsigned int result = 0;
    unsigned int bit = 1u << 30;

    while (bit > x)
    {
        bit >>= 2;
    }

    while (bit != 0)
    {
        if (x >= result + bit)
        {
            x -= result + bit;
            result = (result >> 1) + bit;
        }
        else
        {
            result >>= 1;
        }
        bit >>= 2;
    }

    return (unsigned short int)result;
}
