# TCM probe for the EnMT carrier

Bring-up check for the TCM 515 on the carrier, without the gateway. Every 4 s it prints over USB:

- the idle level of the TCM lines (P0.10 TCM TX, P0.09 TCM RX, P0.31 nRESET) with pull-down, no pull and pull-up. A line the TCM drives reads the same with every pull; one that follows the pull is floating. nRESET reading 0 even with the pull-up means the TCM is held in reset (on the first carrier: pad 24 shorted low) or unpowered.
- a 20 ms reset pulse, then an ESP3 CO_RD_IDBASE at 57600 and 460800 baud, both pin orientations, with the bytes that come back. A working TCM answers at 57600 with its CO_READY event and the base ID response.

```sh
source scripts/ncs-env.sh
west build -b promicro_nrf52840/nrf52840/uf2 -d spike/tcm-probe/build spike/tcm-probe
python3 scripts/make-uf2.py -o spike/tcm-probe/build/tcm-probe.uf2 --deploy --port /dev/cu.usbmodem... \
    spike/tcm-probe/build/tcm-probe/zephyr/zephyr.hex
```

Only the app is written (0x1000 on), so the factory data and settings stay. The probe has no shell: double-tap RESET to get back to the ENMTBOOT drive, then flash the gateway again.
