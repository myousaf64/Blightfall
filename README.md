# Blightfall

Textures and terrain made from small JSON recipes. The game is in progress: see [#61](https://github.com/myousaf64/Blightfall/issues/61).

## Build

Needs Linux, CMake 3.22, a C++17 compiler, SDL2 (`libsdl2-dev`) and OpenGL.

```sh
cmake -S . -B build
cmake --build build -j
```

## Play

```sh
sudo apt install libsdl2-dev   # before the build, on Debian or Ubuntu
./build/blightfall             # start it from the repo root
```

| Input | Action |
|---|---|
| Mouse | Look |
| W, A, S, D | Move |
| Left mouse button | Fire |
| R | Restart after a win or a loss |
| Esc | Quit |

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
