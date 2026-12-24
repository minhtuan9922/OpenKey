#!/usr/bin/env bash
set -euo pipefail
repo_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="$repo_dir/build/ubuntu-ibus-deb"
cmake -S "$repo_dir" -B "$build_dir" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DOPENKEY_BUILD_IBUS=ON -DOPENKEY_BUILD_UI=ON -DOPENKEY_BUILD_SERVICE=ON \
    -DOPENKEY_BUILD_IBUS_DEB=ON -DOPENKEY_BUILD_SMOKE_TESTS=ON -DOPENKEY_WARNINGS_AS_ERRORS=ON
cmake --build "$build_dir" --parallel "$(( ($(nproc) + 1) / 2 ))"
ctest --test-dir "$build_dir" --parallel 4 --output-on-failure
cpack --config "$build_dir/CPackConfig.cmake"

# Check the package itself: payload, descriptor and the packaged engine typing.
version="$(sed -n 's/^set(CPACK_PACKAGE_VERSION "\(.*\)")$/\1/p' "$repo_dir/cmake/LinuxIbusDeb.cmake")"
deb="$repo_dir/dist/linux/openkey-ibus_${version}-1_$(dpkg --print-architecture).deb"
(cd "$(dirname "$deb")" && sha256sum --check --quiet "$(basename "$deb").sha256")
stage="$(mktemp -d "$build_dir/deb-check-XXXXXX")"
trap 'rm -rf -- "$stage"' EXIT
dpkg-deb -x "$deb" "$stage"
component="$stage/usr/share/ibus/component/openkey.xml"
engine="$(sed -n 's|.*<exec>\(.*\) --ibus</exec>.*|\1|p' "$component")"
for file in "$engine" /usr/bin/openkey-settings /usr/bin/openkey-service \
    /usr/share/applications/org.openkey.Settings.desktop /etc/xdg/autostart/openkey-tray.desktop; do
    [[ -f "$stage$file" ]] || { echo "Missing from package: $file" >&2; exit 1; }
done
if find "$stage" -path '*fcitx5*' | grep -q .; then echo "Fcitx5 files in the IBus package" >&2; exit 1; fi
bash "$repo_dir/Tests/RunIbusTests.sh" "$stage$engine" "$build_dir/Sources/OpenKey/linux/ibus/openkey_ibus_engine_tests"
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QT_IM_MODULE=compose \
    "$stage/usr/bin/openkey-settings" --smoke-test
echo "IBus DEB PASS: $deb"
