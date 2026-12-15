# usage (on the QNX target): sh sample.sh BIN SCENARIO RUNS
# Runs the bench and samples pidin 3 times. The sampler itself runs at
# priority 62 (on -p 62), otherwise a priority-57 CPU storm would starve it.
B=$1; SC=$2; N=$3
cd /data/rg
./$B bench --scenario $SC --runs $N --seed 7 --mem-cap-mb 0 --label sample --out /tmp/sample.json > /tmp/sample.log 2>&1 &
on -p 62 sh -c "sleep 3; for k in 1 2 3; do echo \"--- pidin sample \$k during $SC ($B), sampler at priority 62\"; pidin -F '%a %b %N %p %J %B' | grep -E 'pid|$B'; sleep 0.7; done"
wait
grep -E "$SC|plat=" /tmp/sample.log
