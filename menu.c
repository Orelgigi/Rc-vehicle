#include "car.h"
#include <ncurses.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <syslog.h>
#include <unistd.h>

static const char *choices[] = {"Manual Mode", "Autonomous Mode", "Stop Vehicle", "Exit"};
static const char *modes[] = {"MANUAL", "AUTO", "STOP", "EXIT"};
static const char *sensors[] = {"WAITING", "OK", "TIMEOUT", "INVALID", "STALE", "I/O ERROR"};
static const char *drives[] = {"STOP", "FORWARD", "REVERSE"};
static const char *turns[] = {"OFF", "LEFT", "RIGHT"};
static const char *reasons[] = {"Idle", "Remote", "Path clear", "Forward blocked", "Sensor fault", "RC conflict", "User stop", "Shutdown", "Control error"};

/* Called by the drive thread. Only the menu thread uses ncurses. */
void log_event(Status s, const char *kind)
{
    syslog(s.reason == FAULT || s.reason == CONFLICT ? LOG_WARNING : LOG_INFO,
           "%s mode=%s sensor=%s cm=%.2f drive=%s steering=%s ENA=%d ENB=%d reason=%s",
           kind, modes[s.mode], sensors[s.reading.state], s.reading.cm,
           drives[s.drive], turns[s.steering], s.drive ? DUTY_PERCENT : 0,
           s.steering ? DUTY_PERCENT : 0, reasons[s.reason]);
}

static void draw_event(int row, const Event *event)
{
    if (!event->kind)
        return;

    Status s = event->status;
    struct tm local;
    char stamp[10];
    localtime_r(&event->when, &local);
    strftime(stamp, sizeof stamp, "%H:%M:%S", &local);
    const char *detail = s.reason == FAULT ? sensors[s.reading.state] : reasons[s.reason];
    mvprintw(row, 2, "%s  %-6s %-6s %-15s %s/%s",
             stamp, event->kind, modes[s.mode], detail, drives[s.drive], turns[s.steering]);
}

static void separator(int row)
{
    mvaddch(row, 0, ACS_LTEE);
    mvhline(row, 1, ACS_HLINE, 58);
    mvaddch(row, 59, ACS_RTEE);
}

static int draw(Status s, int selected, const Event history[HISTORY_SIZE])
{
    /* Check the terminal directly because SIGWINCH is ignored. */
    struct winsize size;
    if (ioctl(STDIN_FILENO, TIOCGWINSZ, &size) < 0 || size.ws_row < 20 || size.ws_col < 60)
        return ERR;
    if ((size.ws_row != LINES || size.ws_col != COLS) && resizeterm(size.ws_row, size.ws_col) == ERR)
        return ERR;
    erase();
    mvhline(0, 1, ACS_HLINE, 58);
    mvhline(19, 1, ACS_HLINE, 58);
    mvvline(1, 0, ACS_VLINE, 18);
    mvvline(1, 59, ACS_VLINE, 18);
    mvaddch(0, 0, ACS_ULCORNER);
    mvaddch(0, 59, ACS_URCORNER);
    mvaddch(19, 0, ACS_LLCORNER);
    mvaddch(19, 59, ACS_LRCORNER);
    separator(2);
    separator(11);
    separator(17);
    mvaddch(2, 25, ACS_TTEE);
    mvvline(3, 25, ACS_VLINE, 8);
    mvaddch(11, 25, ACS_BTEE);

    attron(A_BOLD);
    mvaddstr(1, 21, "RC VEHICLE CONTROL");
    mvaddstr(3, 8, "MAIN MENU");
    mvaddstr(3, 36, "LIVE STATUS");
    mvaddstr(12, 25, "EVENT LOG");
    attroff(A_BOLD);
    for (int i = 0; i < 4; i++)
    {
        if (selected == i)
            attron(A_REVERSE);
        mvprintw(5 + i, 3, "%c %-17s", selected == i ? '>' : ' ', choices[i]);
        attroff(A_REVERSE);
    }
    for (int i = 0; i < HISTORY_SIZE; i++)
        draw_event(13 + i, &history[i]);
    mvprintw(4, 28, "Mode       %s", modes[s.mode]);
    if (s.reading.state == SENSOR_OK)
        mvprintw(5, 28, "Distance   %.2f cm", s.reading.cm);
    else
        mvaddstr(5, 28, "Distance   --");
    mvprintw(6, 28, "Sensor     %s", sensors[s.reading.state]);
    mvprintw(7, 28, "Drive      %s", drives[s.drive]);
    mvprintw(8, 28, "Steering   %s", turns[s.steering]);
    mvprintw(9, 28, "PWM        A %d%%  B %d%%", s.drive ? DUTY_PERCENT : 0, s.steering ? DUTY_PERCENT : 0);
    mvprintw(10, 28, "Decision   %s", reasons[s.reason]);
    mvaddstr(18, 13, "Up/Down Navigate     ENTER Select");
    return refresh();
}

static void select_mode(Shared *car, Mode mode)
{
    pthread_mutex_lock(&car->lock);
    /* Do not overwrite a Stop before the drive thread has applied it. */
    bool stopping = car->requested == STOP && car->live.mode != STOP;
    if (car->requested != EXIT_MODE && (!stopping || mode == EXIT_MODE))
        car->requested = mode;
    pthread_mutex_unlock(&car->lock);
}

void *menu_thread(void *arg)
{
    Shared *car = arg;
    SCREEN *screen = newterm(NULL, stdout, stdin);
    int selected = MANUAL;
    /* Read control keys as input and keep Return distinct from Ctrl+J. */
    bool failed = !screen || raw() == ERR || nonl() == ERR || noecho() == ERR || keypad(stdscr, TRUE) == ERR;
    if (!failed)
    {
        curs_set(0);
        timeout(MENU_MS);
    }

    while (!failed)
    {
        Event history[HISTORY_SIZE];
        pthread_mutex_lock(&car->lock);
        Status live = car->live;
        bool done = car->done;
        memcpy(history, car->history, sizeof history);
        pthread_mutex_unlock(&car->lock);

        if (done)
            break;
        if (draw(live, selected, history) == ERR)
        {
            failed = true;
            break;
        }
        pthread_mutex_lock(&car->lock);
        car->ready = true;
        pthread_mutex_unlock(&car->lock);

        int key = getch();
        /* A real hangup is a menu failure even though SIGHUP is ignored. */
        struct pollfd terminal = {.fd = STDIN_FILENO};
        if (poll(&terminal, 1, 0) < 0 || (terminal.revents & (POLLHUP | POLLERR | POLLNVAL)))
        {
            failed = true;
            break;
        }
        if (key == KEY_UP)
            selected = (selected + 3) % 4;
        else if (key == KEY_DOWN)
            selected = (selected + 1) % 4;
        else if (key == '\r' || key == KEY_ENTER)
            select_mode(car, selected);
    }
    if (failed)
    {
        pthread_mutex_lock(&car->lock);
        car->menu_failed = true;
        pthread_mutex_unlock(&car->lock);
    }
    if (screen)
    {
        endwin();
        delscreen(screen);
    }
    if (failed)
        fprintf(stderr, "Check SSH, TERM and terminal size (minimum 60x20).\n");
    return NULL;
}
