#!/usr/bin/env bash
# Runs a test against a private ibus-daemon and the built OpenKey engine. Never
# touches the desktop: own session bus, own IBus address file, own config.
# Usage: RunIbusTests.sh <ibus-engine-openkey> <test> [args...]
set -euo pipefail
if [[ -z "${OPENKEY_IBUS_TEST_ROOT:-}" ]]; then
    root="$(mktemp -d "${TMPDIR:-/tmp}/openkey-ibus-XXXXXX")"
    # A gvfs mount may outlive the bus for a moment.
    trap 'rm -rf -- "$root" 2>/dev/null || { sleep 1; rm -rf -- "$root"; }' EXIT
    mkdir -p "$root/component" "$root/config" "$root/cache" "$root/data" "$root/runtime"
    chmod 700 "$root/runtime"
    env -u DISPLAY -u WAYLAND_DISPLAY -u IBUS_ADDRESS OPENKEY_IBUS_TEST_ROOT="$root" \
        XDG_CONFIG_HOME="$root/config" XDG_CACHE_HOME="$root/cache" XDG_DATA_HOME="$root/data" \
        XDG_RUNTIME_DIR="$root/runtime" IBUS_ADDRESS_FILE="$root/address" \
        IBUS_COMPONENT_PATH="$root/component" GSETTINGS_BACKEND=memory \
        dbus-run-session -- bash "${BASH_SOURCE[0]}" "$@"
    exit
fi
root="$OPENKEY_IBUS_TEST_ROOT"
engine="$1"; shift
cat > "$root/component/openkey.xml" <<XML
<component><name>org.freedesktop.IBus.OpenKey</name><description>test</description>
<exec>$engine --ibus</exec><version>0</version><author>test</author><license>GPL</license>
<homepage>x</homepage><textdomain>openkey</textdomain><engines><engine><name>openkey</name>
<longname>OpenKey</longname><description>test</description><language>vi</language><license>GPL</license>
<author>test</author><icon></icon><layout>default</layout><rank>1</rank></engine></engines></component>
XML
ibus-daemon --panel=disable --emoji-extension=disable --config=disable --cache=none >"$root/daemon.log" 2>&1 &
daemon=$!
trap 'kill "$daemon" 2>/dev/null || true; wait "$daemon" 2>/dev/null || true' EXIT
for _ in $(seq 100); do [[ -s "$root/address" ]] && break; sleep 0.05; done
if ! "$@"; then
    echo "--- ibus-daemon log" >&2; cat "$root/daemon.log" >&2
    exit 1
fi
