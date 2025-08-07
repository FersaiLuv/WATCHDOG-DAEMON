#ifndef HEAD_H
#define HEAD_H

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include <syslog.h>
#include <sys/stat.h>  // Для umask()
#include <sys/types.h>
#include <sys/wait.h>
#include <limits.h>
#include <errno.h>
#include <ctype.h>


#define DAEMONS_LIST_FILE "/etc/watchdog/daemons.txt" // Имя файла, в котором будут хранится имена демонов
#define STATUS 32 // Длина статуса демона

// Возвращаемые значения для функции checking_status
#define STATUS_OK 0 // Статус демона в норме
#define STATUS_CHANGE 1 // Статус демона изменился, но не на критичсекий
#define STATUS_CRITICAL 2 // Статус демона критический, нужна перезагрузка
#define STATUS_MISSING 3 // Демон пропал из /proc

// Структура демон, в которой будет хранится информация о демоне
typedef struct {
    char daemon_name[PATH_MAX]; // Имя демона (полный путь)
    char daemon_status[STATUS]; // Статус демона
    pid_t daemon_pid;// PID демона
    int online; // Флаг для отметки, что демон активен и есть в /proc
} DAEMON;


// Объявление функций
int counting_daemons(void); // Функция подсчёта демонов из файла
DAEMON* init_daemons(int*); // Инициализация массива структур демонами начальными значениями
void start_watchdog(void); // Запуск надзирателя (демонизация)
int check_daemon(DAEMON*, int); // Функция отслеживания демонов
int updating_daemon_info(DAEMON*, const char*, const char*, pid_t, int); // Обновление информации о демонах в структуре 
int checking_status(DAEMON*, const char*); // Отслеживание статусов демонов
int restart_daemon(DAEMON*); // Функция перезапуска демона


#endif