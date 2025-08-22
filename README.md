# RC2014 OPL3 CP/M player scaffolding

This project contains a minimal OPL3 driver and test program for RC2014 under CP/M 2.2, targeting an OPL3 card mapped at ports 0x60–0x63.

- 0x60: Index A
- 0x61: Data A
- 0x62: Index B
- 0x63: Data B

CPU: Z80 @ 7.3728 MHz (standard RC2014)
Toolchain: z88dk

What’s here
- cpm/OPLDRV.ASM: Z80 OPL3 I/O driver with conservative delays and a ~50 Hz busy-wait
- cpm/OPLDRV.H: C header for the driver
- cpm/OPLTEST.C: Minimal test that plays a tone on channel 0

Build
- From the cpm/ directory:
  zcc +cpm -SO3 -o OPLTEST.COM OPLTEST.C OPLDRV.ASM -create-app

Run (CP/M)
- Transfer OPLTEST.COM to your RC2014 CP/M media
- Run OPLTEST; you should hear a simple tone for ~2 seconds

Roadmap
- D00/DRO player using a compact decoder adapted from AdPlug (C-only, no heap)
- Optional bank B support and simple mixer balance
- Optional timing via calibrated busy-wait or external clock if present

Credits
- Based on knowledge from AdPlug (https://github.com/adplug/adplug). This repo contains only original code specific to RC2014 CP/M. Link to AdPlug for reference.

