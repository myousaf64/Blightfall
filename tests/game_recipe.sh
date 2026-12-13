#!/bin/sh
# Usage: game_recipe.sh <path to blightfall> <recipes folder>
# A missing or bad recipe must give its path, a reason, and exit code 1. Needs no display.
set -eu
dir=$(mktemp -d)
trap 'rm -f "$dir"/recipes/*.json; rmdir "$dir/recipes" "$dir"' EXIT
mkdir "$dir/recipes"
cd "$dir"

expect() {
    code=0
    output=$(SDL_VIDEODRIVER=none "$1" 2>&1) || code=$?
    echo "$output"
    [ "$code" -eq 1 ]
    case $output in *"$2"*) ;; *) echo "expected: $2"; exit 1 ;; esac
}

expect "$1" "recipes/brick_wall.json: No such file"
cp "$2"/*.json recipes/
echo '{' > recipes/stone.json
expect "$1" "recipes/stone.json: "
sed 's/"normal": "normal"}/"other": "normal"}/' "$2/stone.json" > recipes/stone.json
expect "$1" "recipes/stone.json: the recipe has no output 'normal'"
cp "$2/stone.json" recipes/stone.json
expect "$1" "cannot start SDL"
