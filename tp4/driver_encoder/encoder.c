// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/io.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/idr.h>

static DEFINE_IDA(encoder_ida);

struct encoder_dev {
	void __iomem *regs;
	struct miscdevice miscdev;
	int id;
	char name[16];
};

static ssize_t encoder_read(struct file *file, char __user *buf,
			    size_t len, loff_t *off)
{
	struct encoder_dev *dev = container_of(file->private_data,
					       struct encoder_dev, miscdev);
	s32 delta;

	if (len < sizeof(delta))
		return -EINVAL;

	/* La lecture matérielle renvoie le delta signé et remet le compteur à 0 */
	delta = (s32)ioread32(dev->regs);

	if (copy_to_user(buf, &delta, sizeof(delta)))
		return -EFAULT;

	return sizeof(delta);
}

static const struct file_operations encoder_fops = {
	.owner = THIS_MODULE,
	.read  = encoder_read,
};

static int encoder_probe(struct platform_device *pdev)
{
	struct encoder_dev *dev;
	int ret;

	dev = devm_kzalloc(&pdev->dev, sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	dev->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(dev->regs))
		return PTR_ERR(dev->regs);

	dev->id = ida_alloc(&encoder_ida, GFP_KERNEL);
	if (dev->id < 0)
		return dev->id;

	snprintf(dev->name, sizeof(dev->name), "encoder%d", dev->id);

	dev->miscdev.minor  = MISC_DYNAMIC_MINOR;
	dev->miscdev.name   = dev->name;
	dev->miscdev.fops   = &encoder_fops;
	dev->miscdev.parent = &pdev->dev;

	/* Vide un éventuel delta résiduel accumulé avant le chargement du driver */
	(void)ioread32(dev->regs);

	ret = misc_register(&dev->miscdev);
	if (ret) {
		dev_err(&pdev->dev, "Impossible d'enregistrer /dev/%s (%d)\n",
			dev->name, ret);
		ida_free(&encoder_ida, dev->id);
		return ret;
	}

	platform_set_drvdata(pdev, dev);
	dev_info(&pdev->dev, "probe OK -> /dev/%s\n", dev->name);
	return 0;
}

static void encoder_remove(struct platform_device *pdev)
{
	struct encoder_dev *dev = platform_get_drvdata(pdev);

	misc_deregister(&dev->miscdev);
	ida_free(&encoder_ida, dev->id);
	dev_info(&pdev->dev, "remove /dev/%s\n", dev->name);
}

static const struct of_device_id encoder_dt_ids[] = {
	{ .compatible = "nca,encoder" },
	{ /* fin de table */ }
};
MODULE_DEVICE_TABLE(of, encoder_dt_ids);

static struct platform_driver encoder_platform_driver = {
	.probe  = encoder_probe,
	.remove = encoder_remove,
	.driver = {
		.name           = "encoder",
		.of_match_table = encoder_dt_ids,
	},
};

module_platform_driver(encoder_platform_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("ENSEA SoC FPGA TP4");
MODULE_DESCRIPTION("Driver reentrant pour encodeurs en quadrature Avalon-MM");
