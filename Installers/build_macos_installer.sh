#!/usr/bin/env bash
#
# Builds the Melodify macOS installer (.pkg) with the system tools only.
#
# Usage:
#   Installers/build_macos_installer.sh [-b BUILD_DIR] [-v VERSION] [-o OUT_DIR]
#
# Defaults: build dir build2, version from CMakeLists.txt, output Installers/dist.
#
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT}/build2"
VERSION="$(sed -n 's/^project(Melodify VERSION \([0-9.]*\).*/\1/p' "${ROOT}/CMakeLists.txt" | head -1)"
OUT_DIR="${ROOT}/Installers/dist"
IDENTIFIER="com.audyomachine.melodify"
INCLUDE_MODELS=1

usage() {
    cat <<EOF
Usage: $0 [-b BUILD_DIR] [-v VERSION] [-o OUT_DIR] [--no-models]

  -b  CMake build directory that holds Melodify_artefacts/Release (default: build2)
  -v  Package version (default: ${VERSION})
  -o  Output directory for the .pkg (default: Installers/dist)
      --no-models  do not bundle the optional piano / guitar models
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        -b|--build-dir) BUILD_DIR="$2"; shift 2 ;;
        -v|--version)   VERSION="$2"; shift 2 ;;
        -o|--out)       OUT_DIR="$2"; shift 2 ;;
        --no-models)    INCLUDE_MODELS=0; shift ;;
        -h|--help)      usage; exit 0 ;;
        *) echo "Unknown argument: $1" >&2; usage; exit 1 ;;
    esac
done

ARTEFACTS="${BUILD_DIR}/Melodify_artefacts/Release"
APP="${ARTEFACTS}/Standalone/Melodify.app"
AU="${ARTEFACTS}/AU/Melodify.component"
VST3="${ARTEFACTS}/VST3/Melodify.vst3"

for artefact in "${APP}" "${AU}" "${VST3}"; do
    if [[ ! -e "${artefact}" ]]; then
        echo "Missing build artefact: ${artefact}" >&2
        echo "Build it first, for example: cmake --build ${BUILD_DIR} --target Melodify_All -j 8" >&2
        exit 1
    fi
done

STAGE="$(mktemp -d "${TMPDIR:-/tmp}/melodify-pkg.XXXXXX")"
trap 'rm -rf "${STAGE}"' EXIT

PAYLOAD="${STAGE}/payload"
SCRIPTS="${STAGE}/scripts"
RESOURCES="${STAGE}/resources"
mkdir -p "${PAYLOAD}/Applications" \
         "${PAYLOAD}/Library/Audio/Plug-Ins/Components" \
         "${PAYLOAD}/Library/Audio/Plug-Ins/VST3" \
         "${SCRIPTS}" \
         "${RESOURCES}/en.lproj" \
         "${OUT_DIR}"

echo "Staging Melodify ${VERSION}"
ditto "${APP}"  "${PAYLOAD}/Applications/Melodify.app"
ditto "${AU}"   "${PAYLOAD}/Library/Audio/Plug-Ins/Components/Melodify.component"
ditto "${VST3}" "${PAYLOAD}/Library/Audio/Plug-Ins/VST3/Melodify.vst3"

MODELS_SRC="${ROOT}/Models"
if [[ "${INCLUDE_MODELS}" -eq 1 ]]; then
    MODELS_DST="${PAYLOAD}/Library/Application Support/Melodify/Models"
    mkdir -p "${MODELS_DST}/basic_pitch" "${MODELS_DST}/piano" "${MODELS_DST}/guitar" "${MODELS_DST}/demucs"

    # Basic Pitch is tiny and also ships inside every plugin bundle. Copying it
    # here too keeps the offline path working from the CLI and the app.
    [[ -f "${MODELS_SRC}/basic_pitch/nmp.onnx" ]] && \
        cp -f "${MODELS_SRC}/basic_pitch/nmp.onnx" "${MODELS_DST}/basic_pitch/"
    if [[ -f "${MODELS_SRC}/piano/piano-notes-v1.onnx" ]]; then
        cp -f "${MODELS_SRC}/piano/piano-notes-v1.onnx" "${MODELS_DST}/piano/"
    else
        echo "  ! piano model missing, skipping" >&2
    fi
    if [[ -f "${MODELS_SRC}/guitar/guitar_crnn.onnx" ]]; then
        cp -f "${MODELS_SRC}/guitar/guitar_crnn.onnx" "${MODELS_DST}/guitar/"
        [[ -f "${MODELS_SRC}/guitar/guitar_crnn.onnx.data" ]] && \
            cp -f "${MODELS_SRC}/guitar/guitar_crnn.onnx.data" "${MODELS_DST}/guitar/"
    else
        echo "  ! guitar model missing, skipping" >&2
    fi
    if [[ -f "${MODELS_SRC}/demucs/htdemucs.onnx" ]]; then
        cp -f "${MODELS_SRC}/demucs/htdemucs.onnx" "${MODELS_DST}/demucs/"
    else
        echo "  ! Demucs model missing; stem separation will be unavailable" >&2
    fi
    chmod -R a+rX "${MODELS_DST}"
    # Strip AppleDouble sidecars that would otherwise ship as stray files.
    find "${PAYLOAD}" -name '._*' -type f -delete
    find "${PAYLOAD}" -name '.DS_Store' -type f -delete
