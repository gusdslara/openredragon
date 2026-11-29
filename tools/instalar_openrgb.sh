#!/bin/sh
# Instala o OpenRGB compilado (ref/OpenRGB/build) para o usuário: atalho no menu com ícone,
# e o comando openrgb-kumara em ~/.local/bin. Não precisa de root.
# Uso: tools/instalar_openrgb.sh
set -e
RAIZ=$(cd "$(dirname "$0")/.." && pwd)
BIN="$RAIZ/ref/OpenRGB/build/openrgb"
ICONE="$RAIZ/ref/OpenRGB/qt/org.openrgb.OpenRGB.png"
[ -x "$BIN" ] || { echo "compile antes: cd ref/OpenRGB/build && make -j\$(nproc)"; exit 1; }

mkdir -p ~/.local/bin ~/.local/share/applications ~/.local/share/icons/hicolor/128x128/apps
ln -sf "$BIN" ~/.local/bin/openrgb-kumara
cp "$ICONE" ~/.local/share/icons/hicolor/128x128/apps/openrgb-kumara.png

# StartupWMClass=openrgb: no Wayland a janela se identifica pelo nome do binário (openrgb);
# assim o KDE liga a janela a este atalho e mostra o ícone na barra de tarefas.
cat > ~/.local/share/applications/openrgb-kumara.desktop <<EOF
[Desktop Entry]
Type=Application
Name=OpenRGB (Kumara)
Comment=OpenRGB compilado com suporte ao Redragon Kumara K552-KRS
Exec=$BIN
Icon=openrgb-kumara
StartupWMClass=openrgb
Terminal=false
Categories=Utility;
EOF

gtk-update-icon-cache -q ~/.local/share/icons/hicolor 2>/dev/null || true
update-desktop-database -q ~/.local/share/applications 2>/dev/null || true
command -v kbuildsycoca6 >/dev/null && kbuildsycoca6 >/dev/null 2>&1 || true
echo "instalado: menu 'OpenRGB (Kumara)' e comando openrgb-kumara"
