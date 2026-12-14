# Blightfall

Textures and terrain made from small JSON recipes. The game `blightfall` uses them: destroy all the nests before the creatures kill you.

## Play

Download `blightgen-v0.2.0-linux-x86_64.tar.gz` from the [releases page](https://github.com/myousaf64/Blightfall/releases) and unpack it. Run these commands in the unpacked folder:

```sh
sudo apt install libsdl2-2.0-0 libgl1   # on Debian or Ubuntu
./blightfall
```

| Input | Action |
|---|---|
| Mouse | Look |
| W, A, S, D | Move |
| Left mouse button | Fire |
| R | Restart after a win or a loss |
| Esc | Quit |

## Build

Needs Linux, CMake 3.22, a C++17 compiler, SDL2 (`libsdl2-dev`) and OpenGL.

```sh
cmake -S . -B build
cmake --build build -j
./build/blightfall   # start it from the repo root
```

## Render a texture

```sh
./build/blightgen recipes/brick_wall.json 42 512   # recipe, seed, size
xdg-open out
```

The PNG files are in `out/`. More recipes are in `recipes/`.

## Test

```sh
ctest --test-dir build
```

## Licence

MIT. See [LICENSE](LICENSE).
