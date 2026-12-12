# Espruino step counter

`stepcount.c` and `stepcount.h` are copied unmodified from Espruino
(https://github.com/espruino/Espruino), `libs/misc/`, at commit
`f73b627d72b73c007e69f356fe2dac1defd354ba`. They are under the Mozilla Public License 2.0
(see their headers), unlike the rest of akelito: changes to them stay under the MPL.

The algorithm was tuned with https://github.com/gfwilliams/step-count.

`jsutils.h` and `int_sqrt32.c` replace the only part of Espruino it uses, and are MIT, as
akelito.

The input is 12.5 Hz samples of x² + y² + z², with 8192 = 1g. The state is in globals, so there
can only be one step counter.
