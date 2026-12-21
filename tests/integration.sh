#!/usr/bin/env bash
# Prueba de integración: levanta cámaras RTSP falsas (H.264 y H.265, con usuario/clave y audio)
# y verifica que el receptor obtenga video, informe errores y se reconecte.
set -u
BIN="${1:-build/receiver_test}"
DIR="$(cd "$(dirname "$0")" && pwd)"
PY="${PYTHON:-python3}"
fail=0

$PY "$DIR/fake_camera.py" 8554 h264 > /tmp/cam264.log 2>&1 & P1=$!
$PY "$DIR/fake_camera.py" 8555 h265 > /tmp/cam265.log 2>&1 & P2=$!
trap 'kill $P1 $P2 2>/dev/null' EXIT
sleep 3

expect() { # nombre, patrón, comando...
  local name="$1" pattern="$2"; shift 2
  local out; out="$("$@" 2>/dev/null | grep RESULTADO)"
  if echo "$out" | grep -Eq "$pattern"; then echo "ok    $name"; else echo "FALLA $name: $out"; fail=1; fi
}

expect "H.264 automático" "frames=(9[0-9]|1[0-9][0-9]) .*estado=2" "$BIN" 8554 5
expect "H.265 automático" "frames=(9[0-9]|1[0-9][0-9]) .*estado=2" "$BIN" 8555 5
expect "H.264 por CPU"    "frames=(9[0-9]|1[0-9][0-9]) .*estado=2" "$BIN" 8554 5 'Cl@ve#1' 3
expect "clave incorrecta" "frames=0 .*estado=3 .*Unauthorized" "$BIN" 8554 4 mala
expect "experto estilo OBS" "frames=(9[0-9]|1[0-9][0-9]) .*estado=2" "$BIN" 8554 5 x 0 \
  'rtspsrc location=rtsp://admin:Cl%40ve%231@127.0.0.1:8554/Streaming/Channels/101 latency=0 ! rtph264depay ! h264parse ! avdec_h264 ! video.'
expect "experto inválido" "estado=3 .*[Pp]ipeline" "$BIN" 8554 3 x 0 'noexiste ! video.'

# Reconexión: se apaga la cámara a los 4 s y se vuelve a encender a los 9 s
"$BIN" 8554 20 > /tmp/reconnect.log 2>&1 & R=$!
sleep 4; kill $P1; sleep 5
$PY "$DIR/fake_camera.py" 8554 h264 > /tmp/cam264.log 2>&1 & P1=$!
wait $R
out="$(grep RESULTADO /tmp/reconnect.log)"
if echo "$out" | grep -q "estado=2" && grep -q "Reintentando" /tmp/reconnect.log; then
  echo "ok    reconexión"
else
  echo "FALLA reconexión: $out"; fail=1
fi
exit $fail
