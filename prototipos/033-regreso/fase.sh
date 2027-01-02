# fase.sh <carpeta> <nombre> <opciones de regreso.exe>: 8 s, con la hora de cada Present y del juego
T=${1:?carpeta con sale/ y datos/}; shift; export DATOS="$(cygpath -m $T/datos)"; n=$1; shift; O="$(cygpath -w $T/datos)\\$n"; rm -f $T/datos/$n-pm.csv
tasklist | grep -qiE "re9\.exe|ffxvi|gta5|rdr2|acblack|spider|gow" && { echo "juego abierto: paro"; exit 1; }
timeout 40 $T/sale/regreso.exe "$@" "csv=$O-h.csv" > $T/datos/$n.txt 2>&1 & sleep 3
"/c/Program Files (x86)/CapFrameX/PresentMon/PresentMon-2.4.1-x64.exe" --v1_metrics --qpc_time_ms --process_name regreso.exe --output_file "$O-pm.csv" --timed 7 --terminate_after_timed --no_console_stats --stop_existing_session --session_name mgpuMon >/dev/null 2>&1
wait $!; grep ERROR $T/datos/$n.txt; python "$(dirname "$0")/fase.py" $n
