# Contributing to Overfall FM

Overfall FM is a small fork. Bugs and ideas: [Issues](https://github.com/delirioux/overfall-fm/issues) on this repository,
please; not [Felucca](https://github.com/hugelton/Felucca)'s, [Tuna](https://github.com/delirioux/tuna)'s or [Sill](https://github.com/delirioux/sill)'s trackers: Overfall FM is maintained here.

With a bug, say the Overfall FM version (the splash), the layers you had and what they did, the steps to reproduce it,
what you expected and what happened. A change to the patterns, the modifiers or the arpeggiator goes in
`firmware/src/sa_layer.c`, to the sounds and kits in `sa_sounds.h`. The keys only ever play music. `sh tests/sa_tests.sh`
must pass.

The Firmware Hub's card (`fmhub.json` and its picture) has strict rules: read [docs/HUB.md](docs/HUB.md) before changing either.
