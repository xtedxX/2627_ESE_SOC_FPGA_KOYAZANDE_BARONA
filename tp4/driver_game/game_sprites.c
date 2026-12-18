// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/io.h>
#include <linux/interrupt.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/wait.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/atomic.h>

#define SPRITES_MEM_SIZE   0x400
#define REG_COMMIT         0x400
#define REG_IRQ_ACK        0x404
#define REG_IRQ_MASK       0x408
#define REG_BUTTONS        0x40C
#define REG_LEDS           0x410

struct game_dev {
	void __iomem *regs;
	wait_queue_head_t wq;
	atomic_t frame;
	int irq;
	struct miscdevice misc;
};

struct game_file {
	struct game_dev *dev;
	u32 last_seen;
};

static irqreturn_t frame_irq_handler(int irq, void *dev_id)
{
	struct game_dev *dev = dev_id;

	iowrite32(1, dev->regs + REG_IRQ_ACK);
	(void)ioread32(dev->regs + REG_IRQ_ACK); /* garantit le départ de l'écriture sur le bus */
	atomic_inc(&dev->frame);
	wake_up_interruptible(&dev->wq);

	return IRQ_HANDLED;
}

static int game_open(struct inode *inode, struct file *file)
{
	struct game_dev *dev = container_of(file->private_data,
					    struct game_dev, misc);
	struct game_file *gf;

	gf = kzalloc(sizeof(*gf), GFP_KERNEL);
	if (!gf)
		return -ENOMEM;

	gf->dev = dev;
	gf->last_seen = (u32)atomic_read(&dev->frame);
	file->private_data = gf;

	return 0;
}

static int game_release(struct inode *inode, struct file *file)
{
	kfree(file->private_data);
	return 0;
}

static ssize_t game_read(struct file *file, char __user *buf,
			 size_t len, loff_t *off)
{
	struct game_file *gf = file->private_data;
	struct game_dev *dev = gf->dev;
	u32 val;

	/* Lecture non bloquante de REG_BUTTONS via pread(..., 0x40C) */
	if (*off == REG_BUTTONS) {
		if (len != sizeof(val))
			return -EINVAL;
		val = ioread32(dev->regs + REG_BUTTONS);
		if (copy_to_user(buf, &val, sizeof(val)))
			return -EFAULT;
		return sizeof(val);
	}

	/* Attente VSync sur offset 0 */
	if (*off != 0)
		return -EACCES;

	if (len < sizeof(val))
		return -EINVAL;

	if ((u32)atomic_read(&dev->frame) == gf->last_seen) {
		if (file->f_flags & O_NONBLOCK)
			return -EAGAIN;
		if (wait_event_interruptible(dev->wq,
			(u32)atomic_read(&dev->frame) != gf->last_seen))
			return -ERESTARTSYS;
	}

	val = (u32)atomic_read(&dev->frame);
	gf->last_seen = val;

	if (copy_to_user(buf, &val, sizeof(val)))
		return -EFAULT;

	return sizeof(val);
}

static ssize_t game_write(struct file *file, const char __user *buf,
			  size_t len, loff_t *off)
{
	struct game_file *gf = file->private_data;
	struct game_dev *dev = gf->dev;
	u32 *kbuf;
	size_t i, words;
	bool allowed = false;

	if (len == 0 || (*off & 3) || (len & 3) || *off < 0)
		return -EINVAL;

	if (*off + len <= SPRITES_MEM_SIZE)
		allowed = true;
	else if ((*off == REG_COMMIT || *off == REG_LEDS) && len == sizeof(u32))
		allowed = true;

	if (!allowed)
		return -EACCES;

	kbuf = memdup_user(buf, len);
	if (IS_ERR(kbuf))
		return PTR_ERR(kbuf);

	words = len / sizeof(u32);
	for (i = 0; i < words; i++)
		iowrite32(kbuf[i], dev->regs + *off + i * sizeof(u32));

	kfree(kbuf);
	return len;
}

static __poll_t game_poll(struct file *file, poll_table *wait)
{
	struct game_file *gf = file->private_data;

	poll_wait(file, &gf->dev->wq, wait);
	return ((u32)atomic_read(&gf->dev->frame) != gf->last_seen) ?
		(EPOLLIN | EPOLLRDNORM) : 0;
}

static const struct file_operations game_fops = {
	.owner   = THIS_MODULE,
	.open    = game_open,
	.release = game_release,
	.read    = game_read,
	.write   = game_write,
	.poll    = game_poll,
};

static int game_probe(struct platform_device *pdev)
{
	struct game_dev *dev;
	int ret;

	dev = devm_kzalloc(&pdev->dev, sizeof(*dev), GFP_KERNEL);
	if (!dev)
		return -ENOMEM;

	dev->regs = devm_platform_ioremap_resource(pdev, 0);
	if (IS_ERR(dev->regs))
		return PTR_ERR(dev->regs);

	dev->irq = platform_get_irq(pdev, 0);
	if (dev->irq < 0)
		return dev->irq;

	init_waitqueue_head(&dev->wq);
	atomic_set(&dev->frame, 0);

	/* Masquer et acquitter toute IRQ résiduelle avant d'enregistrer le handler */
	iowrite32(0, dev->regs + REG_IRQ_MASK);
	iowrite32(1, dev->regs + REG_IRQ_ACK);
	(void)ioread32(dev->regs + REG_IRQ_ACK);

	ret = devm_request_irq(&pdev->dev, dev->irq, frame_irq_handler,
			       0, "game_sprites", dev);
	if (ret) {
		dev_err(&pdev->dev, "Impossible d'enregistrer l'IRQ %d (%d)\n",
			dev->irq, ret);
		return ret;
	}

	dev->misc.minor  = MISC_DYNAMIC_MINOR;
	dev->misc.name   = "game";
	dev->misc.fops   = &game_fops;
	dev->misc.parent = &pdev->dev;

	ret = misc_register(&dev->misc);
	if (ret) {
		dev_err(&pdev->dev, "Impossible d'enregistrer /dev/game (%d)\n", ret);
		return ret;
	}

	/* Activer l'IRQ VSync */
	iowrite32(1, dev->regs + REG_IRQ_MASK);

	platform_set_drvdata(pdev, dev);
	dev_info(&pdev->dev, "probe OK -> /dev/game (IRQ %d)\n", dev->irq);
	return 0;
}

static void game_remove(struct platform_device *pdev)
{
	struct game_dev *dev = platform_get_drvdata(pdev);

	iowrite32(0, dev->regs + REG_IRQ_MASK);
	misc_deregister(&dev->misc);
	dev_info(&pdev->dev, "remove /dev/game\n");
}

static const struct of_device_id game_dt_ids[] = {
	{ .compatible = "nca,sprites" },
	{ /* fin de table */ }
};
MODULE_DEVICE_TABLE(of, game_dt_ids);

static struct platform_driver game_platform_driver = {
	.probe  = game_probe,
	.remove = game_remove,
	.driver = {
		.name           = "game_sprites",
		.of_match_table = game_dt_ids,
	},
};

module_platform_driver(game_platform_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("ENSEA SoC FPGA TP4");
MODULE_DESCRIPTION("Driver /dev/game pour IP Sprites Avalon-MM avec IRQ VSync");
