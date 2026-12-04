#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/proc_fs.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/timekeeping.h>

#define PROC_NAME "lab3"

// Указатель на файл /proc/lab3
static struct proc_dir_entry *proc_file;


// Функция чтения файла /proc/lab3
static ssize_t lab3_read(
    struct file *file,
    char __user *buffer,
    size_t buffer_length,
    loff_t *offset
)
{
    char message[64];
    int length;

    // Получаем время работы системы в секундах
    u64 uptime = ktime_get_boottime_seconds();

    // Формируем строку для передачи пользователю
    length = snprintf(
        message,
        sizeof(message),
        "System uptime: %llu seconds\n",
        (unsigned long long)uptime
    );

    // Передаём данные пользователю
    return simple_read_from_buffer(
        buffer,
        buffer_length,
        offset,
        message,
        length
    );
}


// Описание операций файла /proc/lab3
static const struct proc_ops proc_file_ops = {
    .proc_read = lab3_read,
};


// Функция инициализации модуля
static int __init lab3_init(void)
{
    pr_info("Welcome to the Tomsk State University\n");

    // Создаём файл /proc/lab3
    proc_file = proc_create(
        PROC_NAME,
        0444,
        NULL,
        &proc_file_ops
    );

    // Проверяем успешность создания файла
    if (!proc_file) {
        pr_err("Failed to create /proc/lab3\n");
        return -ENOMEM;
    }

    pr_info("/proc/lab3 created successfully\n");

    return 0;
}


// Функция завершения работы модуля
static void __exit lab3_exit(void)
{
    // Удаляем файл /proc/lab3
    proc_remove(proc_file);

    pr_info("Tomsk State University forever!\n");
}


// Точки входа и выхода модуля
module_init(lab3_init);
module_exit(lab3_exit);


// Информация о модуле
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Tomsk State University");
MODULE_DESCRIPTION("Lab 3 Linux kernel module");