// Основной фунционал надзирателя

#include "head.h"

// Проверка демонов
int check_daemon(DAEMON* daemons, int count_daemons)
{
    char line[NAME_MAX + 20]; // Буфер для чтения строк из status
    char name[NAME_MAX]; // буфер для имени демона
    char state[NAME_MAX]; // буфер для статуса демона
    char status_file[PATH_MAX]; // буфер для пути к файлу status
    FILE* fp;
    pid_t daemon_pid; // пид демона
    int i; // итерируемая переменная

    DIR* dir = opendir("/proc");
    if(!dir){
        perror("opendir");
        return -1;
    }

    // Сброс флага online для всех демонов, пока не найдены 
    for(int i = 0; i < count_daemons; i++){
        daemons[i].online = 0;
    }

    struct dirent* entry;

    // Главный цикл чтения каталогов из /proc
    while(entry = readdir(dir))
    {
        // Пропускаем каталоги, которые не принадлежат процессам 
        if (!isdigit(entry->d_name[0])) {
            continue;
        }

        // Получаем пид из названия каталога
        daemon_pid = atoi(entry->d_name);

        // Формируем путь к файлу
        snprintf(status_file, sizeof(status_file), "/proc/%d/status", daemon_pid);

        fp = fopen(status_file, "r");
        if(fp == NULL){
            syslog(LOG_WARNING, "Cant open %s: %s", status_file, strerror(errno));
            continue;
        }

        name[0] = '\0';
        state[0] = '\0';

        // Построчно получаем данные из status файла
        while(fgets(line, sizeof(line), fp) != NULL)
        {
            // Если обнаружили подстроку Name: значит мы настрочке имени процесса
            if(strncmp(line, "Name:", 5) == 0)
            {
                // Получаем имя процесса в name
                char* name_start = line + 5;
                while (*name_start == ' ' || *name_start == '\t') name_start++;
                sscanf(name_start, "%255s", name);
                char* ptr = strchr(name, '\n'); // Удаляем символ новой строки, который оставляет за собой fgets
                if(ptr != NULL)
                {
                    *ptr = '\0';
                }
            }

            // Получаем статус
            else if(strncmp(line, "State:", 6) == 0)
            {
                char* state_start = line + 6;
                while (*state_start == ' ' || *state_start == '\t') state_start++;
                sscanf(state_start, "%255s", state);
                char* ptr = strchr(state, '\n');
                if(ptr != NULL)
                {
                    *ptr = '\0';
                }
                
            }
        }

        fclose(fp); // Закрываем файл, переходим к проверке
        
        for(i = 0; i < count_daemons; ++i){

            // Извлекаем только имя файла из полного пути
            const char* base_name = strrchr(daemons[i].daemon_name, '/');
            base_name = (base_name != NULL) ? base_name + 1 : daemons[i].daemon_name;

            // Для всех демонов в массиве сравниваем имена с полученным именем процесса из status
            if(name[0] != '\0' && strcmp(name, base_name) == 0)
            {
                // Демон найден, устанавливаем статус активности
                daemons[i].online = 1;
                
                char old_status[STATUS]; // Буфер для хранения старого статуса демона
                strncpy(old_status, daemons[i].daemon_status, sizeof(old_status) - 1); 
                syslog(LOG_INFO, "Process %s (from %s) PID: %d has state %s", base_name, daemons[i].daemon_name, daemon_pid, state); // Выводим информацию в сислог о том, что найденный демон имеет статус 

                updating_daemon_info(daemons, daemons[i].daemon_name, state, daemon_pid, count_daemons); // Обновляем информацию о демоне
                
                checking_status(&daemons[i], old_status); // Отслеживаем полученный новый статус при обновлении
                break;
            }
        }
    }

    closedir(dir);

    // Перехват не найденных демонов
    for(int i = 0; i < count_daemons; i++){
        if(daemons[i].online == 0){
            
            syslog(LOG_WARNING, "Daemon: %s is missing from /proc !", daemons[i].daemon_name);
            strncpy(daemons[i].daemon_status, "missing", sizeof(daemons[i].daemon_status) - 1); // Устанавливаем статус missing, если демон не был найден
            daemons[i].daemon_pid = -1; // Сбрасываем его пид

        }
    }

    return 0;
}


// Функция демонизации надзирателя, запуск демона
void start_watchdog()
{
    // Делим процесс
    pid_t pid = fork();

    if(pid < 0){
        syslog(LOG_ERR, "Failed to fork watchdog daemon");
        exit(EXIT_FAILURE);
    }

    // Завершаем родительский
    if(pid > 0){
        exit(EXIT_SUCCESS);
    }

    // В дочернем процессе выполняем:
    pid_t daemon_session = setsid(); // Устанавливаем новую сессию для демона
    if(daemon_session < 0){
        syslog(LOG_ERR, "Failed create new session for watchdog");
        exit(EXIT_FAILURE);
    }

    umask(0); // Выдаем права 

    // Меняем директория на корневую
    if(chdir("/") < 0){
        syslog(LOG_ERR, "Failed change directory on / for daemon");
        exit(EXIT_FAILURE);
    }

    // Закрываем стандартные потоки
    close(STDOUT_FILENO);
    close(STDIN_FILENO);
    close(STDERR_FILENO);

    syslog(LOG_INFO, "Watchdog Online"); // Логирующее сообщение о запуске надзирателя

    // Инициализация демонов
    int count_daemons;
    DAEMON* daemons = init_daemons(&count_daemons);
    if(!daemons || count_daemons <= 0){
        syslog(LOG_ERR, "Daemons initialized Failed!");
        exit(EXIT_FAILURE);
    }

    // Выводим кол-во демонов, которых удалось проинициализировать
    syslog(LOG_INFO, "Watchdog initialized %d daemons", count_daemons);

    // Создаем бесконечный цикл
    while(1){

        if(check_daemon(daemons, count_daemons) < 0){
            syslog(LOG_WARNING, "Error check daemon status"); // Предупреждаем о некорректности работы check_daemon функции
        }

        for(int i = 0; i < count_daemons; i++){

            // Перехватываем демонов с критическим статусом
            if(daemons[i].online == 0 || strcmp(daemons[i].daemon_status, "Z") == 0 
            || strcmp(daemons[i].daemon_status, "D") == 0 || strcmp(daemons[i].daemon_status, "T") == 0 
            || strcmp(daemons[i].daemon_status, "missing") == 0){
                syslog(LOG_WARNING, "Daemon %s has status: %s need restart", daemons[i].daemon_name, daemons[i].daemon_status);

                // При успешном перезапуске
                if(restart_daemon(&daemons[i]) == 0){
                    syslog(LOG_INFO, "Daemon %s has been restarted successfully PID: %d", daemons[i].daemon_name, daemons[i].daemon_pid);
                }

                // Если перезапуск провален:
                else{
                    syslog(LOG_ERR, "Error restarting daemon %s", daemons[i].daemon_name);
                }
            }


        }

        sleep(30); // Проверка каждые 30 секунд

    }

    free(daemons);
}