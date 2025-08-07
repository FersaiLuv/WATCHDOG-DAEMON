#include "head.h"

int main(void)
{
    openlog("watchdog", LOG_PID | LOG_CONS, LOG_DAEMON);
    syslog(LOG_INFO, "----> Starting watchdog service <----");

    start_watchdog();

    closelog();
    exit(EXIT_SUCCESS);
    
    return 0;
}