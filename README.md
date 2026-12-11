# Neonfall

An ambient, pannable, procedurally generated 2D cyberpunk city diorama.
No player, no score, no win or lose — just a huge living city you explore
with the mouse and reshape with environment toggles.

*(Work in progress — full README with controls, config options and
architecture lands with the final milestone.)*

## Build & run

```sh
make        # build (uses system raylib if present, else bundled copy)
make run    # build + run
make clean  # remove artifacts
```

Requires Debian Linux 64-bit, gcc, make. Links against raylib 5.x; if no
system raylib is found the Makefile builds the vendored raylib 5.5 from
`third_party/raylib`.