else
    echo "Staging without optional models"
fi

# Extended attributes (quarantine / WhereFroms) turn into AppleDouble files
# inside the package payload, so clear them everywhere.
xattr -cr "${PAYLOAD}" 2>/dev/null || true
find "${PAYLOAD}" -name '._*' -type f -delete
find "${PAYLOAD}" -name '.DS_Store' -type f -delete

cat > "${SCRIPTS}/postinstall" <<'POSTINSTALL'
#!/bin/sh
# Audio Unit host cache must be refreshed so the new component is picked up.
/usr/bin/killall -9 AudioComponentRegistrar 2>/dev/null || true
exit 0
POSTINSTALL
chmod 755 "${SCRIPTS}/postinstall"

cat > "${RESOURCES}/en.lproj/welcome.html" <<EOF
<html><body style="font-family:-apple-system,Helvetica;font-size:12px">
<h2>Melodify ${VERSION}</h2>
<p>Audio to MIDI for voice, piano, guitar and full mixes.</p>
<p>This installer adds:</p>
<ul>
  <li><b>Melodify</b> to /Applications</li>
  <li><b>Audio Unit</b> to /Library/Audio/Plug-Ins/Components</li>
  <li><b>VST3</b> to /Library/Audio/Plug-Ins/VST3</li>
  <li>Transcription models to /Library/Application Support/Melodify/Models</li>
</ul>
<p>Restart your DAW and rescan plugins after installing.</p>
</body></html>
EOF

sed -e 's/\r$//' "${ROOT}/Installers/readme.txt" | \
    awk 'BEGIN{print "<html><body style=\"font-family:-apple-system,Helvetica;font-size:12px\"><pre>"}
         {gsub(/&/,"\\&amp;"); gsub(/</,"\\&lt;"); print}
         END{print "</pre></body></html>"}' > "${RESOURCES}/en.lproj/readme.html"

sed -e 's/\r$//' "${ROOT}/Installers/license.txt" | \
    awk 'BEGIN{print "<html><body style=\"font-family:-apple-system,Helvetica;font-size:12px\"><pre>"}
         {gsub(/&/,"\\&amp;"); gsub(/</,"\\&lt;"); print}
         END{print "</pre></body></html>"}' > "${RESOURCES}/en.lproj/license.html"

cat > "${STAGE}/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Melodify ${VERSION}</title>
    <organization>${IDENTIFIER}</organization>
    <domains enable_localSystem="true" enable_currentUserHome="false" enable_anywhere="false"/>
    <options customize="never" require-scripts="false" rootVolumeOnly="true" hostArchitectures="x86_64,arm64"/>
    <welcome file="welcome.html" mime-type="text/html"/>
    <readme file="readme.html" mime-type="text/html"/>
    <license file="license.html" mime-type="text/html"/>
    <choices-outline>
        <line choice="default">
            <line choice="${IDENTIFIER}"/>
        </line>
    </choices-outline>
    <choice id="default"/>
    <choice id="${IDENTIFIER}" visible="false">
        <pkg-ref id="${IDENTIFIER}"/>
    </choice>
    <pkg-ref id="${IDENTIFIER}" version="${VERSION}" onConclusion="none">Melodify-component.pkg</pkg-ref>
</installer-gui-script>
EOF

echo "Building component package"
pkgbuild --root "${PAYLOAD}" \
         --scripts "${SCRIPTS}" \
         --identifier "${IDENTIFIER}" \
         --version "${VERSION}" \
         --install-location "/" \
         --ownership recommended \
         "${STAGE}/Melodify-component.pkg"

echo "Building product archive"
PKG_PATH="${OUT_DIR}/Melodify-${VERSION}.pkg"
productbuild --distribution "${STAGE}/distribution.xml" \
             --resources "${RESOURCES}" \
             --package-path "${STAGE}" \
             "${PKG_PATH}"

echo
echo "Built ${PKG_PATH}"
ls -lh "${PKG_PATH}"
echo
echo "Verify with: pkgutil --check-signature \"${PKG_PATH}\""
echo "Install with: sudo installer -pkg \"${PKG_PATH}\" -target /"
