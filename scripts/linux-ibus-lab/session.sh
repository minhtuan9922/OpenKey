#!/usr/bin/env bash
# Runs apps.py in a private headless GNOME session: own HOME, D-Bus, IBus and
# GNOME Shell, so the desktop and its input method are never touched.
# Usage: session.sh <ibus-engine-openkey> <app> [style]     apps: see apps.py
set -u
here="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
if [[ -z "${LAB_ROOT:-}" ]]; then
    engine="$(realpath -- "$1")"; shift
    [[ -x "$engine" ]] || { echo "No engine at $engine" >&2; exit 2; }
    root="$(mktemp -d "${TMPDIR:-/tmp}/openkey-lab-XXXXXX")"
    trap 'sleep 0.5; rm -rf -- "$root" 2>/dev/null || { sleep 1; rm -rf -- "$root"; }' EXIT
    mkdir -p "$root"/{home/.config/glib-2.0/settings,home/.config/openkey,home/.local/share/applications,run,component}
    chmod 700 "$root/run"
    env -i PATH="$PATH" LANG=C.UTF-8 LAB_ROOT="$root" HOME="$root/home" TMPDIR="$root" \
        ${LAB_ARCMENU:+LAB_ARCMENU="$LAB_ARCMENU"} ${LAB_ELECTRON:+LAB_ELECTRON="$LAB_ELECTRON"} ${LAB_FIREFOX:+LAB_FIREFOX="$LAB_FIREFOX" MOZ_ENABLE_WAYLAND=1} XDG_RUNTIME_DIR="$root/run" XDG_CONFIG_HOME="$root/home/.config" XDG_DATA_DIRS=/usr/local/share:/usr/share \
        XDG_SESSION_TYPE=wayland XDG_CURRENT_DESKTOP=GNOME GSETTINGS_BACKEND=keyfile NO_AT_BRIDGE=1 LIBGL_ALWAYS_SOFTWARE=1 \
        IBUS_COMPONENT_PATH="$root/component" IBUS_ADDRESS_FILE="$root/ibus-address" \
        dbus-run-session -- bash "${BASH_SOURCE[0]}" "$engine" "$@" 2>"$root/noise.log"
    exit
fi
root="$LAB_ROOT"; engine="$1"; app="$2"; style="${3:-Direct}"
# Never the real system bus: GNOME Shell would register with GDM and logind.
export DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SESSION_BUS_ADDRESS"
sed -e "s|@OPENKEY_IBUS_ENGINE@|$engine|" -e 's|@PROJECT_VERSION@|0|' \
    "$here/../../Sources/OpenKey/linux/ibus/openkey.xml.in" > "$root/component/openkey.xml"
cat > "$HOME/.config/glib-2.0/settings/keyfile" <<K
[org/gnome/desktop/input-sources]
sources=[('ibus', 'openkey')]
[org/gnome/shell]
enabled-extensions=['openkey-app-identity@openkey.local']
welcome-dialog-last-shown-version='99'
[org/gnome/desktop/interface]
enable-animations=false
K
printf '[Desktop Entry]\nType=Application\nName=Field\nExec=true\n' > "$HOME/.local/share/applications/org.openkey.Field.desktop"
sed 's/Field/Firefox/' "$HOME/.local/share/applications/org.openkey.Field.desktop" > "$HOME/.local/share/applications/firefox.desktop"
sed 's/Field/Discord/' "$HOME/.local/share/applications/org.openkey.Field.desktop" > "$HOME/.local/share/applications/discord.desktop"
printf 'InputStyle=%s\nInputType=Telex\n' "$style" > "$HOME/.config/openkey/ibus.conf"
[[ "$app" != overview && "$app" != arcmenu ]] || printf 'RememberInputMethodPerApplication=True\nUseGnomeApplicationIdentity=True\n' >> "$HOME/.config/openkey/ibus.conf"
[[ "$app" != overview && "$app" != arcmenu ]] || printf 'TriggerKeys=Control+space Control+Shift_L\n' > "$HOME/.config/openkey/ibus-hotkeys.conf"
# The extension under test comes from the source tree, before an installed one.
mkdir -p "$HOME/.local/share/gnome-shell/extensions"
cp -r "$here/../../tools/gnome-app-identity" "$HOME/.local/share/gnome-shell/extensions/openkey-app-identity@openkey.local"
if [[ "$app" == arcmenu ]]; then
    cp -r "$LAB_ARCMENU" "$HOME/.local/share/gnome-shell/extensions/arcmenu@arcmenu.com" || exit 2
    sed -i "s/^enabled-extensions=.*/enabled-extensions=['openkey-app-identity@openkey.local', 'arcmenu@arcmenu.com']/" "$HOME/.config/glib-2.0/settings/keyfile"
    printf "[org/gnome/shell/extensions/arcmenu]\narcmenu-hotkey=['Super_L']\narcmenu-hotkey-overlay-key-enabled=true\nmenu-layout='11'\n" >> "$HOME/.config/glib-2.0/settings/keyfile"
fi
ibus-daemon --panel=disable --config=disable --cache=none > "$root/ibus.log" 2>&1 & daemon=$!
gnome-shell --headless --no-x11 --wayland-display openkey-lab --virtual-monitor 1280x900 > "$root/shell.log" 2>&1 & shell=$!
for _ in $(seq 200); do
    [[ -S "$XDG_RUNTIME_DIR/openkey-lab" ]] && gdbus call --session --dest org.gnome.Shell --object-path /org/openkey/FocusedApplication \
        --method org.openkey.FocusedApplication1.GetFocus >/dev/null 2>&1 && break
    sleep 0.1
done
LAB_STYLE="$style" WAYLAND_DISPLAY=openkey-lab timeout 150 python3 -u "$here/apps.py" "$app" 2>&1; code=$?
if [[ $code != 0 ]]; then tail -15 "$root/shell.log" "$root/app.log" | cut -c1-200; fi
kill "$shell" "$daemon" 2>/dev/null; wait 2>/dev/null
exit "$code"
