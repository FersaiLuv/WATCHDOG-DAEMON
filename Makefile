CC = /home/user/x-tools/mipsel-unknown-linux-gnu/bin/mipsel-unknown-linux-gnu-gcc
watchdog:
	gcc -o watchdog main.c help_funcs.c watchdog_funcs.c 
watchdog-mips:
	$(CC) -static main.c help_funcs.c watchdog_funcs.c -o watchdog-mips
clean:
	rm watchdog

clean-mips:
	rm watchdog-mips

getpid:
	pstree --show-pids | grep "watchdog"

syslog:
	cat /var/log/syslog
