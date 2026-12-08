# Soldering the TCM 515 (U2)

![TCM 515 pads to solder](enocean-carrier-tcm-solder.png)

## Pads

- **Solder 11 pads:** 1, 2, 3, 6, 15, 20, 21, 22, 23, 24, 31 (GND, RF_868, TCM_RX/TX, VDD_TCM, TCM_NRESET, TCM_NTURBO).
- **Leave the other 20 dry.** They aren't connected on the carrier. On the module, 25, 26 and 27 are live test points.
- The ground pads (1, 3, 6, 15, 23) join the ground fill through thermal spokes (0.3 mm gap, 0.4 mm spokes), so they don't need a lot of heat.
- Nothing under the module can short: there's no top copper under it, and the 9 vias under its edge are ground and covered by solder mask.
- Each pad sticks out 0.65 mm past the module edge, so the iron can touch the pad and the module's half-hole (castellation) at the same time.

## Tools

A small chisel or bevel tip (1–1.6 mm), about 340 °C (360 °C for the ground pads), 0.3–0.5 mm solder, a flux pen and a magnifier.

## Steps

1. **Solder the TCM before anything else**: before C3, R1, FB1/C1/C2 and the nice!nano, so nothing is in the iron's way.
2. **Flux the 11 green pads.** Don't pre-tin them, or the module rocks and won't sit flat.
3. **Line up pin 1.** The silk dot near pads 1/2/3 marks it, at the corner by C4/R2. Push the module flat so its half-holes sit over the pads on all four sides.
4. **Tack one corner: pad 31 (NTURBO).** It has no ground fill, so it melts fast. Check alignment on all four sides under the magnifier. If it's off, reheat pad 31 and nudge the module.
5. **Tack the opposite corner: pad 6 (GND).** Now the module can't move.
6. **Solder the rest one pad at a time.** Touch the iron to the part of the pad outside the module and to the half-hole, feed a little solder into that corner and let it wick up the half-hole. About 2 s per pad, a bit longer on ground. Don't drag-solder: with this many empty pads in between, dragging is how you get bridges.
7. **Pad 2 (RF_868):** a small, clean joint, no blob. It's the antenna line, and the area next to it is kept free of copper on purpose.

## Bridges to watch for

The risky spots are where a soldered pad sits next to an empty one: **3↔4, 6↔5, 15↔14, 19↔20, 24↔25, 31↔30**.

A bridge onto an empty carrier pad isn't harmless, because the module may still have something on that pin. For example, 24↔25 would connect reset to a module test point. Clear any bridge with solder wick and flux.

## Check before powering up

1. Clean off the flux with IPA (isopropyl alcohol) and look along all four edges under the magnifier.
2. With the meter on continuity, check each soldered pad against its neighbours. Then check VDD_TCM against GND, measured on C1/C2: it must not be a short.
3. Then fit the nice!nano and do the power-up test.

R1 holds NTURBO high and JP1 is open, so the TCM starts at 57600 baud, which is what the firmware expects. Leave JP1 open.
