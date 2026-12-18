// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/timer.h>
#include <linux/jiffies.h>
#include <linux/proc_fs.h>
#include <linux/uaccess.h>
#include <linux/kernel.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("ENSEA");
MODULE_DESCRIPTION("Driver LED HPS avec timer et configuration procfs (TP2)");

#define GPIO1_BASE       0xFF709000UL
#define GPIO_SWPORTA_DR  0x00
#define GPIO_SWPORTA_DDR 0x04
#define HPS_LED0_BIT     BIT(24)

static char *proc_name = "led_period_ms";
module_param(proc_name, charp, 0444);
MODULE_PARM_DESC(proc_name, "Nom du fichier /proc pour la periode (ms)");

static void __iomem *gpio1_regs;
static struct timer_list led_timer;
static struct proc_dir_entry *proc_entry;
static unsigned long period_ms = 500;
static bool led_state;

static void led_timer_callback(struct timer_list *t)
{
    u32 val = ioread32(gpio1_regs + GPIO_SWPORTA_DR);

    led_state = !led_state;
    if (led_state)
        val |= HPS_LED0_BIT;
    else
        val &= ~HPS_LED0_BIT;

    iowrite32(val, gpio1_regs + GPIO_SWPORTA_DR);
    mod_timer(&led_timer, jiffies + msecs_to_jiffies(period_ms));
}

static ssize_t led_proc_read(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
    char str[32];
    int len = scnprintf(str, sizeof(str), "%lu\n", period_ms);

    return simple_read_from_buffer(buf, count, ppos, str, len);
}

static ssize_t led_proc_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos)
{
    char kbuf[32];
    long new_period;
    int ret;

    if (count == 0 || count >= sizeof(kbuf))
        return -EINVAL;

    if (copy_from_user(kbuf, buf, count))
        return -EFAULT;

    kbuf[count] = '\0';
    ret = kstrtol(kbuf, 10, &new_period);
    if (ret || new_period <= 0)
        return -EINVAL;

    period_ms = (unsigned long)new_period;
    return count;
}

static const struct proc_ops led_proc_ops = {
    .proc_read  = led_proc_read,
    .proc_write = led_proc_write,
};

static int __init led_mod_init(void)
{
    u32 ddr;

    gpio1_regs = ioremap(GPIO1_BASE, 0x100);
    if (!gpio1_regs)
        return -ENOMEM;

    ddr = ioread32(gpio1_regs + GPIO_SWPORTA_DDR);
    iowrite32(ddr | HPS_LED0_BIT, gpio1_regs + GPIO_SWPORTA_DDR);

    proc_entry = proc_create(proc_name, 0666, NULL, &led_proc_ops);
    if (!proc_entry) {
        iounmap(gpio1_regs);
        return -ENOMEM;
    }

    timer_setup(&led_timer, led_timer_callback, 0);
    mod_timer(&led_timer, jiffies + msecs_to_jiffies(period_ms));

    pr_info("led_timer_proc: charge (/proc/%s, periode=%lu ms)\n", proc_name, period_ms);
    return 0;
}

static void __exit led_mod_exit(void)
{
    u32 val;

    del_timer_sync(&led_timer);
    if (proc_entry)
        proc_remove(proc_entry);

    val = ioread32(gpio1_regs + GPIO_SWPORTA_DR);
    iowrite32(val & ~HPS_LED0_BIT, gpio1_regs + GPIO_SWPORTA_DR);
    iounmap(gpio1_regs);

    pr_info("led_timer_proc: decharge\n");
}

module_init(led_mod_init);
module_exit(led_mod_exit);
