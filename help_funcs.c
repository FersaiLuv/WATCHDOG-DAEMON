// Вспомогательный функционал для основных функций надзирателя

#include "head.h"

// Функция подсчёта демонов, которая будет юзаться в функции инициализации
int counting_daemons(void)
{
    FILE* fp = fopen(DAEMONS_LIST_FILE, "r");
    if(!fp){
        syslog(LOG_ERR, "Failed openning daemons file: %s", strerror(errno));
        return -1;
    }

    int count = 0;
    char line[PATH_MAX];

    while(fgets(line, sizeof(line), fp))
    {
        if(line[0] == '\n'){
            continue;
        }
        count++;
    }

    fclose(fp);
    return count;
}

// Функция инициализации демона начальными значениями
DAEMON* init_daemons(int *daemons_count)
{
    // Подсчет демонов
    *daemons_count = counting_daemons();
    if(*daemons_count <= 0){
        syslog(LOG_ERR, "Daemons dont found in config file!");
        return NULL;
    }

    // Выделяем память для подсчитанного кол-ва демонов
    DAEMON* daemons = malloc(*daemons_count * sizeof(DAEMON));
    if(!daemons){
        syslog(LOG_ERR, "Memory allocation failed");
        return NULL;
    }

    FILE* fp = fopen(DAEMONS_LIST_FILE, "r");
    if(!fp){
        syslog(LOG_ERR, "Cant opennin daemons file: %s", strerror(errno));
        free(daemons);
        return NULL;
    }

    char line[PATH_MAX];
    int i = 0;

    // Проводим инициализацию
    while(fgets(line, sizeof(line), fp))
    {
        if(line[0] == '\n'){
            continue;
        }

        char* ptr = strchr(line, '\n');
        if(ptr) *ptr = '\0';

        strncpy(daemons[i].daemon_name, line, sizeof(daemons[i].daemon_name) - 1);
        daemons[i].daemon_name[sizeof(daemons[i].daemon_name) - 1] = '\0';

        strncpy(daemons[i].daemon_status, "none", sizeof(daemons[i].daemon_status) - 1);
        daemons[i].daemon_pid = -1;
        daemons[i].online = 0;

        ++i;

    }
    fclose(fp);

    return daemons;

}


// Функция обновления данных о демоне, используется в функции check_daemon()
int updating_daemon_info(DAEMON* daemons, const char* name, const char* state, pid_t pid, int count_daemons)
{
    int i;
    for(i = 0; i < count_daemons; ++i){

        // Если есть совпадение с передаваемым именем и реальным именем демона, то обновляем данные о нем
        if(strcmp(daemons[i].daemon_name, name) == 0){

            // Берем базовое имя демона (только навзания, не полный путь)
            char* base_name = strrchr(name, '/');
            base_name = (base_name != NULL) ? base_name + 1 : daemons[i].daemon_name;

            strncpy(daemons[i].daemon_status, state, sizeof(daemons[i].daemon_status) - 1);
            daemons[i].daemon_status[sizeof(daemons[i].daemon_status) - 1] = '\0';
            daemons[i].daemon_pid = pid;
            daemons[i].online = 1;

            syslog(LOG_INFO, "Daemon %s updated: PID=%d, State=%s", base_name, daemons[i].daemon_pid, daemons[i].daemon_status);
            return 0;

        }
    }

    // Если обновить демона не удалось
    syslog(LOG_WARNING, "Daemon %s not found", name);
    return -1;

}


