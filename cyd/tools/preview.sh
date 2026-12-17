#!/bin/sh
# Renders every screen to tools/preview/*.png with the firmware's drawing code.
cd "$(dirname "$0")/.." && mkdir -p tools/preview &&
g++ -O1 -std=c++17 -o tools/preview/preview tools/preview.cpp gfx.cpp screens.cpp tf_qrcode.c -I. &&
tools/preview/preview && python3 -c "
import glob,os
from PIL import Image
for p in glob.glob('tools/preview/*.ppm'):
    Image.open(p).resize((640,480),Image.NEAREST).save(p[:-4]+'.png'); os.remove(p)
" && echo tools/preview/*.png
