#!/bin/sh
# 설치 프로그램을 만든다. 먼저 cmake 로 build 폴더에 빌드해 두어야 한다.
# 사용법: installer/build.sh 버전       예: installer/build.sh 1.0.0
# 필요한 것: nsis, python3, openssl, osslsigncode
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
VERSION=${1:-1.0.0}
FILES="$ROOT/build/setup"
STRIP=x86_64-w64-mingw32-strip

mkdir -p "$FILES"
for name in AdvancedMerge.exe AdvancedMergeShell.dll; do
    if command -v $STRIP >/dev/null; then
        $STRIP -o "$FILES/$name" "$ROOT/build/$name"
    else
        cp "$ROOT/build/$name" "$FILES/$name"
    fi
done

# 서명된 패키지는 저장소에 함께 둔다. 다시 만들면 인증서도 새것이 되어 PC마다 승인을 또 받아야 하므로
# 명세(AppxManifest.xml)가 바뀌었을 때만 새로 만든다.
PACKAGE="$ROOT/installer/package"
if ! unzip -p "$PACKAGE/AdvancedMergeShell.msix" AppxManifest.xml 2>/dev/null | cmp -s - "$ROOT/installer/AppxManifest.xml"; then
    python3 "$ROOT/installer/make_package.py" "$PACKAGE"
fi
THUMBPRINT=$(openssl x509 -inform der -in "$PACKAGE/AdvancedMerge.cer" -noout -fingerprint -sha1 | cut -d= -f2 | tr -d ':')

makensis -V2 -INPUTCHARSET UTF8 "-DROOT=$ROOT" "-DFILES=$FILES" "-DVERSION=$VERSION" "-DTHUMBPRINT=$THUMBPRINT" \
    "-DOUTPUT=$ROOT/build/AdvancedMerge_Setup.exe" "$ROOT/installer/AdvancedMerge.nsi"
ls -l "$ROOT/build/AdvancedMerge_Setup.exe"
