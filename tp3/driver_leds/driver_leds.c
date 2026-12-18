// SPDX-License-Identifier: GPL-2.0
/*
 * Driver pour l'IP custom_leds (DE10-Nano).
 * Adapté du tutoriel de zangman : https://github.com/zangman/de10-nano
 */
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/mod_devicetable.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("ENSEA");
MODULE_DESCRIPTION("Driver Linux pour l'IP custom_leds de la DE10-Nano");
MODULE_VERSION("0.2");

struct custom_leds_dev {
    struct miscdevice miscdev;
    void __iomem *regs;
    u8 leds_value;
};

static struct custom_leds_dev *file_to_leds(struct file *file)
{
    return container_of(file->private_data, struct custom_leds_dev, miscdev);
}

static ssize_t leds_read(struct file *file, char __user *buffer, size_t len, loff_t *offset)
{
    struct custom_leds_dev *dev = file_to_leds(file);
    char str[8];
    int n;

    n = scnprintf(str, sizeof(str), "0x%02x\n", dev->leds_value);
    return simple_read_from_buffer(buffer, len, offset, str, n);
}

static ssize_t leds_write(struct file *file, const char __user *buffer, size_t len, loff_t *offset)
{
    struct custom_leds_dev *dev = file_to_leds(file);
    u8 value;
    int ret;

    ret = kstrtou8_from_user(buffer, len, 0, &value);
    if (ret)
        return ret;

    dev->leds_value = value;
    iowrite32(dev->leds_value, dev->regs);
    return len;
}

static const struct file_operations custom_leds_fops = {
    .owner = THIS_MODULE,
    .read = leds_read,
    .write = leds_write,
};

static int leds_probe(struct platform_device *pdev)
{
    struct custom_leds_dev *dev;
    int ret;

    dev_info(&pdev->dev, "leds_probe\n");

    dev = devm_kzalloc(&pdev->dev, sizeof(*dev), GFP_KERNEL);
    if (!dev)
        return -ENOMEM;

    dev->regs = devm_platform_ioremap_resource(pdev, 0);
    if (IS_ERR(dev->regs))
        return PTR_ERR(dev->regs);

    dev->leds_value = 0xFF;
    iowrite32(dev->leds_value, dev->regs);

    platform_set_drvdata(pdev, dev);

    dev->miscdev.minor = MISC_DYNAMIC_MINOR;
    dev->miscdev.name = "custom_leds";
    dev->miscdev.fops = &custom_leds_fops;

    ret = misc_register(&dev->miscdev);
    if (ret) {
        dev_err(&pdev->dev, "Impossible d'enregistrer le misc device (%d)\n", ret);
        return ret;
    }

    return 0;
}

static void leds_remove(struct platform_device *pdev)
{
    struct custom_leds_dev *dev = platform_get_drvdata(pdev);

    dev_info(&pdev->dev, "leds_remove\n");
    iowrite32(0x00, dev->regs);
    misc_deregister(&dev->miscdev);
}

static const struct of_device_id custom_leds_dt_ids[] = {
    { .compatible = "nca,custom-leds" },
    { /* fin de table */ }
};
MODULE_DEVICE_TABLE(of, custom_leds_dt_ids);

static struct platform_driver leds_platform = {
    .probe = leds_probe,
    .remove = leds_remove,
    .driver = {
        .name = "custom-leds",
        .of_match_table = custom_leds_dt_ids,
    },
};

module_platform_driver(leds_platform);
