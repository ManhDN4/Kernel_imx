// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/of.h>
#include <linux/of_gpio.h>
#include <linux/gpio/consumer.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>

#include <linux/property.h>

#define MAX_LEDS 8

struct myled_dev {
    struct gpio_desc *gpiod; // use descriptor instead of int gpio
    char name[16];
    dev_t dev_num;
    struct cdev cdev;
    struct device *device;
};

struct myled_drv {
    int led_count;
    struct class *cls;
    struct myled_dev leds[MAX_LEDS];
};

static struct myled_drv drv_data;

static ssize_t myled_write(struct file *filp, const char __user *buf,
                           size_t len, loff_t *off)
{
    char kbuf[2];
    struct myled_dev *led = filp->private_data;

    if (len > 2)
        return -EINVAL;

    if (copy_from_user(kbuf, buf, len))
        return -EFAULT;

    if (kbuf[0] == '1')
        gpiod_set_value(led->gpiod, 1);
    else if (kbuf[0] == '0')
        gpiod_set_value(led->gpiod, 0);
    else
        return -EINVAL;

    return len;
}

static int myled_open(struct inode *inode, struct file *filp)
{
    struct myled_dev *led = container_of(inode->i_cdev, struct myled_dev, cdev);
    filp->private_data = led;
    return 0;
}

static const struct file_operations fops = {
    .owner = THIS_MODULE,
    .write = myled_write,
    .open  = myled_open,
};

static int myled_probe(struct platform_device *pdev)
{

    struct device *dev = &pdev->dev;
    struct fwnode_handle *child;   // ✅ dùng fwnode thay vì device_node
    int i = 0;
    dev_info(dev, "manhdinh: check here - entered myled_probe()\n");

    drv_data.cls = class_create(THIS_MODULE, "myled");

    if (IS_ERR(drv_data.cls))
        return PTR_ERR(drv_data.cls);

    device_for_each_child_node(dev, child) {   // ✅ thay cho for_each_child_of_node
        struct myled_dev *led = &drv_data.leds[i];
        const char *label;

        if (fwnode_property_read_string(child, "label", &label))
            continue;

        if (strcmp(label, "user") != 0)
            continue;

        /* copy label vào led->name */
        strscpy(led->name, label, sizeof(led->name));

        /* lấy GPIO từ fwnode */
        led->gpiod = devm_fwnode_gpiod_get_index(dev,
                                                child,   // node con
                                                NULL,    // con_id
                                                0,       // index
                                                GPIOD_OUT_LOW,
                                                led->name);
        if (IS_ERR(led->gpiod)) {
            dev_err(dev, "Failed to get GPIO for %s\n", led->name);
            continue;
        }

        alloc_chrdev_region(&led->dev_num, 0, 1, led->name);
        cdev_init(&led->cdev, &fops);
        cdev_add(&led->cdev, led->dev_num, 1);

        led->device = device_create(drv_data.cls, NULL, led->dev_num, NULL,
                                    "myled-%s", led->name);

        dev_info(dev, "LED %s registered\n", led->name);
        i++;
    }

    drv_data.led_count = i;
    return 0;
}

static void myled_remove(struct platform_device *pdev)
{
    int i;
    for (i = 0; i < drv_data.led_count; i++) {
        struct myled_dev *led = &drv_data.leds[i];
        gpiod_set_value(led->gpiod, 0);
        device_destroy(drv_data.cls, led->dev_num);
        cdev_del(&led->cdev);
        unregister_chrdev_region(led->dev_num, 1);
    }
    class_destroy(drv_data.cls);
}

static const struct of_device_id myled_of_match[] = {
    { .compatible = "gpio-leds", },
    { },
};
MODULE_DEVICE_TABLE(of, myled_of_match);

static struct platform_driver myled_driver = {
    .probe = myled_probe,
    .remove = myled_remove,
    .driver = {
        .name = "myled_multi",
        .of_match_table = myled_of_match,
    },
};

module_platform_driver(myled_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Manh");
MODULE_DESCRIPTION("Character device driver for multiple GPIO LEDs using gpiod");
