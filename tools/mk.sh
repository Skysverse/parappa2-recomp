#!/bin/bash
# Copy of a build with its own settings in captures/NAME. usage: mk.sh NAME GRAPHICS FPS ASPECT [BUILD]
cd "$(dirname "$0")/.."; mkdir -p captures/$1; cp ${5:-build-pgo}/parappa2.exe captures/$1/; printf '[video]\ngraphics=%s\nfps=%s\naspect=%s\n[audio]\nvolume=12\nbuffer_ms=25\n' $2 $3 $4 > captures/$1/config.ini
