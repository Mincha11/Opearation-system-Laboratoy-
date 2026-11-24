#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/select.h>

#include <netinet/in.h>
#include <arpa/inet.h>

#define PORT 5555
#define BUFFER_SIZE 1024

// Флаг получения сигнала
volatile sig_atomic_t was_sighup = 0;

// Обработчик сигнала SIGHUP
void sighup_handler(int signal_number)
{
    (void)signal_number;
    was_sighup = 1;
}

// Перевод сокета в неблокирующий режим
int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags == -1)
        return -1;

    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
        return -1;

    return 0;
}

int main(void)
{
    int server_fd = -1;
    int client_fd = -1;
    int running = 1;

    sigset_t blocked_mask;
    sigset_t original_mask;
    sigset_t wait_mask;

    // 1. Блокируем SIGHUP и сохраняем исходную маску
    sigemptyset(&blocked_mask);
    sigaddset(&blocked_mask, SIGHUP);

    if (sigprocmask(SIG_BLOCK, &blocked_mask,
                    &original_mask) == -1)
    {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    // Во время pselect сигнал должен быть разблокирован
    wait_mask = original_mask;
    sigdelset(&wait_mask, SIGHUP);

    // 2. Устанавливаем обработчик сигнала
    struct sigaction action;
    memset(&action, 0, sizeof(action));

    action.sa_handler = sighup_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;

    if (sigaction(SIGHUP, &action, NULL) == -1)
    {
        perror("sigaction");
        sigprocmask(SIG_SETMASK, &original_mask, NULL);
        return EXIT_FAILURE;
    }

    // 3. Создаём TCP-сокет
    server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd == -1)
    {
        perror("socket");
        goto cleanup;
    }

    if (server_fd >= FD_SETSIZE)
    {
        fprintf(stderr, "Server socket descriptor is too large\n");
        goto cleanup;
    }

    // Разрешаем повторное использование адреса
    int opt = 1;

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   &opt, sizeof(opt)) == -1)
    {
        perror("setsockopt");
        goto cleanup;
    }

    // Неблокирующий режим серверного сокета
    if (set_nonblocking(server_fd) == -1)
    {
        perror("fcntl");
        goto cleanup;
    }

    // 4. Настраиваем адрес сервера
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(PORT);

    // 5. Привязываем сокет
    if (bind(server_fd, (struct sockaddr *)&address,
             sizeof(address)) == -1)
    {
        perror("bind");
        goto cleanup;
    }

    // 6. Начинаем прослушивание
    if (listen(server_fd, 16) == -1)
    {
        perror("listen");
        goto cleanup;
    }

    printf("Server started on port %d\n", PORT);
    printf("Waiting for connections...\n");
    fflush(stdout);

    // 7. Основной цикл
    while (running)
    {
        fd_set read_fds;

        FD_ZERO(&read_fds);

        // Добавляем серверный сокет
        FD_SET(server_fd, &read_fds);

        int max_fd = server_fd;

        // Добавляем клиентский сокет, если он существует
        if (client_fd != -1)
        {
            FD_SET(client_fd, &read_fds);

            if (client_fd > max_fd)
                max_fd = client_fd;
        }

        // 8. Ожидаем события с помощью pselect()
        int result = pselect(
            max_fd + 1,
            &read_fds,
            NULL,
            NULL,
            NULL,
            &wait_mask
        );

        // Обрабатываем сигнал
        if (was_sighup)
        {
            was_sighup = 0;

            printf("\nReceived signal SIGHUP!\n");
            fflush(stdout);
        }

        // Обработка ошибки pselect
        if (result == -1)
        {
            if (errno == EINTR)
                continue;

            perror("pselect");
            break;
        }

        // 9. Проверяем новые подключения
        if (FD_ISSET(server_fd, &read_fds))
        {
            while (1)
            {
                int new_fd = accept(server_fd, NULL, NULL);

                if (new_fd == -1)
                {
                    if (errno == EINTR)
                        break;

                    if (errno == EAGAIN || errno == EWOULDBLOCK)
                        break;

                    perror("accept");
                    break;
                }

                printf("New client connected!\n");
                fflush(stdout);

                // Если клиент уже есть, закрываем новое соединение
                if (client_fd != -1)
                {
                    printf("Connection rejected: client already exists\n");
                    close(new_fd);
                    continue;
                }

                // Проверяем возможность использования дескриптора
                if (new_fd >= FD_SETSIZE)
                {
                    printf("Connection rejected: descriptor is too large\n");
                    close(new_fd);
                    continue;
                }

                // Переводим клиентский сокет в неблокирующий режим
                if (set_nonblocking(new_fd) == -1)
                {
                    perror("fcntl client");
                    close(new_fd);
                    continue;
                }

                // Сохраняем первое подключение
                client_fd = new_fd;

                printf("Client connection accepted!\n");
                fflush(stdout);
            }
        }

        // 10. Проверяем наличие данных от клиента
        if (client_fd != -1 && FD_ISSET(client_fd, &read_fds))
        {
            char buffer[BUFFER_SIZE];

            ssize_t received = recv(
                client_fd,
                buffer,
                sizeof(buffer),
                0
            );

            if (received > 0)
            {
                printf("Received %zd bytes from client\n", received);
                fflush(stdout);
            }
            else if (received == 0)
            {
                printf("Client disconnected\n");
                fflush(stdout);

                close(client_fd);
                client_fd = -1;
            }
            else
            {
                if (errno != EAGAIN &&
                    errno != EWOULDBLOCK &&
                    errno != EINTR)
                {
                    perror("recv");

                    close(client_fd);
                    client_fd = -1;
                }
            }
        }
    }

    // 11. Освобождение ресурсов
cleanup:

    if (client_fd != -1)
        close(client_fd);

    if (server_fd != -1)
        close(server_fd);

    // Восстанавливаем исходную маску сигналов
    if (sigprocmask(SIG_SETMASK, &original_mask, NULL) == -1)
        perror("sigprocmask restore");

    printf("Server stopped\n");

    return EXIT_SUCCESS;
}
