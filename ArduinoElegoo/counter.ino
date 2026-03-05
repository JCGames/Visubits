#include <stdint.h>

void setup()
{
  DDRA = B11111111;
  DDRC = B11111111;
}

void loop()
{
  noInterrupts();

  for (uint32_t i = 0; i < 65536; ++i)
  {
    PORTA = i & B11111111;
    PORTC = (i >> 8) & B11111111;
    delayMicroseconds(10);
  }

  interrupts();
}
