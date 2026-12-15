# usage (on the QNX target): sh roles.sh rguard-native
# One line per thread of every rguard process: pid, role (argv[1]),
# thread id, priority + policy (f = FIFO, o = other), state.
B=$1
printf "%-10s %-10s %4s %6s  %s\n" PID ROLE TID PRIO STATE
pidin -F "%a %b %N %p %J" | while read pid tid name prio state rest; do
  case "$name" in *$B*) ;; *) continue ;; esac
  role=$(pidin -p "$pid" arg 2>/dev/null | tail -1 | awk '{print $3}')
  printf "%-10s %-10s %4s %6s  %s\n" "$pid" "$role" "$tid" "$prio" "$state"
done
