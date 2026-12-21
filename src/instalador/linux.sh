#!/usr/bin/env bash
set -euo pipefail

version="@VERSION@"
work="$(mktemp -d)"
trap 'rm -rf -- "$work"' EXIT

fail() {
    echo "$1" >&2
    exit 1
}

find_game() {
    local root library
    for root in "$HOME/.steam/steam" "$HOME/.local/share/Steam" \
        "$HOME/.var/app/com.valvesoftware.Steam/.local/share/Steam" "$HOME/snap/steam/common/.local/share/Steam"; do
        [ -d "$root/steamapps" ] || continue
        while IFS= read -r library; do
            if [ -f "$library/steamapps/common/Geometry Dash/GeometryDash.exe" ]; then
                printf '%s\n' "$library/steamapps/common/Geometry Dash"
                return 0
            fi
        done < <(
            printf '%s\n' "$root"
            sed -n 's/^[[:space:]]*"path"[[:space:]]*"\(.*\)".*/\1/p' "$root/steamapps/libraryfolders.vdf" 2>/dev/null || true
        )
    done
    return 1
}

game="${1:-}"
[ -n "$game" ] || game="$(find_game)" || fail "No encontre Geometry Dash. Usa: bash Mio-linux \"/ruta/a/Geometry Dash\""
[ -f "$game/GeometryDash.exe" ] || fail "En \"$game\" no esta GeometryDash.exe"
genuine="e6d9bafb9a41e42fba7b21553db49f8719027af3f0deb23ff86cfc44d60e776d"
if [ ! -f "$game/../../appmanifest_322170.acf" ] ||
    [ "$(sha256sum "$game/steam_api64.dll" 2>/dev/null | cut -d' ' -f1)" != "$genuine" ]; then
    fail "Mio solo funciona con la copia original de Geometry Dash de Steam."
fi

if pgrep -f 'GeometryDash\.exe' >/dev/null 2>&1; then
    fail "Cierra Geometry Dash y vuelve a ejecutar el instalador."
fi

source="$work/carga"
mkdir -p "$source"
sed '1,/^__CARGA__$/d' "$0" | base64 -d | tar -xzf - -C "$source" 2>/dev/null || true
if [ ! -f "$source/Mio.dll" ] || [ ! -f "$source/XInput1_4.dll" ]; then
    fail "El instalador esta incompleto. Descargalo otra vez desde Releases."
fi
echo "Instalando Mio $version"

loader="$game/XInput1_4.dll"
if [ -f "$loader" ] && ! tr -d '\000' <"$loader" | grep -a 'Mio\.dll' >/dev/null; then
    read -r -p "Ya hay un XInput1_4.dll de otro mod (por ejemplo Geode). Reemplazarlo? [s/N] " answer
    [[ "$answer" == [sS] ]] || fail "No cambie nada."
fi

mkdir -p "$game/Mio"
cp -f -- "$source/Mio.dll" "$game/Mio.dll"
cp -f -- "$source/XInput1_4.dll" "$loader"
rm -f -- "$game/Mio.dll.nuevo"

cat <<'MESSAGE'
Mio quedo instalado.

Falta un paso, solo la primera vez. En Steam: Geometry Dash > Propiedades > Parametros de lanzamiento, pega:

WINEDLLOVERRIDES="xinput1_4=n,b" %command%

Abre el juego y pulsa Tab.
MESSAGE
exit 0
