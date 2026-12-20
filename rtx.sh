#!/bin/sh
# One driver query per HUD update. Other columns reuse the same sample.
unset LD_PRELOAD MANGOHUD
export LC_ALL=C
sample="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/mangohud-rtx4050"
if [ "$1" = gpu ]; then
    smi=/usr/bin/nvidia-smi
    [ -x "$smi" ] || smi=/run/host/usr/lib/nvidia/current/nvidia-smi
    "$smi" -i 0000:01:00.0 --query-gpu=utilization.gpu,temperature.gpu,power.draw,memory.used,clocks.mem --format=csv,noheader,nounits 2>/dev/null |
    awk -F, 'function metric(n, fmt, divisor) {
        return n ~ /^[ ]*[0-9.]+$/ ? sprintf(fmt, n / divisor) : "--"
    }
    NF == 5 {
        print metric($1,"%d%%",1), metric($2,"%d°C",1), metric($3,"%.0fW",1), metric($4,"%.1fGiB",1024), metric($5,"%dMHz",1)
        ok=1
    } END {if(!ok) print "-- -- -- -- --"}' > "$sample.$$" && mv -f "$sample.$$" "$sample"
fi
if ! read -r gpu temp power vram clock < "$sample"; then echo "--"; exit; fi
case "$1" in
    gpu)   echo "$gpu" ;;
    temp)  echo "$temp" ;;
    power) echo "$power" ;;
    vram)  echo "$vram" ;;
    clock) echo "$clock" ;;
esac
