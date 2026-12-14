# Запускает всех участников на этой машине

if [ $# -ne 2 ]; then
    echo "Usage: sh $0 SERVER_IP PORT"
    exit 1
fi

mkdir -p logs

for spec in machine:5 inspector:3 robot:3 assembly:2; do
    type=${spec%:*}
    count=${spec#*:}
    i=0
    while [ $i -lt $count ]; do
        ./worker -a "$1" -p "$2" -t $type -n $i > logs/${type}_$i.log &
        i=$((i + 1))
    done
done

trap 'kill $(jobs -p) 2>/dev/null' INT TERM
echo "Participants started, output is in logs/"
wait
