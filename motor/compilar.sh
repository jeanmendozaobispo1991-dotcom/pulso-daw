#!/bin/sh
# Compila el motor y lo inserta en assets/index.html. Requisitos: apt install clang lld python3
set -e
cd "$(dirname "$0")"
clang++ --target=wasm32 -O3 -ffast-math -fno-exceptions -fno-rtti -fno-threadsafe-statics -msimd128 -mbulk-memory -nostdlib -fvisibility=hidden -Wall \
  -Wl,--no-entry -Wl,--export-dynamic -Wl,--export=__heap_base -Wl,--initial-memory=8388608 -Wl,--max-memory=1073741824 -Wl,-z,stack-size=65536 -o motor.wasm motor.cpp
python3 - <<'P'
import base64,re
p='../assets/index.html';s=open(p).read();b=base64.b64encode(open('motor.wasm','rb').read()).decode()
s,n=re.subn(r"const WASM='[^']*'","const WASM='"+b+"'",s);assert n==1;open(p,'w').write(s)
P
