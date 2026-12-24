#!/bin/sh
# Сборка репака на Linux: ./install.sh  → папка ../NOL
set -e
cd "$(dirname "$0")"
cat NOL.part?? > NOL.zip
sha256sum -c NOL.sha256
mkdir -p ../NOL && unzip -q -o NOL.zip -d ../NOL && rm NOL.zip
cat UPD.part?? > UPD.zip
sha256sum -c UPD.sha256
unzip -q -o UPD.zip -d ../NOL && rm UPD.zip
chmod +x ../NOL/nol-linux
echo "Готово: NOL/nol-linux"