// Функция отслеживания статуса демона, используется в функции check_daemon()
int checking_status(DAEMON* daemon, const char* old_status)
{
    // Не найдена совпадение со старым статусом демона, значит статус поменялся:
    if(strcmp(old_status, daemon->daemon_status) != 0){

        // Берем базовое имя демона (только навзания, не полный путь)
        const char* base_name = strrchr(daemon->daemon_name, '/');
        base_name = base_name ? base_name + 1 : daemon->daemon_name;

        // Логируем смену статуса
        syslog(LOG_INFO, "Daemon %s status changed from %s to %s",
        daemon->daemon_name, old_status, daemon->daemon_status);

        // Проверка статусов
        if(strcmp(daemon->daemon_status, "Z") == 0){
            syslog(LOG_ERR, "Daemon %s is a Zombie!", base_name);
            return STATUS_CRITICAL; // Нужен перезапуск
        }

        else if (strcmp(daemon->daemon_status, "D") == 0) {
            syslog(LOG_ERR, "Daemon %s is in uninterruptible sleep!", base_name);
            return STATUS_CRITICAL;

        } else if (strcmp(daemon->daemon_status, "T") == 0) {
            syslog(LOG_ERR, "Daemon %s is stopped!", base_name);
            return STATUS_CRITICAL;

        } else{
            return STATUS_CHANGE; // Статус изменился на допустимый
        }
    }

    return STATUS_OK; // Всё в порядке
                   
}


// Функция перезагрузки демона, используется в функции start_watchdog()
int restart_daemon(DAEMON* daemon)
{

    // Проверка, что указатель не нулевой
    if (daemon == NULL) {
        syslog(LOG_ERR, "Attempt to restart NULL daemon");
        return -1;
    }

    // Проверка существования файла демона
    if (access(daemon->daemon_name, X_OK) != 0) {
        syslog(LOG_ERR, "Daemon %s not found or not executable: %s", daemon->daemon_name, strerror(errno));
        return -1;
    }

    // Если демон имеет пид (запущен)
    if(daemon->daemon_pid > 0){

        // Сначала проверяем, не завершился ли уже процесс
        int status;
        pid_t wait_result = waitpid(daemon->daemon_pid, &status, WNOHANG);

        if(wait_result == 0){

            if(kill(daemon->daemon_pid, SIGTERM) == 0){
                syslog(LOG_INFO, "Sent SIGTERM for daemon %s (old PID: %d)", daemon->daemon_name, daemon->daemon_pid);
                sleep(10); // Даем 10 секунд на завершение

                // Проверяем, завершился ли процесс
                wait_result = waitpid(daemon->daemon_pid, &status, WNOHANG);
                if (wait_result == 0) {
                    // Процесс не ответил на SIGTERM - посылаем SIGKILL
                    kill(daemon->daemon_pid, SIGKILL);

                    syslog(LOG_WARNING, "Had to SIGKILL daemon %s (PID %d)", daemon->daemon_name, daemon->daemon_pid);
                    waitpid(daemon->daemon_pid, &status, 0); // Ждем завершения
                }

            }else { // Сообщаем о том, что не удалось прервать процесс
                syslog(LOG_WARNING, "Failed to terminate daemon %s (PID: %d): %s", daemon->daemon_name, daemon->daemon_pid, strerror(errno));
            }
        } else if(wait_result > 0){ // В случае завершения
            syslog(LOG_INFO, "Daemon %s (PID %d) already exited", daemon->daemon_name, daemon->daemon_pid);
        }
    }

    // Делим процесс
    pid_t pid = fork();
    
    if (pid < 0) {
        syslog(LOG_ERR, "Failed to fork for daemon %s restart: %s", 
              daemon->daemon_name, strerror(errno));
        return -1;
    }
    
    // Дочерний процесс
    if (pid == 0) {
        setsid();

        // Берем базовое имя демона (только навзания, не полный путь)
        char* base_name = strrchr(daemon->daemon_name, '/');
        base_name = (base_name != NULL) ? base_name + 1 : daemon->daemon_name;

        char *argv[] = {(char*)base_name, NULL};
        char *envp[] = {NULL};

        execve(daemon->daemon_name, argv, envp); // Помещаем в исполнение (перезапуск)

        // При неудачном исполнении execve
        syslog(LOG_ERR, "Failed to exec daemon %s: %s", daemon->daemon_name, strerror(errno));
        _exit(EXIT_FAILURE);
        
    }
    else {

        // Родительский процесс - обновляем информацию
        daemon->daemon_pid = pid;
        strncpy(daemon->daemon_status, "R (running)", sizeof(daemon->daemon_status) - 1);
        daemon->daemon_status[sizeof(daemon->daemon_status)-1] = '\0';
        daemon->online = 1;
        return 0;
    }

    return -1;
    
}