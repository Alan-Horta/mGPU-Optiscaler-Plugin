#!/bin/bash
# prueba.sh <args de dificil.exe>: compila si cambió el .cpp o .h, copia los shaders, corre y pasa las fotos a PNG
cd "$(dirname "$0")"
if [ dificil.cpp -nt sale/dificil.exe ] || [ mover3.h -nt sale/dificil.exe ]; then powershell -NoProfile -Command "cmd /c .\\compila.cmd dificil" 2>&1 | grep -iE "error C|error LNK|fatal"; fi
cp *.hlsl sale/; cd sale; rm -f dificil-*-todo.bmp dificil-*-todo.png; timeout 58 ./dificil.exe "$@"
ls dificil-*-todo.bmp >/dev/null 2>&1 && powershell -NoProfile -Command "Add-Type -AssemblyName System.Drawing; Get-ChildItem dificil-*-todo.bmp | % { \$b=[Drawing.Bitmap]::FromFile(\$_.FullName); \$z=${ZOOM:-1}; \$c=New-Object Drawing.Bitmap ([int](\$b.Width*\$z)),([int](\$b.Height*\$z)); \$g=[Drawing.Graphics]::FromImage(\$c); \$g.InterpolationMode='NearestNeighbor'; \$g.PixelOffsetMode='Half'; \$g.DrawImage(\$b,0,0,\$c.Width,\$c.Height); \$c.Save((\$_.FullName -replace 'bmp$','png')); \$g.Dispose(); \$c.Dispose(); \$b.Dispose() }"
exit 0
