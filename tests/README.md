# Host regression tests

These tests exercise the production UI, rotary decoder, command parser and
storage implementation. The storage test substitutes a RAM partition that
enforces erase alignment and flash's one-to-zero write rule. Date conversion,
GPIO, FreeRTOS scheduling, physical OLED and sleep are outside these tests.

The tests cover wake gesture consumption, hold/release separation, erase
confirmation, sleep after release, stale browse replies, page boundaries,
RAM snapshots across flush/erase, bounded reads through corrupt records,
archive rotation and UART command validation.

With a native C compiler and CMake (separate from the ESP-IDF firmware build):

```sh
cmake -S tests -B build/host-tests
cmake --build build/host-tests
ctest --test-dir build/host-tests --output-on-failure
```

Hardware acceptance scenarios are listed in `docs/verification.md`. Adding
these tests does not imply that they or the hardware scenarios have been run.
